/* Independent scalar checked-tree evaluator. Emit obligations before consulting MIR.
 * A name resolves in the dynamic stack. A declaration is a pointer, never a spelling. */
#include "expression_scalar.h"
typedef struct { uint32_t value; const void *key; } FrontValue;
typedef struct {
    ScSymId name;
    FrontValue cell;
    size_t instance;
} FrontBinding;
typedef struct {
    ScMirStmtKind op;
    ScSpan span;
    const void *dst,*src,*arg[2];
    const ScExpr *temporary;
    ScSymId callee;
    bool branch,taken;
    const ScStmt *region;
    size_t source_instance,dest_instance;
} FrontEvent;
typedef struct {
    FrontBinding *env;
    FrontEvent *trace;
    size_t bindings,events;
    const ScFrontend *fe;
    FILE *audit;
    unsigned level;
    size_t constructions;
    size_t depth,count;
    unsigned deferred;
    unsigned executions,iterations,falls,jumps,switches;
    ScSymId jump;
    const ScStmt *arena;
    ScSpan abrupt;
    const ScStmt *edge;
    size_t consumed;
    uint32_t result;
} FrontRun;
static FrontBinding *front_lookup(FrontRun *r,ScSymId name) {
    for(size_t i=r->depth;i;i--)if(r->env[i-1].name==name)return &r->env[i-1];
    REQUIRE(false);
    return nullptr;
}
static void front_push(FrontRun *r,ScSymId name,const void *decl,uint32_t value) {
    if(r->depth==r->bindings)r->env=ex_grow(r->env,&r->bindings,sizeof *r->env);
    r->env[r->depth++]=(FrontBinding){name,{value,decl},++r->constructions};
}
static void front_event(FrontRun *r,FrontEvent event) {
    for(size_t i=r->depth;i;i--){
        const FrontBinding *b=r->env+i-1;
        if(event.src==b->cell.key)event.source_instance=b->instance;
        if(event.dst==b->cell.key)event.dest_instance=b->instance;
    }
    if(r->count==r->events)r->trace=ex_grow(r->trace,&r->events,sizeof *r->trace);
    r->trace[r->count++]=event;
}
static void front_test(FrontRun *r,const ScExpr *e,uint32_t v) {
    if(e->kind==SC_EXPR_INT||e->kind==SC_EXPR_BOOL)return;
    front_event(r,(FrontEvent){.span=e->span,.branch=true,.taken=v!=0});
}
static unsigned front_expr_hits[256],front_stmt_hits[256],front_mir_hits[256],front_term_hits[256];
static uint32_t front_invoke(FrontRun *,const ScExpr *,uint32_t,uint32_t);
static FrontValue front_eval(FrontRun *r,const ScExpr *e) {
    REQUIRE(e&&ex_scalar(e->ty));
    if(!r->level)front_expr_hits[e->kind]++;
    FrontValue v={.key=e};
    switch(e->kind){
    case SC_EXPR_INT:v.value=(uint32_t)e->int_lit.val;break;
    case SC_EXPR_IDENT:{
        FrontValue id=front_lookup(r,e->ident)->cell;
        front_event(r,(FrontEvent){.op=SC_MIR_READ_PLACE,.span=e->span,.src=id.key});
        return id;
    }
    case SC_EXPR_CALL:{
        REQUIRE(e->call.arg_count==2 && e->call.callee->kind==SC_EXPR_IDENT);
        FrontValue a=front_eval(r,e->call.args[0]);
        FrontValue b=front_eval(r,e->call.args[1]);
        front_event(r,(FrontEvent){.op=SC_MIR_CALL,.span=e->span,.dst=e,.temporary=e,
            .callee=e->call.callee->ident,.arg={a.key,b.key}});
        v.value=front_invoke(r,e,a.value,b.value);
        return v;
    }
    case SC_EXPR_TERNARY:{
        uint32_t c=front_eval(r,e->ternary.cond).value;
        front_test(r,e->ternary.cond,c);
        const ScExpr *arm=c?e->ternary.then_expr:e->ternary.else_expr;
        FrontValue x=front_eval(r,arm);
        front_event(r,(FrontEvent){.op=SC_MIR_INIT,.span=arm->span,.dst=e,.temporary=e,.src=x.key});
        v.value=x.value;
        return v;
    }
    case SC_EXPR_UNARY:{
        ScTokKind op=e->unary.op;
        const ScExpr *arg=e->unary.operand;
        if(op==SC_TOK_PLUSPLUS||op==SC_TOK_MINUSMINUS){
            REQUIRE(arg->kind==SC_EXPR_IDENT);
            FrontValue *cell=&front_lookup(r,arg->ident)->cell;
            front_event(r,(FrontEvent){.op=SC_MIR_READ_PLACE,.span=e->span,.src=cell->key});
            uint32_t old=cell->value;
            cell->value=ex_cast(op==SC_TOK_PLUSPLUS?old+1:old-1,arg->ty->prim);
            front_event(r,(FrontEvent){.op=SC_MIR_WRITE_PLACE,.span=e->span,.dst=cell->key});
            v.value=e->unary.is_postfix?old:cell->value;
        }else{
            uint32_t a=front_eval(r,arg).value;
            REQUIRE(op==SC_TOK_TILDE||op==SC_TOK_MINUS||op==SC_TOK_PLUS||op==SC_TOK_BANG);
            v.value=op==SC_TOK_TILDE?~a:op==SC_TOK_MINUS?0u-a:op==SC_TOK_BANG?!a:a;
        }
        break;
    }
    case SC_EXPR_CAST:v.value=ex_cast(front_eval(r,e->cast.expr).value,e->ty->prim);break;
    case SC_EXPR_BOOL:v.value=e->bool_val;break;
    case SC_EXPR_CHAR:v.value=(uint32_t)e->char_val;break;
    case SC_EXPR_BINARY:{
        ScTokKind op=e->binary.op;
        const ScExpr *l=e->binary.lhs,*right=e->binary.rhs;
        if(op==SC_TOK_AMPAMP||op==SC_TOK_PIPEPIPE){
            uint32_t x=front_eval(r,l).value;
            front_test(r,l,x!=0);
            v.value=op==SC_TOK_AMPAMP?(x&&front_eval(r,right).value):(x||front_eval(r,right).value);
            break;
        }
        bool update=ex_compound(op)||op==SC_TOK_EQ;
        uint32_t a=0;
        if(!update)a=front_eval(r,l).value;
        FrontValue y=front_eval(r,right);
        FrontValue *cell=nullptr;
        if(update){
            REQUIRE(l->kind==SC_EXPR_IDENT);
            cell=&front_lookup(r,l->ident)->cell;
            if(op==SC_TOK_EQ){
                cell->value=ex_cast(y.value,l->ty->prim);
                front_event(r,(FrontEvent){.op=SC_MIR_WRITE_PLACE,.span=e->span,.dst=cell->key,.src=y.key});
                front_event(r,(FrontEvent){.op=SC_MIR_RESET_TAG,.span=e->span,.dst=cell->key});
                return (FrontValue){cell->value,y.key};
            }
            a=cell->value;
            front_event(r,(FrontEvent){.op=SC_MIR_READ_PLACE,.span=e->span,.src=cell->key});
        }
        bool shift=op==SC_TOK_LSHIFT||op==SC_TOK_RSHIFT||op==SC_TOK_LSHIFT_EQ||op==SC_TOK_RSHIFT_EQ;
        bool u=l->ty->prim==SC_PRIM_U32||(!shift&&right->ty->prim==SC_PRIM_U32);
        REQUIRE(ex_op(op,a,y.value,u,&v.value)==EX_OK);
        if(cell){
            cell->value=v.value=ex_cast(v.value,l->ty->prim);
            front_event(r,(FrontEvent){.op=SC_MIR_WRITE_PLACE,.span=e->span,.dst=cell->key});
        }
        break;
    }
    default:REQUIRE(false);
    }
    front_event(r,(FrontEvent){.op=SC_MIR_INIT,.span=e->span,.dst=e,.temporary=e});
    return v;
}
typedef enum { NEXT_STEP, LEAVE_LOOP, BACK_EDGE, RETURNED, JUMPING } FrontExit;
static void front_action(const ScExitPlan *p,size_t *at,ScExitKind kind,const ScStmt *stmt){
    REQUIRE(*at<p->count&&p->actions[*at].kind==kind&&p->actions[*at].stmt==stmt);
    ++*at;
}
static void front_arrive(FrontRun *r){
    REQUIRE(r->edge&&r->consumed==r->edge->exit.count);
    r->edge=nullptr;r->consumed=0;
}
static FrontExit front_stmt(FrontRun *r,const ScStmt *s) {
    REQUIRE(s&&++r->executions<=1048576);
    if(s->kind==SC_STMT_BREAK||s->kind==SC_STMT_CONTINUE||s->kind==SC_STMT_GOTO||s->kind==SC_STMT_RETURN){r->abrupt=s->span;r->edge=s;r->consumed=0;}
    if(!r->level)front_stmt_hits[s->kind]++;
    switch(s->kind){
    case SC_STMT_BLOCK:{
        size_t base=r->depth,n=0;
        size_t capacity=0;
        const ScStmt **pending=nullptr;
        FrontExit exit=NEXT_STEP;
        for(size_t pc=0;pc<s->block.count && exit==NEXT_STEP;){
            size_t i=pc++;
            const ScStmt *item=s->block.stmts[i];
            if(item->kind==SC_STMT_DEFER){
                if(!r->level)front_stmt_hits[item->kind]++;
                if(n==capacity)pending=ex_grow(pending,&capacity,sizeof *pending);
                pending[n++]=item->defer_s.body;
            }else exit=front_stmt(r,item);
            if(exit==JUMPING){
                for(size_t k=0;k<s->block.count;k++){
                    const ScStmt *label=s->block.stmts[k];
                    if(label->kind!=SC_STMT_LABEL||label->label_s.label!=r->jump)continue;
                    /* This sublanguage admits only jumps preserving the binding prefix. */
                    for(size_t j=k<i?k:i;j<(k<i?i:k);j++)
                        REQUIRE(s->block.stmts[j]->kind!=SC_STMT_VAR&&s->block.stmts[j]->kind!=SC_STMT_DEFER);
                    front_arrive(r);
                    pc=k;exit=NEXT_STEP;r->jump=SC_SYM_NONE;break;
                }
            }
        }
        size_t local=0;
        while(n){
            if(exit==NEXT_STEP)front_action(&s->exit,&local,SC_EXIT_DEFER,pending[n-1]);
            else front_action(&r->edge->exit,&r->consumed,SC_EXIT_DEFER,pending[n-1]);
            r->deferred++;
            REQUIRE(front_stmt(r,pending[--n])==NEXT_STEP);
        }
        if(exit==NEXT_STEP)REQUIRE(local==s->exit.count);
        free(pending);
        r->depth=base;
        return exit;
    }
    case SC_STMT_VAR:{
        FrontValue x=front_eval(r,s->var.init);
        REQUIRE(ex_scalar(s->var.resolved_type));
        front_push(r,s->var.name,s,ex_cast(x.value,s->var.resolved_type->prim));
        front_event(r,(FrontEvent){.op=SC_MIR_INIT,.span=s->span,.src=x.key,.dst=s});
        break;
    }
    case SC_STMT_EXPR:(void)front_eval(r,s->expr.expr);break;
    case SC_STMT_IF:{
        uint32_t b=front_eval(r,s->if_s.cond).value;
        front_test(r,s->if_s.cond,b);
        const ScStmt *arm=b?s->if_s.then_br:s->if_s.else_br;
        return arm?front_stmt(r,arm):NEXT_STEP;
    }
    case SC_STMT_BREAK:return LEAVE_LOOP;
    case SC_STMT_CONTINUE:return BACK_EDGE;
    case SC_STMT_WHILE:
    case SC_STMT_DO_WHILE:
    case SC_STMT_FOR:{
        bool counted=s->kind==SC_STMT_FOR;
        size_t base=r->depth;
        const ScExpr *cond=counted?s->for_s.cond:s->while_s.cond;
        if(counted&&s->for_s.init)REQUIRE(front_stmt(r,s->for_s.init)==NEXT_STEP);
        bool first=s->kind==SC_STMT_DO_WHILE;
        FrontExit x=NEXT_STEP;
        for(;;){
            if(!first&&cond){
                uint32_t b=front_eval(r,cond).value;
                front_test(r,cond,b);
                if(!b)break;
            }
            first=false;
            r->iterations++;
            x=front_stmt(r,counted?s->for_s.body:s->while_s.body);
            if(x==LEAVE_LOOP){front_arrive(r);x=NEXT_STEP;break;}
            if(x!=NEXT_STEP&&x!=BACK_EDGE)break;
            if(x==BACK_EDGE)front_arrive(r);
            x=NEXT_STEP;
            if(counted&&s->for_s.step)(void)front_eval(r,s->for_s.step);
        }
        r->depth=base;
        return x;
    }
    case SC_STMT_SWITCH:{
        uint32_t selector=front_eval(r,s->switch_s.cond).value;
        size_t n=s->switch_s.case_count,choice=n,base=r->depth;
        r->switches++;
        for(size_t k=0;k<n;k++){
            const ScSwitchCase *c=s->switch_s.cases+k;
            if(c->is_default){choice=k;continue;}
            REQUIRE(c->label&&c->label->kind==SC_EXPR_INT&&c->label->int_lit.val<=INT32_MAX);
            bool selected=selector==c->label->int_lit.val;
            front_event(r,(FrontEvent){.span=c->span,.branch=true,.taken=selected});
            if(selected){choice=k;break;}
        }
        FrontExit x=NEXT_STEP;
        for(size_t k=choice;k<n&&x==NEXT_STEP;k++){
            const ScSwitchCase *c=s->switch_s.cases+k;
            for(size_t j=0;j<c->stmt_count&&x==NEXT_STEP;j++)x=front_stmt(r,c->stmts[j]);
            if(x==NEXT_STEP&&k+1<n){
                REQUIRE(c->fallthrough||!c->stmt_count);
                r->falls++;
            }
        }
        r->depth=base;
        if(x==LEAVE_LOOP)front_arrive(r);
        return x==LEAVE_LOOP?NEXT_STEP:x;
    }
    case SC_STMT_LABEL:return front_stmt(r,s->label_s.stmt);
    case SC_STMT_GOTO:r->jump=s->goto_s.label;r->jumps++;return JUMPING;
    case SC_STMT_STATIC_ASSERT:break;
    case SC_STMT_ARENA:{
        const ScStmt *outer=r->arena;
        r->arena=s;
        front_event(r,(FrontEvent){.op=SC_MIR_ARENA_ENTER,.span=s->span,.region=s});
        FrontExit x=front_stmt(r,s->arena_s.body);
        if(x!=NEXT_STEP)front_action(&r->edge->exit,&r->consumed,SC_EXIT_ARENA,s);
        front_event(r,(FrontEvent){.op=SC_MIR_ARENA_EXIT,.span=x==NEXT_STEP?s->span:r->abrupt,.region=s});
        r->arena=outer;
        return x;
    }
    case SC_STMT_ARENA_RESET:
    case SC_STMT_ARENA_FREE:
        REQUIRE(r->arena&&s->arena_op.name==r->arena->arena_s.name);
        front_event(r,(FrontEvent){.op=s->kind==SC_STMT_ARENA_FREE?SC_MIR_ARENA_FREE:SC_MIR_ARENA_RESET,
                                   .span=s->span,.region=r->arena});
        break;
    case SC_STMT_RETURN:{
        if(!s->ret.expr)return RETURNED;
        FrontValue x=front_eval(r,s->ret.expr);
        front_event(r,(FrontEvent){.op=SC_MIR_RETURN_VAL,.span=s->span,.src=x.key});
        r->result=x.value;
        return RETURNED;
    }
    default:REQUIRE(false);
    }
    return NEXT_STEP;
}


