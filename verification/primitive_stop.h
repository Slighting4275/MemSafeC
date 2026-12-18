#include "sema/builtins.h"
/* One typed external exit at the head of a selected cleanup. Subsequent
 * static epilogue code is not part of the concrete prefix. */
static void pr_stop(FILE *io,bool emit,ScTargetInfo *target,PrGraph *g){
    ScFrontend fe;
    const char *path="verification/primitive_stop.sc";
    front_open(&fe,&(ScFrontendSource){.path=path},target);
    const ScDecl *d=nullptr;
    for(size_t i=0;i<fe.tu.decl_count;i++){
        const ScDecl *a=fe.tu.decls[i];
        if(a->kind==SC_DECL_FUNC&&a->func.body){REQUIRE(!d);d=a;}
    }
    REQUIRE(d&&!d->func.param_count);
    const ScStmt *s=d->func.body;
    REQUIRE(s->kind==SC_STMT_BLOCK&&s->block.count==3);
    const ScStmt *var=s->block.stmts[0],*reg=s->block.stmts[1],*ret=s->block.stmts[2];
    REQUIRE(var->kind==SC_STMT_VAR&&var->var.init&&var->var.init->kind==SC_EXPR_INT&&
            var->var.init->int_lit.val==37&&reg->kind==SC_STMT_DEFER&&ret->kind==SC_STMT_RETURN);
    const ScStmt *body=reg->defer_s.body;
    size_t at=0;
    front_action(&ret->exit,&at,SC_EXIT_DEFER,body);
    REQUIRE(body->kind==SC_STMT_BLOCK&&body->block.count==1&&body->block.stmts[0]->kind==SC_STMT_EXPR);
    const ScExpr *call=body->block.stmts[0]->expr.expr;
    REQUIRE(call->kind==SC_EXPR_CALL&&call->call.arg_count==1&&call->call.callee->kind==SC_EXPR_IDENT);
    ScSymId name=call->call.callee->ident;
    const ScBuiltin *bi=sc_builtin_find(sc_intern_str(&fe.intern,name));
    REQUIRE(bi&&bi->id==SC_BI_EXIT);
    *g=(PrGraph){};
    pr_silent(g,'h',s->span);
    pr_stmt(g,var);
    pr_silent(g,'f',reg->span);
    REQUIRE(ret->ret.expr&&ret->ret.expr->kind==SC_EXPR_INT);
    const void *value=pr_expr(g,ret->ret.expr);
    pr_append(g,'c',(FrontEvent){.span=ret->span,.op=SC_MIR_RETURN_VAL,.src=value});
    pr_silent(g,'s',body->span);
    pr_silent(g,'h',body->span);
    const void *arg=pr_expr(g,call->call.args[0]);
    REQUIRE(arg==var);
    unsigned cut=pr_append(g,'p',(FrontEvent){.span=call->span,.op=SC_MIR_CALL,.arg={arg},.callee=name});
    g->node[cut].next=0;
    PrProof proof={};
    const ScMirFunc *f=ex_mir(&fe,d);
    if(emit)pr_propose(g,f,&proof);
    REQUIRE(pr_certificate(io,emit,g,f,&proof));
    if(!emit){
        g->node[cut].next=1;
        REQUIRE(!pr_check(g,f,&proof));
        g->node[cut].next=0;
        g->node[cut].e.callee=SC_SYM_NONE;
        REQUIRE(!pr_check(g,f,&proof));
        ex_execute(path,"primitive-stop",37,"");
        ex_execute("verification/primitive_order.sc","primitive-order",0,"123456");
        Result r=run_command((const char *[]){"build/safec23","build","--backend=filcc","--no-review",
            "verification/primitive_unused.sc","-o","build/tests/primitive-unused",nullptr});
        REQUIRE(r.status==1&&r.err.data&&strstr(r.err.data,"unused variable")&&strstr(r.err.data,"unrelated"));
        free_result(r);
        printf("PASS primitive terminal: %u cuts, external exit 37, 2 mutations, unrelated unused rejected\n",g->count);
    }
    sc_frontend_destroy(&fe);
}
