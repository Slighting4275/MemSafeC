#include <stddef.h>
#include "driver/frontend.h"
#include "backend/lir.h"
#include "sema/exits.h"
#include "check/moveck.c"
#include "check/borrowck.c"
#include "gd5_format.h"
#include <string.h>
#include <stdlib.h>
#define require(x) do { if(!(x)){fprintf(stderr,"GD5 unsupported %d\n",__LINE__);exit(2);} }while(0)
static ScFrontend fe;
static Graph g={.version=5};
static unsigned sites;
static const ScExpr *prev,*last,*first;
static unsigned left,right,result;
static const char *name(ScSymId id){return id?sc_intern_str(&fe.intern,id):"-";}
static bool walk(ScSymId id){return !strcmp(name(id),"walk");}
void sc_verify_expression(const ScMirFunc *f,uint32_t b,const ScExpr *e,uint32_t r){
    (void)b;
    if(!walk(f->name))return;
    first=prev;prev=last;last=e;
    left=right;right=result;result=r;
}
void sc_verify_condition(const ScMirFunc *f,uint32_t b,const ScExpr *e,uint32_t t,uint32_t u){
    if(!walk(f->name))return;
    require(sites<6&&last==e&&e->kind==SC_EXPR_BINARY&&first==e->binary.lhs&&prev==e->binary.rhs);
    g.origin[sites++]=(Origin5){e->span.offset,e->binary.op,left,right,result,b,t,u};
}
static unsigned local(const ScMirFunc *f,const char *s){
    for(unsigned i=0;i<f->local_count;i++)if(!strcmp(name(f->locals[i].name),s))return i;
    exit(2);
}
static void sc_verify_dynamic(const ScMirFunc *f,ScLoan *l,unsigned n,unsigned **maps,
                              ScBorrowState *in,ScBorrowState *out,ScBorrowState *tmp){
    if(!walk(f->name))return;
    require(f->block_count<=Blocks&&n==2&&l[0].is_mut&&l[1].is_mut&&l[1].place.has_deref);
    g.parent=l[0].place.local;g.child=l[1].place.local;
    g.ancestor=sc_bitset_test(&l[1].parents,0)+2*sc_bitset_test(&l[1].ancestors,0);
    unsigned p=local(f,"p"),c=local(f,"c"),sz=f->local_count+f->loan_slots;
    for(unsigned i=0;i<f->block_count;i++){
        ScMirBlock b=f->blocks[i];
        require(b.stmt_count<=Rows);
        sc_bstate_copy(tmp,in+i,sz);
        for(unsigned j=0;j<b.stmt_count;j++){
            ScMirBlock one={.stmts=b.stmts+j,.stmt_count=1};
            require(!sc_transfer_borrow_block(f,&one,l,n,maps[i]+j,tmp,nullptr));
            g.cfg[0][i].row[j].arg=sc_bitset_test(tmp->loans+p,0)+2*sc_bitset_test(tmp->loans+c,1)
                +4*!!tmp->invalid[p]+8*!!tmp->invalid[c];
        }
        require(sc_bstate_equals(tmp,out+i,sz));
    }
}
static void mir(ScMirFunc *f){
    unsigned n=f->local_count;
    require(n<=64&&f->block_count<=Blocks&&sites==6);
    g.locals=n;
    const char *names[]={"x","end","cut","stop","outer","n","p","item","slots","c","t"};
    unsigned ids[]={0,1,2,3,4,7,9,12,18,23,28};
    for(unsigned j=0;j<11;j++)require(local(f,names[j])==ids[j]);
    const ScStmt *decl=f->locals[local(f,"item")].decl;
    require(decl&&decl->kind==SC_STMT_VAR&&decl->var.drop_flag);
    for(unsigned k=0;k<2;k++){
        ScMoveState in[64*Blocks]={},out[64*Blocks]={},tmp[64];
        sc_moves_fixpoint(f,k?sc_mv_join_may:sc_mv_join,in,out,tmp);
        for(unsigned i=0;i<f->block_count;i++){
            Block5 *q=&g.cfg[0][i];
            for(unsigned j=0;j<n;j++)if(out[n*i+j]==SC_MV_INIT)
                *(k?&q->may:&q->must)|=1ULL<<j;
        }
    }
    for(unsigned i=0;i<f->block_count;i++){
        ScMirBlock b=f->blocks[i];
        Block5 *q=&g.cfg[0][i];
        q->count=b.stmt_count;q->term=b.term.kind;q->yes=b.term.target;q->no=b.term.false_target;
        for(unsigned j=0;j<b.stmt_count;j++){
            ScMirStmt s=b.stmts[j];
            Op *r=q->row+j;
            *r=(Op){s.kind,s.dst.local,s.src.local,s.src.field_depth,s.span.offset,
                s.origin?s.origin->clears_drop_flag+2*s.origin->sets_drop_flag:0,0,r->arg};
            if(s.src.field_depth)r->uns=s.src.fields[0];
            if(s.kind==SC_MIR_DROP){
                require(s.exit_action);
                ScDropPlan plan=sc_exit_drop_plan(s.exit_action);
                r->width=plan.guard;
                r->uns=plan.flag==f->locals[s.dst.local].name;
            }
            if(s.kind==SC_MIR_CALL){
                require(!strcmp(name(s.callee_name),i==4?"consume":"sc_print_i64"));
                require(s.call_arg_count==1);r->b=s.call_args[0];
            }
        }
    }
}
static void lir(ScLirFunc *f,unsigned phase){
    require(f->block_count<=Blocks);
    for(unsigned i=0;i<f->block_count;i++){
        ScLirBlock b=f->blocks[i];
        require(b.inst_count<=Rows);
        Block5 *q=&g.cfg[phase][i];
        *q=(Block5){.count=b.inst_count,.term=b.term.kind,.test=b.term.cond,.yes=b.term.target,
            .no=b.term.false_target,.ret=b.term.ret_val};
        for(unsigned j=0;j<b.inst_count;j++){
            ScLirInst s=b.insts[j];
            Op *r=q->row+j;
            *r=(Op){s.op,s.dst,s.a,s.b,s.imm,s.size_bytes,s.is_unsigned,0};
            if(s.op==LIR_ARG)r->k=s.loc.reg;
            if(s.op==LIR_CALL){
                require(s.arg_count==1);r->arg=s.args[0];
                r->k=!strcmp(name(s.callee),"show")?1:!strcmp(name(s.callee),"consume")?2:0;
                require(r->k||!strcmp(name(s.callee),"_sc_drop_struct_Pair"));
            }
        }
    }
}
int main(int argc,char **argv){
    if(argc!=3)return 4;
    ScTargetInfo t;
    require(sc_target_parse("x86_64-linux-gnu",&t));
    ScFrontendSource input={.path=argv[1]};
    sc_frontend_init(&fe,&(ScFrontendOptions){.sources=&input,.source_count=1,.target=&t,.diagnostics=stderr});
    require(sc_frontend_run(&fe,SC_STAGE_CHECKED)==SC_STAGE_CHECKED);
    for(unsigned i=0;i<fe.mir.func_count;i++)if(walk(fe.mir.funcs[i].name))mir(fe.mir.funcs+i);
    ScLirProgram l={};
    require(sc_lir_lower(&fe.arena,&fe.intern,&fe.diag,&t,&fe.sema,&fe.tu,&l));
    for(unsigned k=1;k<=2;k++){
        if(k==2)sc_lir_optimize(&fe.arena,&l,&t);
        for(unsigned i=0;i<l.func_count;i++)if(walk(l.funcs[i].name))lir(l.funcs+i,k);
    }
    sc_frontend_destroy(&fe);
    FILE *out=fopen(argv[2],"wb");
    if(!out||fwrite(&g,1,offsetof(Graph,cfg),out)!=offsetof(Graph,cfg))return 4;
    for(unsigned p=0;p<3;p++)for(unsigned b=0;b<Blocks;b++){
        Block5 *q=&g.cfg[p][b];
        size_t len=offsetof(Block5,row)+q->count*sizeof(Op);
        if(fwrite(q,1,len,out)!=len)return 4;
    }
    /* Untrusted visit proposal, including the final false header if reached. */
    const unsigned args[][4]={{4,6,6,0},{0,0,1,0},{0,4,2,0},{0,4,3,1},{0,4,0,2}};
    for(unsigned i=0;i<5;i++){
        const unsigned *a=args[i];
        for(unsigned x=a[0];;x++){
            bool body=x<a[1],m=body&&x<a[2],r=m&&!x;
            unsigned y=x+body;
            Visit v={i+1,x-a[0],x,a[1],a[2],a[3],m,r,body&&(!m||r),y,
                !body?0:y==a[3]?1:y==5?2:y<a[2]?3:4};
            if(!fwrite(&v,sizeof v,1,out))return 4;
            if(v.route<3)break;
        }
    }
    return fclose(out)?4:0;
}
