/* Share only the production record writer with GD3. */
#define main extract_base
#include "gd3_extract.c"
#undef main
#include "gd4_format.h"
#include "check/moveck.c"

static Proof proof={.version=4};
static unsigned count;
static const ScExpr *last,*previous,*first;
static unsigned block,local,left,right;
static const ScExpr *sites[FUNCTIONS+2];

void sc_verify_expression(const ScMirFunc *f,uint32_t b,const ScExpr *e,uint32_t result){
    (void)f;
    first=previous;previous=last;last=e;
    left=right;right=local;local=result;block=b;
}
void sc_verify_condition(const ScMirFunc *f,uint32_t b,const ScExpr *e,uint32_t t,uint32_t u){
    capacity(count<FUNCTIONS+2);
    shape(e==last&&b==block&&e->kind==SC_EXPR_BINARY);
    shape(first==e->binary.lhs&&previous==e->binary.rhs);
    sites[count]=e;
    proof.origin[count++]=(Origin){spelling(f->name),b,t,u,e->binary.op,e->span.offset,
        left,right,local,f->blocks[b].stmt_count,0,0};
}
static void solution(unsigned index,ScMirFunc *f,ScDecl *d){
    Origin *o=proof.origin+index;
    ScStmt *s=d->func.body->block.stmts[0];
    shape(sites[index]==(s->kind==SC_STMT_WHILE?s->while_s.cond:s->if_s.cond));
    capacity(f->local_count<=64&&f->block_count<=BLOCKS);
    shape(o->block<f->block_count);
    for(unsigned pass=0;pass<2;pass++){
        ScMoveState in[64*BLOCKS]={},out[64*BLOCKS]={},tmp[64];
        sc_moves_fixpoint(f,pass?sc_mv_join_may:sc_mv_join,in,out,tmp);
        for(unsigned j=0;j<f->local_count;j++)
            if(out[o->block*f->local_count+j]==SC_MV_INIT)
                *(pass?&o->may:&o->must)|=1ULL<<j;
    }
}
static void loop(Subject *o,ScDecl *d){
    shape(d->func.param_count==2&&d->func.body->block.count==2);
    ScStmt *w=d->func.body->block.stmts[0],*r=d->func.body->block.stmts[1];
    shape(w->kind==SC_STMT_WHILE&&r->kind==SC_STMT_RETURN&&!r->exit.count);
    ScExpr *e=w->while_s.cond;
    o->name=spelling(d->name);o->op=e->binary.op;
    for(unsigned i=0;i<2;i++){
        ScParam *p=d->func.params+i;
        ScExpr *arg=i?e->binary.rhs:e->binary.lhs;
        shape(arg->kind==SC_EXPR_IDENT&&arg->ident==p->name&&arg->ty->prim==SC_PRIM_U64);
        o->params[i]=p->resolved_type->prim;o->positions[i]=p->span.offset;
        o->operands[i]=arg->span.offset;
        if(i)o->y=spelling(p->name);else o->x=spelling(p->name);
    }
    ScStmt *body=single(w->while_s.body);
    shape(body->kind==SC_STMT_EXPR);
    ScExpr *a=body->expr.expr;
    shape(a->kind==SC_EXPR_BINARY&&a->binary.op==SC_TOK_EQ);
    ScExpr *v=a->binary.rhs;
    shape(v->kind==SC_EXPR_BINARY&&v->binary.op==SC_TOK_PLUS);
    shape(a->binary.lhs->kind==SC_EXPR_IDENT&&v->binary.lhs->kind==SC_EXPR_IDENT);
    shape(a->binary.lhs->ident==d->func.params->name&&v->binary.lhs->ident==d->func.params->name);
    shape(v->binary.rhs->kind==SC_EXPR_INT&&v->binary.rhs->int_lit.val==1);
    shape(r->ret.expr->kind==SC_EXPR_INT);
    o->values[0]=r->ret.expr->int_lit.val;o->returns[0]=r->span.offset;o->literals[0]=r->ret.expr->span.offset;
}
int main(int argc,char **argv){
    if(argc!=5)return 4;
    if(extract_base(3,argv))return 4;
    shape(count==FUNCTIONS);
    ScTargetInfo t;
    shape(sc_target_parse("x86_64-linux-gnu",&t));
    ScFrontendSource input={.path=argv[3]};
    sc_frontend_init(&fe,&(ScFrontendOptions){.sources=&input,.source_count=1,.target=&t,.diagnostics=stderr});
    shape(sc_frontend_run(&fe,SC_STAGE_CHECKED)==SC_STAGE_CHECKED);
    shape(count==FUNCTIONS+2&&fe.tu.decl_count==3&&fe.mir.func_count==3);
    loop(&proof.loop,fe.tu.decls[0]);syntax(&proof.mixed,fe.tu.decls[1]);
    for(unsigned i=0;i<2;i++){
        ScMirFunc *f=fe.mir.funcs+i;
        solution(FUNCTIONS+i,f,fe.tu.decls[i]);
        observe(i?&proof.mixed:&proof.loop,f,fe.tu.decls[i],f->local_count);
    }
    ScLirProgram l={};
    shape(sc_lir_lower(&fe.arena,&fe.intern,&fe.diag,&t,&fe.sema,&fe.tu,&l));
    for(unsigned pass=0;pass<2;pass++){
        if(pass)sc_lir_optimize(&fe.arena,&l,&t);
        native(&proof.loop,l.funcs,pass);native(&proof.mixed,l.funcs+1,pass);
    }
    sc_frontend_destroy(&fe);
    FILE *out=fopen(argv[4],"wb");
    if(!out||fwrite(&proof,1,sizeof proof,out)!=sizeof proof)return 4;
    /* Two specializations of the symbolic loop rule. */
    Origin o=proof.origin[FUNCTIONS];
    for(unsigned a=1;a<=2;a++){
        Word x=a;
        for(unsigned visit=0;;visit++){
            bool again=x<4;
            Step step={a,visit,o.site,x,4,again?o.yes:o.no,x+again,3,0,0};
            if(fwrite(&step,sizeof step,1,out)!=1)return 4;
            if(!again)break;
            x++;
        }
    }
    return fclose(out)?4:0;
}
