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

#endif /* SC_SEMA_AST_QUERY_H */