/* Check each listed incoming edge against the origin, then compare the
 * cardinalities. Strict ordering rules out duplicates in any one list. */
static bool front_cfg(const ScMirFunc *f) {
    if(!f->block_count||!f->blocks)return false;
    uint64_t in=0,out=0;
    for(unsigned i=0;i<f->block_count;i++){
        const ScMirBlock *b=f->blocks+i;
        ScMirTerm t=b->term;
        if(b->id!=i||t.kind>SC_TERM_RETURN||b->pred_count>b->pred_cap||
           (b->pred_count&&!b->preds)||b->stmt_count>b->stmt_cap||(b->stmt_count&&!b->stmts))return false;
        if(t.kind==SC_TERM_GOTO||t.kind==SC_TERM_BRANCH){
            if(t.target>=f->block_count)return false;
            out++;
            if(t.kind==SC_TERM_BRANCH){
                if(t.false_target>=f->block_count)return false;
                out+=t.target!=t.false_target;
            }
        }
        for(size_t j=0;j<b->pred_count;j++){
            uint32_t p=b->preds[j];
            if(p>=f->block_count||(j&&b->preds[j-1]>=p))return false;
            ScMirTerm u=f->blocks[p].term;
            if(!((u.kind==SC_TERM_GOTO&&u.target==i)||
               (u.kind==SC_TERM_BRANCH&&(u.target==i||u.false_target==i))))return false;
            in++;
        }
    }
    return in==out;
}
static bool front_place(const ScMirFunc *f,const void **names,ScMirPlace p,const void *key,const ScExpr *definition) {
    if(!key)return p.local==SC_LOCAL_NONE;
    if(p.local>=f->local_count||p.field_depth||p.has_deref||p.has_index||p.ref_path||p.overlap_at)return false;
    const ScMirLocal *l=&f->locals[p.local];
    if(l->id!=p.local)return false;
    if(!l->is_temp)return !definition&&l->decl==key;
    if(definition){
        if(definition!=key)return false;
        const ScExpr *e=definition;
        if(l->span.offset!=e->span.offset || l->span.len!=e->span.len)return false;
        if(!names[p.local])names[p.local]=key;
    }
    return names[p.local]==key;
}
static bool front_path(const ScMirFunc *f,const FrontRun *r,FILE *out,const void **keys,size_t *instance){
    size_t serial=0;
    size_t i=0;
    unsigned block=0;
    for(size_t steps=0;steps<=(r->count+1)*f->block_count;steps++){
        const ScMirBlock *b=&f->blocks[block];
        for(size_t j=0;j<b->stmt_count;j++){
            if(i==r->count)return false;
            const FrontEvent *e=&r->trace[i++];
            const ScMirStmt *s=&b->stmts[j];
            if(e->region&&s->arena_region!=e->region)return false;
            if(e->branch||e->op!=s->kind||e->span.offset!=s->span.offset||
               e->span.file_id!=s->span.file_id||e->span.len!=s->span.len)return false;
            if((e->src||s->kind==SC_MIR_INIT||s->kind==SC_MIR_WRITE_PLACE)&&
               !front_place(f,keys,s->src,e->src,nullptr))return false;
            if(e->dst&&!front_place(f,keys,s->dst,e->dst,e->temporary))return false;
            if(e->source_instance&&(s->src.local>=f->local_count||instance[s->src.local]!=e->source_instance))return false;
            if(s->kind==SC_MIR_INIT&&s->dst.local<f->local_count&&!f->locals[s->dst.local].is_temp)
                instance[s->dst.local]=++serial;
            if(e->dest_instance&&(s->dst.local>=f->local_count||instance[s->dst.local]!=e->dest_instance))return false;
            if(e->op==SC_MIR_CALL){
                if(s->callee_name!=e->callee||s->call_arg_count!=2||!s->call_args||!s->ref_args)return false;
                for(unsigned k=0;k<2;k++)
                    if(s->call_args[k]!=s->ref_args[k]||
                       !front_place(f,keys,(ScMirPlace){.local=s->call_args[k]},e->arg[k],nullptr))return false;
            }
            if(out)front_mir_hits[s->kind]++;
            if(out)fprintf(out,"event %u %zu %u %u %u %u\n",block,j,(unsigned)e->op,e->span.offset,s->src.local,s->dst.local);
        }
        ScMirTerm t=b->term;
        if(out)front_term_hits[t.kind]++;
        if(out)fprintf(out,"edge %u %u %u %u\n",block,(unsigned)t.kind,t.target,t.false_target);
        if(t.kind==SC_TERM_RETURN)return i==r->count;
        if(t.kind==SC_TERM_GOTO)block=t.target;
        else if(t.kind==SC_TERM_BRANCH){
            if(i==r->count||!r->trace[i].branch||r->trace[i].span.offset!=t.span.offset)return false;
            block=r->trace[i++].taken?t.target:t.false_target;
        }else return false;
    }
    return false;
}
static bool front_match(const ScMirFunc *f,const FrontRun *r,FILE *out){
    if(!front_cfg(f)||f->local_count>1048576)return false;
    const void **keys=calloc(f->local_count?f->local_count:1,sizeof *keys);
    REQUIRE(keys);
    size_t *instance=calloc(f->local_count?f->local_count:1,sizeof *instance);
    REQUIRE(instance);
    bool ok=front_path(f,r,out,keys,instance);
    free(instance);
    free(keys);
    return ok;
}
static void front_release(FrontRun *r){
    free(r->env);
    free(r->trace);
}
static const ScDecl *ex_resolve(const ScFrontend *fe,ScSymId name){
    const ScDecl *body=nullptr;
    for(size_t i=0;i<fe->tu.decl_count;i++){
        const ScDecl *d=fe->tu.decls[i];
        if(d->kind==SC_DECL_FUNC&&d->name==name&&d->func.body){
            if(body)return nullptr;
            body=d;
        }
    }
    return body;
}
static unsigned ex_calls,ex_steps;
static uint32_t front_invoke(FrontRun *caller,const ScExpr *e,uint32_t a,uint32_t b){
    const ScFrontend *fe=caller->fe;
    const ScDecl *d=ex_resolve(fe,e->call.callee->ident);
    REQUIRE(d&&d->func.param_count==2&&caller->level<64&&ex_scalar(d->func.resolved_ret_type));
    FrontRun frame={.fe=fe,.level=caller->level+1,.audit=caller->audit};
    for(unsigned i=0;i<2;i++){
        const ScParam *p=d->func.params+i;
        REQUIRE(ex_scalar(p->resolved_type));
        front_push(&frame,p->name,p,ex_cast(i?b:a,p->resolved_type->prim));
        front_event(&frame,(FrontEvent){.op=SC_MIR_INIT,.span=p->span,.dst=p});
    }
    REQUIRE(front_stmt(&frame,d->func.body)==RETURNED);
    const ScMirFunc *f=nullptr;
    for(size_t i=0;i<fe->mir.func_count;i++)
        if(fe->mir.funcs[i].name==d->name)f=fe->mir.funcs+i;
    if(frame.audit){
        fprintf(frame.audit,"activation %u %u %u %u %u\n",++ex_calls,frame.level,d->span.offset,a,b);
        ex_steps+=frame.count;
    }
    REQUIRE(f&&front_match(f,&frame,frame.audit));
    uint32_t result=ex_cast(frame.result,d->func.resolved_ret_type->prim);
    front_release(&frame);
    return result;
}
static void front_open(ScFrontend *fe,const ScFrontendSource *input,ScTargetInfo *target) {
    sc_frontend_init(fe,&(ScFrontendOptions){.sources=input,.source_count=1,.target=target,.diagnostics=stderr});
    REQUIRE(sc_frontend_run(fe,SC_STAGE_CHECKED)==SC_STAGE_CHECKED);
    for(size_t i=0;i<fe->mir.func_count;i++)REQUIRE(front_cfg(&fe->mir.funcs[i]));
}
/* The fixture has two interleaved defer and owned registrations. Derive
 * their order from syntax independently of the attached exit plan. */
