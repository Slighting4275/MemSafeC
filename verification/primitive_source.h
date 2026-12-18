/* Source operational graph. No MIR positions or lowering calls here. Nodes
 * are allocated in syntax order. Edges, including loop cuts, are explicit. */
enum { PR_LIMIT=1024 };
typedef struct {
    char rule;
    FrontEvent e;
    unsigned next,other;
} PrNode;
typedef struct {
    PrNode node[PR_LIMIT];
    const void *decl[PR_LIMIT];
    ScSymId name[PR_LIMIT];
    const ScStmt *arena;
    unsigned count,depth;
} PrGraph;
static unsigned pr_append(PrGraph *g,char rule,FrontEvent event){
    REQUIRE(g->count<PR_LIMIT);
    unsigned n=g->count++;
    g->node[n]=(PrNode){rule,event,n+1,0};
    return n;
}
static void pr_silent(PrGraph *g,char rule,ScSpan span){
    pr_append(g,rule,(FrontEvent){.span=span});
}
static void pr_bind(PrGraph *g,ScSymId name,const void *key,ScSpan span,const void *value){
    REQUIRE(g->depth<PR_LIMIT);
    g->name[g->depth]=name;
    g->decl[g->depth++]=key;
    pr_append(g,'i',(FrontEvent){.span=span,.op=SC_MIR_INIT,.src=value,.dst=key});
}
static const void *pr_find(const PrGraph *g,const ScExpr *e){
    REQUIRE(e->kind==SC_EXPR_IDENT);
    for(unsigned j=g->depth;j;j--)if(e->ident==g->name[j-1])return g->decl[j-1];
    REQUIRE(false);
    return nullptr;
}
static const void *pr_expr(PrGraph *g,const ScExpr *e){
    REQUIRE(e&&ex_scalar(e->ty));
    ScSpan p=e->span;
    switch(e->kind){
    case SC_EXPR_IDENT:{
        const void *key=pr_find(g,e);
        pr_append(g,'r',(FrontEvent){.op=SC_MIR_READ_PLACE,.src=key,.span=p});
        return key;
    }
    case SC_EXPR_INT:break;
    case SC_EXPR_CALL:{
        REQUIRE(e->call.arg_count==2&&e->call.callee->kind==SC_EXPR_IDENT);
        const void *a=pr_expr(g,e->call.args[0]);
        const void *b=pr_expr(g,e->call.args[1]);
        pr_append(g,'a',(FrontEvent){.op=SC_MIR_CALL,.dst=e,.temporary=e,.span=p,
            .callee=e->call.callee->ident,.arg={a,b}});
        return e;
    }
    case SC_EXPR_BINARY:{
        ScTokKind op=e->binary.op;
        const ScExpr *lhs=e->binary.lhs;
        if(op==SC_TOK_EQ||op==SC_TOK_PLUS_EQ){
            REQUIRE(!e->binary.overwrite);
            const void *dst=pr_find(g,lhs);
            pr_silent(g,'d',lhs->span); /* direct lvalue, no read */
            const void *src=pr_expr(g,e->binary.rhs);
            if(op==SC_TOK_EQ){
                pr_append(g,'w',(FrontEvent){.span=p,.op=SC_MIR_WRITE_PLACE,.src=src,.dst=dst});
                pr_append(g,'w',(FrontEvent){.span=p,.op=SC_MIR_RESET_TAG,.dst=dst});
                return src;
            }
            pr_append(g,'r',(FrontEvent){.span=p,.op=SC_MIR_READ_PLACE,.src=dst});
            pr_append(g,'w',(FrontEvent){.span=p,.op=SC_MIR_WRITE_PLACE,.dst=dst});
        }else{
            REQUIRE(op==SC_TOK_PLUS||op==SC_TOK_LT||op==SC_TOK_EQEQ);
            pr_expr(g,lhs);
            pr_expr(g,e->binary.rhs);
        }
        break;
    }
    default:REQUIRE(false);
    }
    pr_silent(g,'v',p);
    pr_append(g,'t',(FrontEvent){.span=p,.op=SC_MIR_INIT,.dst=e,.temporary=e});
    return e;
}
static void pr_stmt(PrGraph *g,const ScStmt *s);
static void pr_block(PrGraph *g,const ScStmt *s,bool function){
    unsigned base=g->depth;
    const ScStmt **stack=nullptr;
    unsigned registered[PR_LIMIT];
    size_t cap=0,n=0,at=0;
    pr_silent(g,'h',s->span);
    REQUIRE(s->kind==SC_STMT_BLOCK&&!s->block.is_unsafe);
    const ScExitPlan *exit=&s->exit;
    for(size_t i=0;i<s->block.count;i++){
        const ScStmt *x=s->block.stmts[i];
        if(x->kind==SC_STMT_DEFER){
            if(n==cap)stack=ex_grow(stack,&cap,sizeof *stack);
            REQUIRE(n<PR_LIMIT);
            registered[n]=g->depth;
            stack[n++]=x->defer_s.body;
            pr_silent(g,'f',x->span);
        }else if(function&&i+1==s->block.count){
            REQUIRE(x->kind==SC_STMT_RETURN&&x->ret.expr);
            const void *value=pr_expr(g,x->ret.expr);
            pr_append(g,'c',(FrontEvent){.span=x->span,.op=SC_MIR_RETURN_VAL,.src=value});
            exit=&x->exit;
        }else pr_stmt(g,x);
    }
    while(n){
        const ScStmt *body=stack[--n];
        g->depth=registered[n];
        front_action(exit,&at,SC_EXIT_DEFER,body);
        pr_silent(g,'s',body->span);
        pr_stmt(g,body);
    }
    REQUIRE(at==exit->count);
    free(stack);
    g->depth=base;
    pr_silent(g,'g',s->span);
}
static void pr_stmt(PrGraph *g,const ScStmt *s){
    switch(s->kind){
    case SC_STMT_BLOCK:pr_block(g,s,false);break;
    case SC_STMT_EXPR:pr_expr(g,s->expr.expr);break;
    case SC_STMT_VAR:{
        REQUIRE(!s->var.is_static&&ex_scalar(s->var.resolved_type));
        const void *key=pr_expr(g,s->var.init);
        pr_bind(g,s->var.name,s,s->span,key);
        break;
    }
    case SC_STMT_IF:case SC_STMT_WHILE:{
        bool loop=s->kind==SC_STMT_WHILE;
        const ScExpr *cond=loop?s->while_s.cond:s->if_s.cond;
        unsigned start=g->count;
        REQUIRE(cond->kind==SC_EXPR_BINARY);
        pr_expr(g,cond);
        unsigned test=pr_append(g,'b',(FrontEvent){.branch=true,.span=cond->span});
        const ScStmt *body=loop?s->while_s.body:s->if_s.then_br;
        REQUIRE(body->kind==SC_STMT_BLOCK);
        pr_stmt(g,body);
        unsigned end=g->count-1;
        g->node[test].other=g->count;
        if(!loop&&s->if_s.else_br){
            REQUIRE(s->if_s.else_br->kind==SC_STMT_BLOCK);
            pr_stmt(g,s->if_s.else_br);
        }
        g->node[end].next=loop?start:g->count;
        break;
    }
    case SC_STMT_ARENA:{
        const ScStmt *old=g->arena;
        g->arena=s;
        pr_append(g,'o',(FrontEvent){.op=SC_MIR_ARENA_ENTER,.span=s->span,.region=s});
        pr_stmt(g,s->arena_s.body);
        pr_append(g,'z',(FrontEvent){.op=SC_MIR_ARENA_EXIT,.span=s->span,.region=s});
        g->arena=old;
        break;
    }
    case SC_STMT_ARENA_RESET:
        REQUIRE(g->arena&&s->arena_op.name==g->arena->arena_s.name);
        pr_append(g,'y',(FrontEvent){.op=SC_MIR_ARENA_RESET,.span=s->span,.region=g->arena});
        break;
    default:REQUIRE(false);
    }
}
static void pr_source(PrGraph *g,const ScDecl *d){
    *g=(PrGraph){};
    REQUIRE(d->func.param_count==2&&ex_scalar(d->func.resolved_ret_type));
    for(unsigned j=0;j<2;j++){
        const ScParam *p=d->func.params+j;
        REQUIRE(ex_scalar(p->resolved_type));
        pr_bind(g,p->name,p,p->span,nullptr);
    }
    pr_block(g,d->func.body,true);
    pr_silent(g,'x',d->span);
}
