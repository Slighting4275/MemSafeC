#include "driver/frontend.h"
#include "backend/lir.h"
#include "sema/checks.h"
#include "codegen/emit_c23.h"
#include <string.h>
#include <stdlib.h>

static unsigned subject,phase,op;
#define NEED(x) do{if(!(x)){fprintf(stderr,"subject %u phase %u opcode %u line %d\n",subject,phase,op,__LINE__);exit(1);}}while(0)
typedef struct {unsigned width; bool uns; const char *type;} Type;
static const Type types[]={{8,0,"int8_t"},{8,1,"uint8_t"},{16,0,"int16_t"},{16,1,"uint16_t"},
    {32,0,"int32_t"},{32,1,"uint32_t"},{64,0,"int64_t"},{64,1,"uint64_t"}};
static const char *ops[]={"==","!=","<","<=",">",">="};
static const ScTokKind tok[]={SC_TOK_EQEQ,SC_TOK_BANG_EQ,SC_TOK_LT,SC_TOK_LT_EQ,SC_TOK_GT,SC_TOK_GT_EQ};
static const ScLirOp compare[2][6]={
    {LIR_CMP_EQ,LIR_CMP_NE,LIR_CMP_LT,LIR_CMP_LE,LIR_CMP_GT,LIR_CMP_GE},
    {LIR_CMP_EQ,LIR_CMP_NE,LIR_UCMP_LT,LIR_UCMP_LE,LIR_UCMP_GT,LIR_UCMP_GE}};
/* Each bit is zero or one particular input bit. Never assume that
 * unused high bits at an ABI boundary have been sign extended. */