static bool front_cleanup(const ScDecl *d,const ScMirFunc *f) {
    const ScStmt *root=d->func.body;
    if(root->kind!=SC_STMT_BLOCK||root->block.count!=1||f->block_count!=1)return false;
    const ScStmt *arena=root->block.stmts[0];
    if(arena->kind!=SC_STMT_ARENA)return false;
    const ScStmt *body=arena->arena_s.body;
    if(body->kind!=SC_STMT_BLOCK||body->block.count!=5)return false;
    ScStmt **items=body->block.stmts;
    const ScStmt *ret=items[4];
    if(ret->kind!=SC_STMT_RETURN||ret->exit.count!=5)return false;
    const ScMirBlock *b=f->blocks;
    const ScMirStmt *v=b->stmts;
    if(b->stmt_count!=17||b->term.kind!=SC_TERM_RETURN||v[0].kind!=SC_MIR_INIT||
       v[1].kind!=SC_MIR_ARENA_ENTER||v[1].arena_region!=arena)return false;
    if(v[8].kind!=SC_MIR_READ_PLACE||v[8].src.local!=0||
       v[9].kind!=SC_MIR_RETURN_VAL||v[9].src.local!=0)return false;
    for(unsigned k=0;k<2;k++){
        unsigned j=1-k;
        const ScStmt *var=items[2*j],*defer=items[2*j+1];
        if(var->kind!=SC_STMT_VAR||defer->kind!=SC_STMT_DEFER)return false;
        const ScMirStmt *init=v+2+3*j,*move=init+2,*call=v+11+2*k,*drop=v+14+k;
        if(init->kind!=SC_MIR_INIT||init[1].kind!=SC_MIR_INIT||move->kind!=SC_MIR_MOVE||
           move->src.local!=init->dst.local||move->src.local>=f->local_count||
           !f->locals[move->src.local].is_temp||move->dst.local>=f->local_count||
           f->locals[move->dst.local].decl!=var)return false;
        const ScStmt *deferred=defer->defer_s.body;
        if(deferred->kind!=SC_STMT_BLOCK||deferred->block.count!=1||
           deferred->block.stmts[0]->kind!=SC_STMT_EXPR)return false;
        const ScExpr *e=deferred->block.stmts[0]->expr.expr;
        if(e->kind!=SC_EXPR_CALL||e->call.callee->kind!=SC_EXPR_IDENT||
           call->kind!=SC_MIR_CALL||call->span.offset!=e->span.offset||
           call->callee_name!=e->call.callee->ident||call->call_arg_count!=1)return false;
        if(k?(call[-1].kind!=SC_MIR_READ_PLACE||call->call_args[0]!=0||call[-1].src.local!=0):
             (call[-1].kind!=SC_MIR_INIT||call->call_args[0]!=call[-1].dst.local))return false;
        ScExitAction *plan=ret->exit.actions;
        if(plan[k].kind!=SC_EXIT_DEFER||plan[k].stmt!=deferred||
           plan[k+2].kind!=SC_EXIT_DROP||plan[k+2].decl!=var||plan[k+2].returned||
           drop->kind!=SC_MIR_DROP||drop->dst.local!=move->dst.local||
           drop->exit_action!=plan+k+2)return false;
    }
    return ret->exit.actions[4].kind==SC_EXIT_ARENA&&ret->exit.actions[4].stmt==arena&&
           v[16].kind==SC_MIR_ARENA_EXIT&&v[16].arena_region==arena;
}
static void front_cleanup_test(ScFrontend *fe,FILE *out) {
    const ScDecl *d=nullptr;
    for(size_t i=0;i<fe->tu.decl_count;i++){
        const ScDecl *x=fe->tu.decls[i];
        if(x->kind==SC_DECL_FUNC&&x->func.body&&!strcmp(sc_intern_str(&fe->intern,x->name),"cleanup"))d=x;
    }
    REQUIRE(d);
    ScMirFunc *f=nullptr;
    for(size_t i=0;i<fe->mir.func_count;i++)if(fe->mir.funcs[i].name==d->name)f=fe->mir.funcs+i;
    REQUIRE(f&&front_cleanup(d,f));
    ScMirStmt *v=f->blocks[0].stmts;
    for(unsigned i=0;i<17;i++){
        fprintf(out,"cleanup %u %u %u\n",i,(unsigned)v[i].kind,v[i].span.offset);
        ScMirStmtKind old=v[i].kind;
        v[i].kind=SC_MIR_TAKE;
        REQUIRE(!front_cleanup(d,f));
        v[i].kind=old;
    }
    ScExitAction *saved=v[14].exit_action;
    v[14].exit_action=v[15].exit_action;
    REQUIRE(!front_cleanup(d,f));
    v[14].exit_action=saved;
    REQUIRE(front_cleanup(d,f));
}
static void front_routes(ScTargetInfo *target,FILE *out) {
    ScFrontend fe;
    front_open(&fe,&(ScFrontendSource){.path="verification/frontend.sc"},target);
    front_cleanup_test(&fe,out);
    puts("PASS frontend cleanup: 17 ordered statements, 18 rejected mutations");
    const ScDecl *d=nullptr;
    ScMirFunc *f=nullptr;
    for(size_t i=0;i<fe.tu.decl_count;i++){
        const ScDecl *x=fe.tu.decls[i];
        if(x->kind==SC_DECL_FUNC && x->func.body && !strcmp(sc_intern_str(&fe.intern,x->name),"route"))d=x;
    }
    REQUIRE(d&&d->func.param_count==1);
    for(size_t i=0;i<fe.mir.func_count;i++)if(fe.mir.funcs[i].name==d->name)f=&fe.mir.funcs[i];
    REQUIRE(f&&f->block_count>1);
    unsigned events=0,branches=0,clean=0;
    for(int n=0;n<32;n++){
        static FrontRun r;
        memset(&r,0,sizeof r);
        r.fe=&fe;
        const ScParam *p=d->func.params;
        front_push(&r,p->name,p,n);
        front_event(&r,(FrontEvent){.op=SC_MIR_INIT,.span=p->span,.dst=p});
        REQUIRE(front_stmt(&r,d->func.body)==RETURNED);
        fprintf(out,"route %d %u %zu\n",n,r.result,r.count);
        REQUIRE(front_match(f,&r,out));
        for(size_t j=0;j<r.count;j++){
            if(r.trace[j].branch)branches++;
            else events++;
        }
        clean+=r.deferred;
        if(n==3){
            ScMirBlock *b=f->blocks;
            REQUIRE(b->stmt_count>=4&&b->term.kind==SC_TERM_GOTO);
            ScMirStmt *s=b->stmts;
            unsigned to=b->term.target;
            b->term.target=f->block_count;
            REQUIRE(!front_match(f,&r,nullptr));
            b->term.target=to;
            ScMirBlock *succ=f->blocks+to;
            REQUIRE(succ->pred_count);
            succ->pred_count--;
            REQUIRE(!front_match(f,&r,nullptr));
            succ->pred_count++;
            ScMirStmt saved=s[1];
            s[1].dst=s[2].dst;
            REQUIRE(!front_match(f,&r,nullptr));
            s[1]=saved;
            s[1].dst.field_depth=1;
            REQUIRE(!front_match(f,&r,nullptr));
            s[1]=saved;
            s[1]=s[2];s[2]=saved;
            REQUIRE(!front_match(f,&r,nullptr));
            s[2]=s[1];s[1]=saved;
            const void *decl=f->locals[0].decl;
            f->locals[0].decl=nullptr;
            REQUIRE(!front_match(f,&r,nullptr));
            f->locals[0].decl=decl;
            b->stmt_count--;
            REQUIRE(!front_match(f,&r,nullptr));
            b->stmt_count++;
            REQUIRE(front_match(f,&r,nullptr));
        }
        front_release(&r);
    }
    printf("PASS frontend paths: 32 inputs, %u events, %u branches, %u deferred executions, %u blocks\n",
           events,branches,clean,f->block_count);
    sc_frontend_destroy(&fe);
}
static void front_depth(ScTargetInfo *target,FILE *out,unsigned n) {
    char path[96];
    snprintf(path,sizeof path,"build/tests/frontend-depth-%u.sc",n);
    FILE *file=fopen(path,"w");
    REQUIRE(file);
    fputs("typedef int D0;\n",file);
    for(unsigned d=1;d<=n;d++)
        fprintf(file,"typedef struct D%u { int pad; D%u inner; } D%u;\n",d,d-1,d);
    fprintf(file,"int inspect(D%u root) { const int *p=&root",n);
    for(unsigned d=0;d<n;d++)fputs(".inner",file);
    fputs("; return *p; }\nint main(void){return 0;}\n",file);
    REQUIRE(!fclose(file));
    ScFrontend fe;
    front_open(&fe,&(ScFrontendSource){.path=path},target);
    const ScMirFunc *fn=nullptr;
    for(size_t k=0;k<fe.mir.func_count;k++)
        if(!strcmp(sc_intern_str(&fe.intern,fe.mir.funcs[k].name),"inspect"))fn=&fe.mir.funcs[k];
    REQUIRE(fn&&fn->block_count==1&&fn->local_count&&fn->locals[0].is_param);
    const ScMirBlock *b=fn->blocks;
    unsigned seen=0;
    for(size_t i=0;i<b->stmt_count;i++){
        const ScMirStmt *s=&b->stmts[i];
        if(s->kind!=SC_MIR_BORROW)continue;
        REQUIRE(i&&i+1<b->stmt_count&&!s->is_mut&&!s->is_two_phase);
        const ScMirStmt *read=s-1,*addr=s+1;
        REQUIRE(read->kind==SC_MIR_READ_PLACE&&addr->kind==SC_MIR_REF&&addr->ref_kind==SC_REF_ADDRESS);
        REQUIRE(s->dst.local==addr->dst.local && s->dst.local<fn->local_count && fn->locals[s->dst.local].is_temp);
        REQUIRE(s->src.local==0&&read->src.local==0&&addr->src.local==0);
        REQUIRE(s->src.field_depth==(n>8?8:n)&&read->src.field_depth==s->src.field_depth);
        for(unsigned j=0;j<s->src.field_depth;j++)REQUIRE(s->src.fields[j]==1&&read->src.fields[j]==1);
        const ScMirFieldPath *p=addr->src.ref_path;
        for(unsigned j=0;j<n;j++){REQUIRE(p&&p->field==1);p=p->parent;}
        REQUIRE(!p);
        fprintf(out,"projection %u %u %u\n",n,s->src.field_depth,s->dst.local);
        seen++;
    }
    REQUIRE(seen==1);
    sc_frontend_destroy(&fe);
}
static void front_updates(void) {
    for(unsigned i=0;i<8;i++){
        char path[96];
        snprintf(path,sizeof path,"build/tests/frontend-index-%u.sc",i);
        FILE *f=fopen(path,"w");
        REQUIRE(f);
        fprintf(f,"int main(void){ int a[3]={1,2,3}; unsigned x=1; const unsigned *p=&x; %s a[x%s]%s; return %s; }\n",
                i&1?"":"int y=*p;",i&2?"++":"--",i&4?"++":"--",i&1?"*p":"y");
        REQUIRE(!fclose(f));
        Result t=run_command((const char *[]){"build/safec23","check",path,nullptr});
        if(i&1)REQUIRE(t.status==1&&strstr(t.err.data,"SC0401"));
        else REQUIRE(!t.status);
        free_result(t);
    }
    const char *ops[]={"+=","-=","*=","/=","%=","&=","|=","^=","<<=",">>="};
    for(unsigned op=0;op<10;op++)for(unsigned mode=0;mode<6;mode++){
        char path[96];
        snprintf(path,sizeof path,"build/tests/frontend-update-%u-%u.sc",op,mode);
        FILE *f=fopen(path,"w");
        REQUIRE(f);
        if(mode>=4){
            fprintf(f,"int main(void){ int x=7; int *p=&x; const int *c=&*p; %s *p %s 1; return %s; }\n",
                mode==4?"int y=*c;":"",ops[op],mode==4?"y":"*c");
        }else{
        fprintf(f,"struct Pair { int x; int y; };\nint main(void){ struct Pair s={7,3}; const int *p=&s.x; ");
        if(mode==0)fputs("int z=*p; ",f);
        if(mode==3)fputs("if (0) ",f);
        fprintf(f,"s.%s %s 1; return %s; }\n",mode==1?"y":"x",ops[op],mode==0?"z":"*p");
        }
        REQUIRE(!fclose(f));
        Result t=run_command((const char *[]){"build/safec23","check",path,nullptr});
        if(mode==2||mode==5)REQUIRE(t.status==1&&strstr(t.err.data,"SC0401"));
        else REQUIRE(t.status==0);
        free_result(t);
    }
}
static void frontend_preservation(void) {
    ScTargetInfo target;
    REQUIRE(sc_target_parse("x86_64-linux-gnu",&target));
    FILE *out=fopen("build/tests/frontend.trace","w");
    REQUIRE(out);
    front_routes(&target,out);
    for(unsigned i=0;i<256;i++){
        if(front_expr_hits[i])fprintf(out,"hits ScExprKind %u %u\n",i,front_expr_hits[i]);
        if(front_stmt_hits[i])fprintf(out,"hits ScStmtKind %u %u\n",i,front_stmt_hits[i]);
        if(front_mir_hits[i])fprintf(out,"hits ScMirStmtKind %u %u\n",i,front_mir_hits[i]);
        if(front_term_hits[i])fprintf(out,"hits ScMirTermKind %u %u\n",i,front_term_hits[i]);
    }
    unsigned depths[]={0,1,2,4,7,8,9,10,16,32,64};
    for(unsigned i=0;i<sizeof depths/sizeof *depths;i++)front_depth(&target,out,depths[i]);
    REQUIRE(!fclose(out));
    front_updates();
    puts("PASS frontend projections: 11 depths, 44 accepted and 24 SC0401 decisions");
}
