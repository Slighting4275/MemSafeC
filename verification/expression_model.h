/* Admission pass for the generated scalar block language. Visit both arms,
 * including children that are never evaluated on the selected path. */
typedef struct {
    const ScFrontend *fe;
    const ScDecl *d;
    size_t before,nodes;
} ExScope;
static const ScType *ex_binding(ExScope *s,ScSymId id){
    for(size_t i=s->before;i;i--){
        const ScStmt *st=s->d->func.body->block.stmts[i-1];
        if(st->kind==SC_STMT_VAR&&st->var.name==id)return st->var.resolved_type;
    }
    for(size_t i=0;i<s->d->func.param_count;i++){
        const ScParam *p=s->d->func.params+i;
        if(p->name==id)return p->resolved_type;
    }
    return nullptr;
}
static ExStatus ex_tree(ExScope *s,const ScExpr *e,unsigned depth){
    if(depth>128)return EX_LIMIT;
    if(!e||!e->ty||e->ty->kind==SC_TY_ERROR)return EX_INVALID;
    if(!ex_scalar(e->ty))return EX_UNSUPPORTED;
    s->nodes++;
    const ScExpr *child[3]={};
    unsigned n=0;
    switch(e->kind){
    case SC_EXPR_IDENT:{
        const ScType *t=ex_binding(s,e->ident);
        return ex_scalar(t)&&t->prim==e->ty->prim?EX_OK:EX_INVALID;
    }
    case SC_EXPR_INT:return e->int_lit.val<=UINT32_MAX?EX_OK:EX_UNSUPPORTED;
    case SC_EXPR_BOOL:return e->ty->prim==SC_PRIM_BOOL?EX_OK:EX_INVALID;
    case SC_EXPR_CHAR:return e->ty->prim==SC_PRIM_I32?EX_OK:EX_INVALID;
    case SC_EXPR_CAST:child[n++]=e->cast.expr;break;
    case SC_EXPR_UNARY:{
        ScTokKind op=e->unary.op;
        child[n++]=e->unary.operand;
        if(op==SC_TOK_PLUSPLUS||op==SC_TOK_MINUSMINUS){
            if(!child[0]||child[0]->kind!=SC_EXPR_IDENT)return EX_UNSUPPORTED;
            const ScType *t=ex_binding(s,child[0]->ident);
            if(!t||t->is_const)return EX_INVALID;
        }else if(op!=SC_TOK_PLUS&&op!=SC_TOK_MINUS&&op!=SC_TOK_TILDE&&op!=SC_TOK_BANG)return EX_UNSUPPORTED;
        break;
    }
    case SC_EXPR_BINARY:{
        child[n++]=e->binary.lhs;
        child[n++]=e->binary.rhs;
        ScTokKind op=e->binary.op;
        if(ex_compound(op)||op==SC_TOK_EQ){
            if(!child[0]||child[0]->kind!=SC_EXPR_IDENT||e->binary.overwrite)return EX_UNSUPPORTED;
            const ScType *t=ex_binding(s,child[0]->ident);
            if(!t||t->is_const)return EX_INVALID;
        }else{
            uint32_t scratch;
            if(op!=SC_TOK_AMPAMP&&op!=SC_TOK_PIPEPIPE&&ex_op(op,1,1,false,&scratch)!=EX_OK)return EX_UNSUPPORTED;
        }
        break;
    }
    case SC_EXPR_TERNARY:
        child[n++]=e->ternary.cond;child[n++]=e->ternary.then_expr;child[n++]=e->ternary.else_expr;break;
    case SC_EXPR_CALL:{
        const ScExpr *callee=e->call.callee;
        if(!callee||!callee->ty)return EX_INVALID;
        if(callee->kind!=SC_EXPR_IDENT||callee->ty->kind!=SC_TY_FUNC)return EX_UNSUPPORTED;
        const ScDecl *d=ex_resolve(s->fe,callee->ident);
        if(!d||d->func.is_variadic||d->func.is_unsafe||d->func.param_count!=2)return EX_UNSUPPORTED;
        if(e->call.arg_count!=2||!e->call.args||callee->ty->func.param_count!=2||
           !ex_scalar(d->func.resolved_ret_type)||e->ty->prim!=d->func.resolved_ret_type->prim)return EX_INVALID;
        for(unsigned i=0;i<2;i++){
            const ScType *t=d->func.params[i].resolved_type;
            if(!ex_scalar(t)||!ex_scalar(callee->ty->func.params[i])||
               t->prim!=callee->ty->func.params[i]->prim)return EX_INVALID;
            child[n++]=e->call.args[i];
        }
        break;
    }
    default:return EX_UNSUPPORTED;
    }
    for(unsigned i=0;i<n;i++){
        ExStatus status=ex_tree(s,child[i],depth+1);
        if(status!=EX_OK)return status;
    }
    return EX_OK;
}
static ExStatus ex_body(ExScope *s){
    const ScStmt *b=s->d->func.body;
    if(!b||b->kind!=SC_STMT_BLOCK||!ex_scalar(s->d->func.resolved_ret_type))return EX_UNSUPPORTED;
    for(size_t i=0;i<b->block.count;i++){
        const ScStmt *st=b->block.stmts[i];
        s->before=i;
        const ScExpr *e;
        if(st->kind==SC_STMT_RETURN)e=st->ret.expr;
        else if(st->kind==SC_STMT_EXPR)e=st->expr.expr;
        else if(st->kind==SC_STMT_VAR){
            if(!ex_scalar(st->var.resolved_type)||!st->var.init)return EX_UNSUPPORTED;
            e=st->var.init;
        }else return EX_UNSUPPORTED;
        ExStatus status=ex_tree(s,e,0);
        if(status!=EX_OK)return status;
    }
    return b->block.count&&b->block.stmts[b->block.count-1]->kind==SC_STMT_RETURN?EX_OK:EX_INVALID;
}
static void ex_execute(const char *source,const char *stem,unsigned expected,const char *word){
    for(unsigned i=0;i<2;i++){
        char path[100];
        int len=snprintf(path,sizeof path,"build/tests/%s-%s",stem,i?"c":"native");
        REQUIRE(len>0&&(size_t)len<sizeof path);
        Result c=run_command((const char *[]){"build/safec23","build",i?"--backend=filcc":"--backend=native",
            "--no-review",source,"-o",path,nullptr});
        if(c.status)fputs(c.err.data,stderr);
        REQUIRE(!c.status);
        free_result(c);
        Result r=run_command((const char *[]){path,nullptr});
        if(r.status!=(int)expected)fprintf(stderr,"%s got %d expected %u\n",path,r.status,expected);
        REQUIRE(r.status==(int)expected&&!r.err.size&&r.out.size==strlen(word)&&
                (!r.out.size||!memcmp(r.out.data,word,r.out.size)));
        free_result(r);
    }
}
static void ex_generated(ScTargetInfo *target,FILE *out){
    const char *path="build/tests/expression-generated.sc";
    FILE *file=fopen(path,"w");
    REQUIRE(file);
    const char *ops[]={"+","-","*","/","%","&","|","^","<<",">>"};
    const char *cmp[]={"==","!=","<","<=",">",">="};
    fputs("int leaf(int a,int b){return (a*7) ^ (b+3);}\n",file);
    for(unsigned i=0;i<60;i++){
        fprintf(file,"int f%u(int a,int b){int x=a; x %s= b; int y=%sx%s; x = x %s b; "
            "return ((a %s b) %s (x & 1)) ? leaf(y,~x) : leaf(-x,(int)(unsigned char)y);}\n",
            i,ops[i%10],i%4==0?"++":i%4==1?"--":"",i%4==2?"++":i%4==3?"--":"",
            ops[(i+3)%10],cmp[i%6],i%2?"&&":"||");
    }
    fputs("int main(void){int z=0;\n",file);
    for(unsigned i=0;i<60;i++)
        fprintf(file,"int t%u=f%u(leaf(%u, %u), %u); z ^= t%u;\n",i,i,i+1,i%11,1+i%5,i);
    fputs("unsigned u=4294967295U; u+=2U; z^=(int)u; z^='A'; z^=(int)true; return z & 127;}\n",file);
    REQUIRE(!fclose(file));
    ScFrontend fe;
    front_open(&fe,&(ScFrontendSource){.path=path},target);
    const ScDecl *entry=nullptr;
    unsigned bodies=0;
    size_t nodes=0;
    for(size_t i=0;i<fe.tu.decl_count;i++){
        const ScDecl *d=fe.tu.decls[i];
        if(d->kind!=SC_DECL_FUNC||!d->func.body)continue;
        ExScope scope={.fe=&fe,.d=d};
        REQUIRE(ex_body(&scope)==EX_OK);
        nodes+=scope.nodes;
        bodies++;
        if(!d->func.param_count)entry=d;
    }
    REQUIRE(entry&&bodies==62);
    ExScope scope={.fe=&fe,.d=entry};
    ScExpr copy=*entry->func.body->block.stmts[1]->var.init;
    REQUIRE(copy.kind==SC_EXPR_CALL);
    copy.call.arg_count=1;
    REQUIRE(ex_tree(&scope,&copy,0)==EX_INVALID);
    copy.kind=SC_EXPR_GENERIC;
    REQUIRE(ex_tree(&scope,&copy,0)==EX_UNSUPPORTED&&ex_tree(&scope,&copy,129)==EX_LIMIT);
    copy.kind=SC_EXPR_IDENT;
    copy.ident=SC_SYM_NONE;
    REQUIRE(ex_tree(&scope,&copy,0)==EX_INVALID);
    copy.ty=nullptr;
    REQUIRE(ex_tree(&scope,&copy,0)==EX_INVALID);
    FrontRun r={.fe=&fe,.audit=out};
    REQUIRE(front_stmt(&r,entry->func.body)==RETURNED);
    const ScMirFunc *f=nullptr;
    for(size_t i=0;i<fe.mir.func_count;i++)if(fe.mir.funcs[i].name==entry->name)f=fe.mir.funcs+i;
    REQUIRE(f&&front_match(f,&r,out)&&ex_calls==180);
    ex_execute(path,"expression-generated",r.result,"");
    printf("PASS expression translations: %u bodies, %u calls, %zu nodes, %zu steps, result %u\n",
           bodies,ex_calls,nodes,r.count+ex_steps,r.result);
    front_release(&r);
    sc_frontend_destroy(&fe);
}
#include "expression_views.h"
static void expression_tests(void){
    ScTargetInfo target;
    REQUIRE(sc_target_parse("x86_64-linux-gnu",&target));
    FILE *out=fopen("build/tests/expression.trace","w");
    REQUIRE(out);
    ex_generated(&target,out);
    ex_views(&target,out);
    ex_indirect(&target,out);
    ex_pairs();
    REQUIRE(!fclose(out));
}