typedef struct {enum {None,Bits,Slot,Literal,Truth} tag; unsigned value,bit[64];} Expr;
static Expr arg(unsigned i){
    Expr x={.tag=Bits};
    for(unsigned j=0;j<64;j++)x.bit[j]=1+i*64+j;
    return x;
}
static Expr extend(Expr x,unsigned n,bool uns){
    NEED(x.tag==Bits&&n&&n<=64);
    for(unsigned j=n;j<64;j++)x.bit[j]=uns?0:x.bit[n-1];
    return x;
}
static void expected(Expr x,unsigned i,Type t,unsigned n,bool u){
    NEED(x.tag==Bits);
    for(unsigned j=0;j<64;j++){
        unsigned k=j<t.width?j:t.width-1;
        bool zero=(j>=t.width&&t.uns)||(j>=n&&u);
        NEED(x.bit[j]==(zero?0:1+i*64+k));
    }
}
static void check(ScLirFunc *f,Type a,Type b,unsigned code){
    unsigned n=(a.width==64||b.width==64)?64:32;
    bool u=(a.uns&&a.width==n)||(b.uns&&b.width==n);
    ScArithPlan p=sc_arith_plan(tok[code],(ScCType){SC_C_INT,a.width,a.uns,false},
        (ScCType){SC_C_INT,b.width,b.uns,false},true);
    NEED(p.type.bits==n&&p.type.is_u==u&&!p.trap_overflow&&p.check==SC_ARITH_NONE);
    Expr reg[64]={},slot[64]={};
    NEED(f->vreg_count<=64&&f->block_count==4);
    ScLirBlock q=f->blocks[0];
    for(unsigned k=0;k<q.inst_count;k++){
        ScLirInst s=q.insts[k];
        op=s.op;
        Expr x=s.a<64?reg[s.a]:(Expr){},y=s.b<64?reg[s.b]:(Expr){},z={};
        NEED(!s.trap_ovf&&!s.vector_lanes);
        switch(op){
        case LIR_NOP:continue;
        case LIR_ARG:NEED((s.loc.reg==7||s.loc.reg==6)&&s.loc.file==SC_ABI_GPR&&!s.loc.from_mem&&s.loc.width==8);z=arg(s.loc.reg==6);break;
        case LIR_ALLOCA:NEED(s.imm==8);z.tag=Slot;z.value=s.dst;break;
        case LIR_STORE:NEED(x.tag==Slot&&y.tag==Bits&&!s.imm);
            slot[x.value]=y;slot[x.value].value=s.size_bytes;continue;
        case LIR_LOAD:NEED(x.tag==Slot&&slot[x.value].value==s.size_bytes&&!s.imm);
            z=extend(slot[x.value],8*s.size_bytes,s.is_unsigned);break;
        case LIR_EXTEND:z=extend(x,8*s.size_bytes,s.is_unsigned);break;
        case LIR_CONST:NEED(s.imm>=0&&s.imm<64);z.tag=Literal;z.value=s.imm;break;
        case LIR_COPY:z=x;break;
        case LIR_SHL:case LIR_SHR:case LIR_SAR:
            NEED(x.tag==Bits&&y.tag==Literal);
            z.tag=Bits;
            for(int j=0;j<64;j++){
                int pos=j+(op==LIR_SHL?-(int)y.value:(int)y.value);
                z.bit[j]=pos>=0&&pos<64?x.bit[pos]:op==LIR_SAR?x.bit[63]:0;
            }
            break;
        default:
            NEED(op==compare[u][code]&&!s.size_bytes);
            expected(x,0,a,n,u);expected(y,1,b,n,u);z.tag=Truth;
        }
        NEED(s.dst<64&&reg[s.dst].tag==None&&z.tag!=None);reg[s.dst]=z;
    }
    NEED(q.term.kind==LIR_TERM_JNZ&&q.term.cond<64&&reg[q.term.cond].tag==Truth);
    for(unsigned j=0;j<2;j++){
        unsigned index=j?q.term.false_target:q.term.target;
        NEED(index<4);
        ScLirBlock r=f->blocks[index];
        NEED(r.inst_count==1&&r.insts->op==LIR_CONST&&r.insts->imm==(j?29:17));
        NEED(r.term.kind==LIR_TERM_RET&&r.term.ret_val==r.insts->dst);
    }
}
static const ScExpr *one,*two,*three,*conditions[384];
static unsigned results[3],count;
void sc_verify_expression(const ScMirFunc *fn,uint32_t b,const ScExpr *e,uint32_t result){
    (void)fn;
    (void)b;
    one=two;two=three;three=e;
    results[0]=results[1];results[1]=results[2];results[2]=result;
}
void sc_verify_condition(const ScMirFunc *fn,uint32_t b,const ScExpr *e,uint32_t yes,uint32_t no){
    NEED(count<384&&!b&&yes==1&&no==2);
    NEED(e==three&&e->kind==SC_EXPR_BINARY&&e->binary.op==tok[count%6]);
    NEED(e->binary.lhs==one&&e->binary.rhs==two);
    NEED(results[0]==0&&results[1]==1&&results[2]==2);
    NEED(fn->blocks[0].stmt_count==5);
    conditions[count++]=e;
}
static void match(FILE *fp,const char *expected){
    while(*expected)NEED(fgetc(fp)==*expected++);
}
static void projections(ScFrontend *fe){
    FILE *out=fopen("build/tests/gd4-width.c","w+");
    NEED(out&&sc_emit_c23(&fe->intern,&fe->sema,&fe->tu,&(ScEmitOptions){},out));
    NEED(!fflush(out)&&!fseek(out,0,SEEK_SET));
    match(out,"/* Generated by safec23 (Backend A: Optimizing C23 Emitter) */\n#include \"safec23.h\"\n#include \"arena.h\"\n#include <math.h>\n#include <stdbool.h>\n#include <stdckdint.h>\n#include <stddef.h>\n#include <stdint.h>\n#include <stdio.h>\n#include <stdlib.h>\n\n");
    NEED(fe->mir.func_count==385&&fe->tu.decl_count==385&&count==384);
    static const ScPrimKind prim[]={SC_PRIM_I8,SC_PRIM_U8,SC_PRIM_I16,SC_PRIM_U16,
        SC_PRIM_I32,SC_PRIM_U32,SC_PRIM_I64,SC_PRIM_U64};
    for(subject=0;subject<384;subject++){
        unsigned ix[]={subject/48,subject/6%8};
        char header[160];
        snprintf(header,sizeof header,"int32_t pred%u([[maybe_unused]] %s x, [[maybe_unused]] %s y)\n{\n",
            subject,types[ix[0]].type,types[ix[1]].type);
        match(out,header);
        match(out,"    if ((({ auto _sc_cmp_a = +(x); auto _sc_cmp_b = +(y); typeof(_sc_cmp_a + _sc_cmp_b) _sc_cmp_x = _sc_cmp_a, _sc_cmp_y = _sc_cmp_b; _sc_cmp_x ");
        match(out,ops[subject%6]);
        match(out," _sc_cmp_y; })) != 0)\n    {\n        return 17;\n    }\n    else\n    {\n        return 29;\n    }\n}\n\n");
        ScMirFunc *f=fe->mir.funcs+subject;
        ScDecl *d=fe->tu.decls[subject];
        NEED(f->block_count==4&&f->local_count==5&&f->name==d->name&&d->func.param_count==2);
        char name[32];
        snprintf(name,sizeof name,"pred%u",subject);
        NEED(!strcmp(sc_intern_str(&fe->intern,f->name),name));
        ScStmt *s=d->func.body->block.stmts[0];
        NEED(s->kind==SC_STMT_IF&&s->if_s.cond==conditions[subject]);
        ScMirBlock *b=f->blocks;
        NEED(b->term.kind==SC_TERM_BRANCH&&b->term.target==1&&b->term.false_target==2);
        NEED(b->term.span.offset==conditions[subject]->span.offset&&b->stmt_count==5);
        NEED(b->stmts[4].kind==SC_MIR_INIT&&b->stmts[4].dst.local==2);
        for(unsigned i=0;i<2;i++){
            ScParam *p=d->func.params+i;
            NEED(p->resolved_type->kind==SC_TY_PRIM&&p->resolved_type->prim==prim[ix[i]]);
            NEED(f->locals[i].decl==p&&f->locals[i].is_param);
            NEED(b->stmts[i].kind==SC_MIR_INIT&&b->stmts[i].dst.local==i);
            NEED(b->stmts[i+2].kind==SC_MIR_READ_PLACE&&b->stmts[i+2].src.local==i);
            ScStmt *r=(i?s->if_s.else_br:s->if_s.then_br)->block.stmts[0];
            NEED(r->kind==SC_STMT_RETURN&&r->ret.expr->kind==SC_EXPR_INT&&r->ret.expr->int_lit.val==(i?29u:17u));
            NEED(b[i+1].term.kind==SC_TERM_RETURN&&b[i+1].term.span.offset==r->span.offset);
        }
    }
    match(out,"int32_t main(void)\n{\n    return pred0(1, 1);\n}\n\n");
    NEED(fgetc(out)==EOF&&!ferror(out)&&!fclose(out));
}
int main(void){
    FILE *s=fopen("build/tests/gd4-width.sc","w");NEED(s);
    for(unsigned j=0;j<384;j++)
        fprintf(s,"int pred%u(%s x, %s y) { if (x %s y) { return 17; } else { return 29; } }\n",
            j,types[j/48].type,types[j/6%8].type,ops[j%6]);
    NEED(fputs("int main(void) { return pred0(1,1); }\n",s)>=0&&!fclose(s));
    ScTargetInfo t;
    NEED(sc_target_parse("x86_64-linux-gnu",&t));
    ScFrontend fe;
    ScFrontendSource input={.path="build/tests/gd4-width.sc"};
    sc_frontend_init(&fe,&(ScFrontendOptions){.sources=&input,.source_count=1,.target=&t,.diagnostics=stderr});
    NEED(sc_frontend_run(&fe,SC_STAGE_CHECKED)==SC_STAGE_CHECKED);
    projections(&fe);
    ScLirProgram l={};
    NEED(sc_lir_lower(&fe.arena,&fe.intern,&fe.diag,&t,&fe.sema,&fe.tu,&l));
    for(phase=0;phase<2;phase++){
        if(phase)sc_lir_optimize(&fe.arena,&l,&t);
        NEED(l.func_count==385);
        for(subject=0;subject<384;subject++){
            char name[32];
            snprintf(name,sizeof name,"pred%u",subject);
            NEED(!strcmp(sc_intern_str(&fe.intern,l.funcs[subject].name),name));
            check(l.funcs+subject,types[subject/48],types[subject/6%8],subject%6);
        }
    }
    sc_frontend_destroy(&fe);
    puts("PASS 384 mixed integer comparisons x 2 phases");
}
