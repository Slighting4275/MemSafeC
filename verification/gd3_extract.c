#include "driver/frontend.h"
#include "backend/lir.h"
#include "gd3_format.h"
#include <stdlib.h>
#include <string.h>
/* Observer only. No comparison semantics or expected result tables. */
#define shape(x) do { if(!(x)){fprintf(stderr,"unsupported observation %d\n",__LINE__);exit(2);} }while(0)
#define capacity(x) do {if(!(x))exit(3);}while(0)
static ScFrontend fe;
#ifdef SC_VERIFY_CONDITION
static void solution(unsigned,ScMirFunc *,ScDecl *);
#endif
static Image image={.version=1};
static Word spelling(ScSymId sym){
    const char *s=sc_intern_str(&fe.intern,sym);
    shape(s&&*s&&strlen(s)<=7);
    Word v=0;
    for(;*s;s++)v=v*256+(unsigned char)*s;
    return v;
}
static ScStmt *single(ScStmt *s){
    shape(s&&s->kind==SC_STMT_BLOCK&&s->block.count==1&&!s->block.is_unsafe&&!s->exit.count);
    return s->block.stmts[0];
}
static void syntax(Subject *o,ScDecl *d){
    shape(d->kind==SC_DECL_FUNC&&d->func.param_count==2&&!d->func.is_unsafe&&!d->func.is_variadic);
    o->name=spelling(d->name);
    ScStmt *s=single(d->func.body);
    shape(s->kind==SC_STMT_IF&&!s->exit.count);
    ScExpr *e=s->if_s.cond;
    shape(e&&e->kind==SC_EXPR_BINARY);
    o->op=e->binary.op;
    for(unsigned i=0;i<2;i++){
        ScParam *p=d->func.params+i;
        ScExpr *arg=i?e->binary.rhs:e->binary.lhs;
        shape(p->resolved_type&&p->resolved_type->kind==SC_TY_PRIM&&arg->kind==SC_EXPR_IDENT);
        shape(arg->ty&&arg->ty->kind==SC_TY_PRIM&&arg->ty->prim==p->resolved_type->prim);
        o->params[i]=p->resolved_type->prim;
        o->positions[i]=p->span.offset;
        o->operands[i]=arg->span.offset;
        shape(p->name==arg->ident);
        if(i)o->y=spelling(arg->ident);else o->x=spelling(arg->ident);
        ScStmt *r=single(i?s->if_s.else_br:s->if_s.then_br);
        shape(r->kind==SC_STMT_RETURN&&!r->exit.count&&r->ret.expr->kind==SC_EXPR_INT);
        o->values[i]=r->ret.expr->int_lit.val;
        o->returns[i]=r->span.offset;o->literals[i]=r->ret.expr->span.offset;
    }
}
static bool direct(ScMirPlace p){
    return !p.has_index&&!p.has_deref&&!p.field_depth&&!p.overlap_at&&!p.ref_path;
}
static void observe(Subject *o,ScMirFunc *f,ScDecl *d,unsigned locals){
    shape(f->name==d->name&&f->local_count==locals);
    for(unsigned j=0;j<locals;j++){
        ScMirLocal *l=f->locals+j;
        shape(l->is_param==(j<2)&&l->is_temp==(j>=2)&&!l->is_static);
        if(j<2)shape(l->decl==d->func.params+j&&l->name==d->func.params[j].name);
    }
    capacity(f->block_count<=BLOCKS);
    o->count=f->block_count;
    for(unsigned j=0;j<f->block_count;j++){
        ScMirBlock *b=f->blocks+j;
        capacity(b->stmt_count<=OPS);
        Block *q=o->mir+j;
        *q=(Block){b->stmt_count,b->term.kind,b->term.span.offset,b->term.target,b->term.false_target,0,{}};
        for(unsigned i=0;i<b->stmt_count;i++){
            ScMirStmt *s=b->stmts+i;
            shape(!s->in_unsafe&&direct(s->src)&&direct(s->dst));
            q->code[i]=(Ins){.op=s->kind,.dst=s->dst.local,.a=s->src.local,.imm=s->span.offset};
        }
    }
}
static void native(Subject *o,ScLirFunc *f,unsigned pass){
    shape(spelling(f->name)==o->name&&f->param_count==2);
    capacity(f->block_count<=BLOCKS&&f->vreg_count<=REGS);
    Program *p=o->native+pass;
    p->count=f->block_count;p->regs=f->vreg_count;
    for(unsigned j=0;j<f->block_count;j++){
        ScLirBlock *b=f->blocks+j;
        if(b->term.kind==LIR_TERM_RET){
            ScLirAbiLoc loc=b->term.ret_locs[0];
            shape(b->term.ret_loc_count==1&&!loc.from_mem&&loc.file==SC_ABI_GPR&&loc.reg==0&&loc.width==8);
        }
        capacity(b->inst_count<=OPS);
        Block *q=p->bb+j;
        *q=(Block){b->inst_count,b->term.kind,b->term.cond,b->term.target,b->term.false_target,b->term.ret_val,{}};
        for(unsigned i=0;i<b->inst_count;i++){
            ScLirInst *s=b->insts+i;
            shape(!s->vector_lanes);
            q->code[i]=(Ins){s->op,s->dst,s->a,s->b,(Word)s->imm,s->size_bytes,s->is_unsigned,s->trap_ovf};
            if(s->op==LIR_ARG){shape(s->loc.file==SC_ABI_GPR&&!s->loc.from_mem);q->code[i].imm=s->loc.reg;q->code[i].bytes=s->loc.width;}
        }
    }
}
int main(int argc,char **argv){
    if(argc!=3)return 4;
    ScTargetInfo t;
    shape(sc_target_parse("x86_64-linux-gnu",&t));
    ScFrontendSource input={.path=argv[1]};
    sc_frontend_init(&fe,&(ScFrontendOptions){.sources=&input,.source_count=1,.target=&t,.diagnostics=stderr});
    shape(sc_frontend_run(&fe,SC_STAGE_CHECKED)==SC_STAGE_CHECKED);
    shape(fe.tu.decl_count==FUNCTIONS+1&&fe.mir.func_count==FUNCTIONS+1);
    for(unsigned i=0;i<FUNCTIONS;i++){
        syntax(image.fn+i,fe.tu.decls[i]);
        observe(image.fn+i,fe.mir.funcs+i,fe.tu.decls[i],5);
#ifdef SC_VERIFY_CONDITION
        solution(i,fe.mir.funcs+i,fe.tu.decls[i]);
#endif
    }
    ScLirProgram l={};
    shape(sc_lir_lower(&fe.arena,&fe.intern,&fe.diag,&t,&fe.sema,&fe.tu,&l));
    for(unsigned pass=0;pass<2;pass++){
        if(pass)sc_lir_optimize(&fe.arena,&l,&t);
        shape(l.func_count==FUNCTIONS+1);
        for(unsigned i=0;i<FUNCTIONS;i++)native(image.fn+i,l.funcs+i,pass);
    }
    sc_frontend_destroy(&fe);
    FILE *out=fopen(argv[2],"wb");
    if(!out||fwrite(&image,1,sizeof image,out)!=sizeof image||fclose(out))return 4;
    return 0;
}
