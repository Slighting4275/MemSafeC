/* Instance-specific correspondence for the sealed, loop-free client.
 * MIR is a safety projection. Its branches consume abstract decisions,
 * including a second short-circuit join when the first operand is true. */
typedef struct ClientCursor {
    const ScMirFunc *fn;
    unsigned block, at, fuel, mask, comparison, outcome;
    const ScStmt *active;
} ClientCursor;

static const ScMirBlock *client_block(const ClientCursor *c) {
    REQUIRE(c->block<c->fn->block_count);
    return &c->fn->blocks[c->block];
}

static const ScMirStmt *next_event(ClientCursor *c) {
    for (;;) {
        const ScMirBlock *b=client_block(c);
        while (c->at<b->stmt_count) {
            const ScMirStmt *s=&b->stmts[c->at++];
            if (s->arena_region) return s;
            REQUIRE(s->kind!=SC_MIR_DROP && s->kind!=SC_MIR_CALL &&
                    s->kind!=SC_MIR_BORROW && s->kind!=SC_MIR_ARENA_ENTER &&
                    s->kind!=SC_MIR_ARENA_FREE && s->kind!=SC_MIR_ARENA_RESET &&
                    s->kind!=SC_MIR_ARENA_EXIT);
        }
        if (b->term.kind!=SC_TERM_GOTO) return nullptr;
        REQUIRE(c->fuel);
        --c->fuel;
        c->block=b->term.target;
        c->at=0;
    }
}

static void client_event(ClientCursor *c,ScMirStmtKind kind,ScSpan span) {
    const ScMirStmt *s=next_event(c);
    REQUIRE(s && s->kind==kind && s->arena_region==c->active && c->active &&
            s->span.file_id==span.file_id && s->span.offset==span.offset);
    if (kind==SC_MIR_BORROW)
        REQUIRE(s->is_mut && s->dst.local<c->fn->local_count && c->fn->locals[s->dst.local].is_temp);
}

static void choose_edge(ClientCursor *c,const ScExpr *e,bool taken) {
    REQUIRE(!next_event(c));
    const ScMirTerm *t=&client_block(c)->term;
    REQUIRE(t->kind==SC_TERM_BRANCH && t->span.offset==e->span.offset && c->fuel);
    --c->fuel;
    c->block=taken?t->target:t->false_target;
    c->at=0;
}

static bool client_condition(ClientCursor *c,const ScExpr *e,bool evaluate) {
    static const uint64_t constants[]={3,7,11,0,0,13};
    REQUIRE(e && e->ty && e->kind==SC_EXPR_BINARY);
    if (e->binary.op==SC_TOK_PIPEPIPE) {
        bool left=client_condition(c,e->binary.lhs,evaluate);
        if (evaluate) choose_edge(c,e,left);
        bool right=client_condition(c,e->binary.rhs,evaluate && !left);
        return left || right;
    }
    REQUIRE(c->comparison<6 && e->binary.op==SC_TOK_BANG_EQ &&
            e->binary.rhs->kind==SC_EXPR_INT && e->binary.rhs->int_lit.val==constants[c->comparison]);
    unsigned k=c->comparison++;
    return evaluate && ((c->mask>>k)&1u);
}

static bool client_stmt(ClientCursor *c,const ScStmt *s) {
    REQUIRE(s && (s->kind==SC_STMT_RETURN || !s->exit.count));
    switch (s->kind) {
        case SC_STMT_BLOCK:
            for (size_t i=0;i<s->block.count;i++)
                if (client_stmt(c,s->block.stmts[i])) return true;
            break;
        case SC_STMT_ARENA:
            REQUIRE(s->arena_s.parent_arena==c->active);
            c->active=s;
            client_event(c,SC_MIR_ARENA_ENTER,s->span);
            if (client_stmt(c,s->arena_s.body)) return true;
            client_event(c,SC_MIR_ARENA_EXIT,s->span);
            c->active=s->arena_s.parent_arena;
            break;
        case SC_STMT_ARENA_FREE: case SC_STMT_ARENA_RESET:
            REQUIRE(s->arena_op.region==c->active);
            client_event(c,s->kind==SC_STMT_ARENA_FREE?SC_MIR_ARENA_FREE:SC_MIR_ARENA_RESET,s->span);
            break;
        case SC_STMT_VAR: {
            const ScExpr *e=s->var.init;
            REQUIRE(e && e->ty && e->kind==SC_EXPR_ARENA_ALLOC && e->arena_alloc.region==c->active);
            client_event(c,SC_MIR_BORROW,e->span);
            unsigned matches=0;
            for (unsigned i=0;i<c->fn->local_count;i++) {
                const ScMirLocal *l=&c->fn->locals[i];
                if (l->decl!=s) continue;
                REQUIRE(l->id==i && l->name==s->var.name && l->type==s->var.resolved_type &&
                        l->arena_region==c->active);
                ++matches;
            }
            REQUIRE(matches==1);
            break;
        }
        case SC_STMT_EXPR:
            REQUIRE(s->expr.expr->kind==SC_EXPR_BINARY && s->expr.expr->binary.op==SC_TOK_EQ);
            break;
        case SC_STMT_IF: {
            REQUIRE(!s->if_s.else_br && s->if_s.then_br->kind==SC_STMT_RETURN);
            bool taken=client_condition(c,s->if_s.cond,true);
            choose_edge(c,s->if_s.cond,taken);
            if (taken) return client_stmt(c,s->if_s.then_br);
            break;
        }
        case SC_STMT_RETURN:
            REQUIRE(s->ret.expr && s->ret.expr->kind==SC_EXPR_INT && s->ret.expr->int_lit.val<=3);
            c->outcome=(unsigned)s->ret.expr->int_lit.val;
            for (unsigned k=0;k<s->exit.count;k++) {
                const ScExitAction *a=&s->exit.actions[k];
                REQUIRE(a->kind==SC_EXIT_ARENA && a->stmt==c->active);
                client_event(c,SC_MIR_ARENA_EXIT,s->span);
                c->active=c->active->arena_s.parent_arena;
            }
            REQUIRE(!c->active && !next_event(c) && client_block(c)->term.kind==SC_TERM_RETURN &&
                    client_block(c)->term.span.offset==s->span.offset);
            return true;
        default: REQUIRE(false);
    }
    return false;
}

static void check_client_frontend(const ScFrontend *fe) {
    REQUIRE(fe->mir.func_count==1);
    const ScMirFunc *fn=fe->mir.funcs;
    const ScStmt *body=nullptr;
    for (size_t i=0;i<fe->tu.decl_count;i++) {
        const ScDecl *d=fe->tu.decls[i];
        if (d->kind==SC_DECL_FUNC && d->name==fn->name && d->func.body) {
            REQUIRE(!body);
            body=d->func.body;
        }
    }
    REQUIRE(body && !strcmp(sc_intern_str(&fe->intern,fn->name),"main"));
    for (unsigned mask=0;mask<64;mask++) {
        ClientCursor c={.fn=fn,.mask=mask,.fuel=fn->block_count};
        REQUIRE(client_stmt(&c,body));
        REQUIRE(c.outcome==((mask&7)?1u:(mask&24)?2u:mask?3u:0u));
    }
    puts("PASS arena frontend paths: 64 typed AST, exit-plan and MIR observations");
}
