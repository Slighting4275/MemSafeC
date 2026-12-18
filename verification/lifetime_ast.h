#ifndef MSC_LIFETIME_AST_H
#define MSC_LIFETIME_AST_H

/* Executable semantics for the admitted checked AST of lifetime_control.sc.
 * Bindings are unique within this fixture. No shadowing, general pointers,
 * opaque calls, owning temporaries or integer overflow are admitted here. */
typedef struct AstState {
    struct { ScSymId name; uint64_t value; bool live; } slots[16];
    unsigned slot_count;
    ScSymId parameter, member;
    bool destructor;
    uint64_t object, result;
    unsigned object_writes, cleanup_count, cleanups[16], fuel;
    const ScStmt *defer_bodies[2];
    ScSymId label;
} AstState;
typedef enum AstExit { AstNormal, AstBreak, AstContinue, AstReturn, AstGoto } AstExit;

static uint64_t *ast_binding(AstState *s,ScSymId name) {
    for (unsigned i=s->slot_count;i--;) if (s->slots[i].name==name) {
        REQUIRE(s->slots[i].live);
        return &s->slots[i].value;
    }
    REQUIRE(false);
}

static uint64_t *ast_place(AstState *s,const ScExpr *e) {
    if (e->kind==SC_EXPR_IDENT) { REQUIRE(e->ident!=s->parameter); return ast_binding(s,e->ident); }
    REQUIRE(s->destructor && e->kind==SC_EXPR_MEMBER && e->member.is_arrow &&
            e->member.field==s->member && e->member.base->kind==SC_EXPR_IDENT &&
            e->member.base->ident==s->parameter);
    return &s->object;
}

static uint64_t ast_expr(AstState *s,const ScExpr *e) {
    REQUIRE(e && e->ty && s->fuel && !e->temporary_drops && !e->capture_temporary);
    --s->fuel;
    switch (e->kind) {
        case SC_EXPR_INT: return e->int_lit.val;
        case SC_EXPR_BOOL: return e->bool_val;
        case SC_EXPR_IDENT: case SC_EXPR_MEMBER: return *ast_place(s,e);
        case SC_EXPR_UNARY: {
            uint64_t *p=ast_place(s,e->unary.operand);
            uint64_t before=*p;
            REQUIRE(e->unary.op==SC_TOK_PLUSPLUS||e->unary.op==SC_TOK_MINUSMINUS);
            if (e->unary.op==SC_TOK_PLUSPLUS) ++*p; else --*p;
            return e->unary.is_postfix?before:*p;
        }
        case SC_EXPR_BINARY: {
            ScTokKind op=e->binary.op;
            if (!s->destructor && op==SC_TOK_AMP && e->binary.lhs->kind==SC_EXPR_IDENT &&
                e->binary.lhs->ident==s->parameter) {
                REQUIRE(!e->binary.overwrite && e->binary.rhs->kind==SC_EXPR_INT && e->binary.rhs->int_lit.val<32);
                return *ast_binding(s,s->parameter) & e->binary.rhs->int_lit.val;
            }
            REQUIRE(!e->binary.overwrite);
            if (op==SC_TOK_EQ) {
                uint64_t *p=ast_place(s,e->binary.lhs);
                uint64_t value=ast_expr(s,e->binary.rhs);
                *p=value;
                s->object_writes+=p==&s->object;
                return value;
            }
            uint64_t left=ast_expr(s,e->binary.lhs);
            if (op==SC_TOK_AMPAMP&&!left) return 0;
            if (op==SC_TOK_PIPEPIPE&&left) return 1;
            uint64_t right=ast_expr(s,e->binary.rhs);
            switch (op) {
                case SC_TOK_PLUS: return left+right;
                case SC_TOK_MINUS: return left-right;
                case SC_TOK_STAR: return left*right;
                case SC_TOK_AMP: return left&right;
                case SC_TOK_LT: return left<right;
                case SC_TOK_GT: return left>right;
                case SC_TOK_EQEQ: return left==right;
                case SC_TOK_AMPAMP: return right!=0;
                case SC_TOK_PIPEPIPE: return right!=0;
                default: REQUIRE(false);
            }
        }
        case SC_EXPR_TERNARY:
            return ast_expr(s,ast_expr(s,e->ternary.cond)?e->ternary.then_expr:e->ternary.else_expr);
        default: REQUIRE(false);
    }
}
static AstExit ast_statement(AstState *s,const ScStmt *stmt);

