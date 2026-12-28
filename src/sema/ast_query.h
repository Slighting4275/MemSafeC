#ifndef SC_SEMA_AST_QUERY_H
#define SC_SEMA_AST_QUERY_H

/*
 * Facts about the syntax tree that several passes need and must agree on.
 * They read a tree the type checker has finished: a name's type says what it
 * stands for.
 */

#include "front/ast.h"
#include "sema/builtins.h"

/*
 * The function a call names, or SC_SYM_NONE if it goes through a pointer. A
 * name alone does not make a call direct: a global can hold a function pointer
 * too.
 */
ScSymId sc_call_target(const ScExpr *call);

/* The built-in a call names, or SC_BI_NONE. A program's own function of the
 * same name is not the built-in. */
ScBuiltinId sc_call_builtin(const ScExpr *call);

/*
 * What an expression evaluates to compute its own value: operand i of
 * sc_operand_count(e), in source order. One can be nullptr. The operand of
 * `sizeof` is not among them, because it is never evaluated.
 */
size_t sc_operand_count(const ScExpr *e);
ScExpr *sc_operand(const ScExpr *e, size_t i);

/*
 * The expressions and statements directly in a statement, in source order, but
 * with the condition of a do-while before its body:
 *
 *     ScStmtParts parts = { .stmt = s };
 *     for (ScStmtPart part; sc_next_part(&parts, &part);) ...
 *
 * One member of a part is set, or none where the program left it out, as in
 * `for (;;)`. Not a part: a constant that is no longer evaluated (a case
 * label, a static_assert), and code the compiler adds, which sc_overwrite_body
 * and the exit plans hold.
 */
typedef struct ScStmtPart {
    const ScExpr *expr;
    const ScStmt *stmt;
} ScStmtPart;

typedef struct ScStmtParts {
    const ScStmt *stmt;
    size_t next, next_case;
} ScStmtParts;

bool sc_next_part(ScStmtParts *parts, ScStmtPart *part);

#endif /* SC_SEMA_AST_QUERY_H */