static void ast_cleanup(AstState *s,const ScExitPlan *plan) {
    for (unsigned i=0;i<plan->count;++i) {
        const ScExitAction *action=&plan->actions[i];
        REQUIRE(action->kind==SC_EXIT_DEFER && s->cleanup_count<16);
        unsigned which=action->stmt==s->defer_bodies[0]?0:1;
        REQUIRE(action->stmt==s->defer_bodies[which]);
        s->cleanups[s->cleanup_count++]=which;
        REQUIRE(ast_statement(s,action->stmt)==AstNormal);
    }
}

static void ast_declare(AstState *s,ScSymId name,uint64_t value) {
    REQUIRE(name!=SC_SYM_NONE && s->slot_count<16);
    for (unsigned i=0;i<s->slot_count;++i) REQUIRE(s->slots[i].name!=name);
    s->slots[s->slot_count].name=name;
    s->slots[s->slot_count].value=value;
    s->slots[s->slot_count++].live=true;
}

static AstExit ast_statement(AstState *s,const ScStmt *stmt) {
    REQUIRE(stmt && s->fuel);
    --s->fuel;
    AstExit result=AstNormal;
    switch (stmt->kind) {
        case SC_STMT_BLOCK: {
            unsigned entry=s->slot_count;
            for (size_t i=0;i<stmt->block.count;++i) {
                result=ast_statement(s,stmt->block.stmts[i]);
                if (result==AstGoto) {
                    size_t target=i+1;
                    while (target<stmt->block.count) {
                        const ScStmt *j=stmt->block.stmts[target];
                        if (j->kind==SC_STMT_LABEL&&j->label_s.label==s->label) break;
                        ++target;
                    }
                    if (target<stmt->block.count) { i=target-1; result=AstNormal; continue; }
                }
                if (result!=AstNormal) break;
            }
            if (result==AstNormal) ast_cleanup(s,&stmt->exit);
            s->slot_count=entry;
            return result;
        }
        case SC_STMT_VAR:
            REQUIRE(stmt->var.init && stmt->var.resolved_type && !stmt->var.drop_flag);
            ast_declare(s,stmt->var.name,ast_expr(s,stmt->var.init)); break;
        case SC_STMT_EXPR: (void)ast_expr(s,stmt->expr.expr); break;
        case SC_STMT_IF:
            if (ast_expr(s,stmt->if_s.cond)) return ast_statement(s,stmt->if_s.then_br);
            return stmt->if_s.else_br?ast_statement(s,stmt->if_s.else_br):AstNormal;
        case SC_STMT_WHILE: case SC_STMT_DO_WHILE: {
            bool first=stmt->kind==SC_STMT_DO_WHILE;
            while (first||ast_expr(s,stmt->while_s.cond)) {
                first=false;
                result=ast_statement(s,stmt->while_s.body);
                if (result==AstBreak) return AstNormal;
                if (result!=AstNormal&&result!=AstContinue) return result;
            }
            break;
        }
        case SC_STMT_FOR: {
            unsigned entry=s->slot_count;
            REQUIRE(ast_statement(s,stmt->for_s.init)==AstNormal);
            while (ast_expr(s,stmt->for_s.cond)) {
                result=ast_statement(s,stmt->for_s.body);
                if (result==AstBreak) break;
                if (result!=AstNormal&&result!=AstContinue) { s->slot_count=entry; return result; }
                (void)ast_expr(s,stmt->for_s.step);
            }
            ast_cleanup(s,&stmt->exit);
            s->slot_count=entry;
            return AstNormal;
        }
        case SC_STMT_SWITCH: {
            uint64_t key=ast_expr(s,stmt->switch_s.cond);
            size_t selected=stmt->switch_s.case_count, fallback=selected;
            for (size_t i=0;i<stmt->switch_s.case_count;++i) {
                const ScSwitchCase *c=&stmt->switch_s.cases[i];
                if (c->is_default) fallback=i;
                else if (c->valid_value&&(uint64_t)c->value==key) selected=i;
            }
            if (selected==stmt->switch_s.case_count) selected=fallback;
            for (size_t i=selected;i<stmt->switch_s.case_count;++i) {
                const ScSwitchCase *c=&stmt->switch_s.cases[i];
                for (size_t j=0;j<c->stmt_count;++j) {
                    result=ast_statement(s,c->stmts[j]);
                    if (result==AstBreak) return AstNormal;
                    if (result!=AstNormal) return result;
                }
                REQUIRE(c->fallthrough||i+1==stmt->switch_s.case_count);
            }
            break;
        }
        case SC_STMT_RETURN:
            s->result=stmt->ret.expr?ast_expr(s,stmt->ret.expr):0;
            ast_cleanup(s,&stmt->exit); return AstReturn;
        case SC_STMT_BREAK: ast_cleanup(s,&stmt->exit); return AstBreak;
        case SC_STMT_CONTINUE: ast_cleanup(s,&stmt->exit); return AstContinue;
        case SC_STMT_GOTO:
            s->label=stmt->goto_s.label; ast_cleanup(s,&stmt->exit); return AstGoto;
        case SC_STMT_LABEL: return ast_statement(s,stmt->label_s.stmt);
        case SC_STMT_DEFER: break;
        default: REQUIRE(false);
    }
    REQUIRE(stmt->exit.count==0);
    return AstNormal;
}

/* Coefficient of q in the selected destructor expression. The ordinary
 * evaluator supplies its constant term. Only multiplication by a literal
 * and addition over unsigned long long are admitted. */
static uint64_t ast_slope(AstState *s,const ScExpr *e) {
    REQUIRE(e && e->ty && !e->temporary_drops && !e->capture_temporary);
    if (e->kind==SC_EXPR_INT) return 0;
    REQUIRE(e->ty->kind==SC_TY_PRIM && e->ty->prim==SC_PRIM_ULLONG);
    if (e->kind==SC_EXPR_MEMBER) {
        REQUIRE(ast_place(s,e)==&s->object);
        return 32;
    }
    REQUIRE(e->kind==SC_EXPR_BINARY && !e->binary.overwrite);
    uint64_t x=ast_slope(s,e->binary.lhs);
    if (e->binary.op==SC_TOK_PLUS) return x+ast_slope(s,e->binary.rhs);
    REQUIRE(e->binary.op==SC_TOK_STAR && e->binary.rhs->kind==SC_EXPR_INT);
    return x*e->binary.rhs->int_lit.val;
}

static void ast_effect_partition(AstState *s,const ScStmt *body) {
    REQUIRE(body->kind==SC_STMT_BLOCK && body->block.count==1 && !body->exit.count);
    const ScStmt *test=body->block.stmts[0];
    REQUIRE(test->kind==SC_STMT_IF);
    const ScExpr *guard=test->if_s.cond;
    REQUIRE(guard->kind==SC_EXPR_BINARY && guard->binary.op==SC_TOK_AMP &&
            ast_slope(s,guard->binary.lhs)==32 && guard->binary.lhs->kind==SC_EXPR_MEMBER &&
            guard->binary.rhs->kind==SC_EXPR_INT && guard->binary.rhs->int_lit.val==1);
    bool odd=s->object&1;
    const ScStmt *branch=odd?test->if_s.then_br:test->if_s.else_br;
    REQUIRE(branch && branch->kind==SC_STMT_EXPR);
    const ScExpr *write=branch->expr.expr;
    REQUIRE(write->kind==SC_EXPR_BINARY && write->binary.op==SC_TOK_EQ &&
            ast_place(s,write->binary.lhs)==&s->object &&
            ast_slope(s,write->binary.rhs)==(odd?96u:32u));
}
#endif
