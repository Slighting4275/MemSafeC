#include "front/parse.h"

#include <stdckdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct ScLocalTag {
    ScSymId name;
    ScDecl *decl;
    const struct ScLocalTag *in_scope;
    const struct ScLocalTag *all;
} ScLocalTag;

typedef struct ScParser {
    ScArena *arena;
    ScInterner *intern;
    ScDiagEngine *diag;
    const ScToken *toks;
    size_t len;
    size_t pos;

    /* Simple typedef name registry so parser can distinguish Type *x from a * b */
    ScSymId *typedefs;
    size_t typedef_count;
    size_t typedef_cap;
    const ScLocalTag *local_tags;
    const ScLocalTag *block_tags;
    const ScLocalTag *all_local_tags;
    size_t local_tag_count;
    size_t half_closed; /* 1 + the position of a `]]` whose first `]` is already used, or 0. */
} ScParser;

static const ScLocalTag *sc_find_local_tag(const ScParser *p, ScSymId name, const ScLocalTag *stop) {
    for (const ScLocalTag *tag = p->local_tags; tag != stop; tag = tag->in_scope) {
        if (tag->name == name) return tag;
    }
    return nullptr;
}

/* Overflow-checked dynamic array growth for parser-local scratch buffers. */
static void sc_parser_grow(void **buf, size_t *cap, size_t elem_size, size_t init_cap) {
    size_t new_cap = 0;
    if (*cap == 0) {
        new_cap = init_cap;
    } else if (ckd_mul(&new_cap, *cap, (size_t)2)) {
        abort();
    }
    size_t bytes = 0;
    if (ckd_mul(&bytes, new_cap, elem_size)) {
        abort();
    }
    void *grown = realloc(*buf, bytes);
    if (grown == nullptr) {
        abort();
    }
    *buf = grown;
    *cap = new_cap;
}

static ScToken sc_peek(const ScParser *p) {
    if (p->len == 0 || p->toks == nullptr) {
        return (ScToken){ .kind = SC_TOK_EOF };
    }
    if (p->pos >= p->len) {
        return p->toks[p->len - 1];
    }
    return p->toks[p->pos];
}

static ScToken sc_peek_at(const ScParser *p, size_t offset) {
    if (p->len == 0 || p->toks == nullptr) {
        return (ScToken){ .kind = SC_TOK_EOF };
    }
    if (offset >= p->len || p->pos >= p->len - offset) {
        return p->toks[p->len - 1];
    }
    return p->toks[p->pos + offset];
}

static ScToken sc_advance(ScParser *p) {
    ScToken t = sc_peek(p);
    if (p->len > 0 && p->pos + 1 < p->len) {
        p->pos++;
    }
    return t;
}

static bool sc_match(ScParser *p, ScTokKind kind) {
    if (sc_peek(p).kind == kind) {
        sc_advance(p);
        return true;
    }
    return false;
}

static bool sc_expect(ScParser *p, ScTokKind kind, const char *msg) {
    if (p->diag->recursion_limit_exceeded) return false;
    if (sc_peek(p).kind == kind) {
        sc_advance(p);
        return true;
    }
    sc_diag_error(p->diag, "SC0110", sc_peek(p).span, msg);
    return false;
}

/* The `]` that closes a subscript or an array or slice declarator. The lexer
 * joins two adjacent brackets into the `]]` that ends an attribute list, but in
 * a[b[0]] they close two subscripts. Each call takes one half; the token is
 * consumed with its second half. */
static bool sc_expect_rbracket(ScParser *p, ScSpan *span, const char *msg) {
    ScToken t = sc_peek(p);
    *span = t.span;
    if (t.kind != SC_TOK_RBRACKET2 || p->diag->recursion_limit_exceeded) {
        return sc_expect(p, SC_TOK_RBRACKET, msg);
    }
    /* A token of a macro has the span of the call, which may be too short to have a second half. */
    const bool halves = t.int_val < t.span.len;
    const uint32_t first = halves ? (uint32_t)t.int_val : 0;
    const bool second = p->half_closed == p->pos + 1;
    if (second) {
        span->offset += first;
        span->len -= first;
        p->half_closed = 0;
        sc_advance(p);
    } else {
        if (halves) span->len = first;
        p->half_closed = p->pos + 1;
    }
    return true;
}

/* After a comma in a list that cannot end in one. Returns false after an error. */
static bool sc_refuse_trailing_comma(ScParser *p, const char *code, const char *message) {
    if (sc_peek(p).kind != SC_TOK_RPAREN) return true;
    sc_diag_error(p->diag, code, sc_peek(p).span, message);
    return false;
}

/* Whether the next token is a string, or one of the encoding prefixes right before a string. */
static bool sc_starts_string(const ScParser *p) {
    if (sc_peek(p).kind == SC_TOK_STR_LIT) return true;
    if (sc_peek(p).kind != SC_TOK_IDENT || sc_peek_at(p, 1).kind != SC_TOK_STR_LIT || sc_peek_at(p, 1).has_leading_space) return false;
    const char *prefix = sc_intern_str(p->intern, sc_peek(p).sym);
    return strcmp(prefix, "u8") == 0 || strcmp(prefix, "u") == 0 || strcmp(prefix, "U") == 0 || strcmp(prefix, "L") == 0;
}

/* The message of a static_assert or an attribute: strings, which C joins. An encoding prefix changes
 * nothing, because no program can read the message. */
static bool sc_parse_message(ScParser *p, ScSymId *out, const char *expected) {
    char *text = nullptr;
    size_t len = 0, cap = 0;
    do {
        if (sc_starts_string(p)) (void)sc_match(p, SC_TOK_IDENT);
        const ScSymId part = sc_peek(p).sym;
        if (!sc_expect(p, SC_TOK_STR_LIT, expected)) {
            free(text);
            return false;
        }
        const size_t part_len = sc_intern_len(p->intern, part);
        while (cap - len <= part_len) {
            void *grown = text;
            sc_parser_grow(&grown, &cap, sizeof *text, 128);
            text = grown;
        }
        memcpy(text + len, sc_intern_str(p->intern, part), part_len);
        len += part_len;
    } while (sc_starts_string(p));
    *out = sc_intern_n(p->intern, text, len);
    free(text);
    return true;
}

static void sc_register_typedef(ScParser *p, ScSymId name) {
    for (size_t i = 0; i < p->typedef_count; ++i) {
        if (p->typedefs[i] == name) {
            return;
        }
    }
    if (p->typedef_count >= p->typedef_cap) {
        void *buf = p->typedefs;
        sc_parser_grow(&buf, &p->typedef_cap, sizeof(ScSymId), 32);
        p->typedefs = buf;
    }
    p->typedefs[p->typedef_count++] = name;
}

static bool sc_is_typedef_name(const ScParser *p, ScSymId name) {
    for (size_t i = 0; i < p->typedef_count; ++i) {
        if (p->typedefs[i] == name) {
            return true;
        }
    }
    const char *s = sc_intern_str(p->intern, name);
    return strcmp(s, "ScMutex") == 0 || strcmp(s, "ScLockGuard") == 0 ||
           strcmp(s, "ScJoinHandle") == 0 || strcmp(s, "ScThreadScope") == 0;
}

static bool sc_is_builtin_type_name(const ScParser *p, ScSymId sym, ScPrimKind *out_prim) {
    const char *s = sc_intern_str(p->intern, sym);
    if (strcmp(s, "int8_t") == 0)    { *out_prim = SC_PRIM_I8;    return true; }
    if (strcmp(s, "uint8_t") == 0)   { *out_prim = SC_PRIM_U8;    return true; }
    if (strcmp(s, "int16_t") == 0)   { *out_prim = SC_PRIM_I16;   return true; }
    if (strcmp(s, "uint16_t") == 0)  { *out_prim = SC_PRIM_U16;   return true; }
    if (strcmp(s, "int32_t") == 0)   { *out_prim = SC_PRIM_I32;   return true; }
    if (strcmp(s, "uint32_t") == 0)  { *out_prim = SC_PRIM_U32;   return true; }
    if (strcmp(s, "int64_t") == 0)   { *out_prim = SC_PRIM_I64;   return true; }
    if (strcmp(s, "uint64_t") == 0)  { *out_prim = SC_PRIM_U64;   return true; }
    if (strcmp(s, "size_t") == 0)    { *out_prim = SC_PRIM_USIZE; return true; }
    if (strcmp(s, "ssize_t") == 0)   { *out_prim = SC_PRIM_ISIZE; return true; }
    if (strcmp(s, "ptrdiff_t") == 0) { *out_prim = SC_PRIM_ISIZE; return true; }
    if (strcmp(s, "uintptr_t") == 0) { *out_prim = SC_PRIM_USIZE; return true; }
    if (strcmp(s, "intptr_t") == 0)  { *out_prim = SC_PRIM_ISIZE; return true; }
    return false;
}

static bool sc_starts_type(const ScParser *p) {
    ScToken t = sc_peek(p);
    switch (t.kind) {
        case SC_TOK_KW_AUTO:
        case SC_TOK_KW_TYPEOF:
        case SC_TOK_KW_TYPEOF_UNQUAL:
        case SC_TOK_KW_BITINT:
        case SC_TOK_KW_ALIGNAS:
        case SC_TOK_KW_CONST:
        case SC_TOK_KW_CONSTEXPR:
        case SC_TOK_KW_VOLATILE:
        case SC_TOK_KW_RESTRICT:
        case SC_TOK_KW_VOID:
        case SC_TOK_KW_BOOL:
        case SC_TOK_KW_CHAR:
        case SC_TOK_KW_SHORT:
        case SC_TOK_KW_INT:
        case SC_TOK_KW_LONG:
        case SC_TOK_KW_SIGNED:
        case SC_TOK_KW_UNSIGNED:
        case SC_TOK_KW_FLOAT:
        case SC_TOK_KW_DOUBLE:
        case SC_TOK_KW_STRUCT:
        case SC_TOK_KW_UNION:
        case SC_TOK_KW_ENUM:
        case SC_TOK_KW_ATOMIC:
            return true;
        case SC_TOK_IDENT: {
            ScPrimKind prim = SC_PRIM_VOID;
            return sc_is_builtin_type_name(p, t.sym, &prim) || sc_is_typedef_name(p, t.sym);
        }
        default:
            return false;
    }
}

/* Forward declarations */
static ScExpr *sc_parse_expr(ScParser *p);
static ScExpr *sc_parse_assign(ScParser *p);
static ScStmt *sc_parse_stmt(ScParser *p);
static ScStmt *sc_parse_block(ScParser *p);
static ScAstType *sc_parse_type_with_declarator(ScParser *p, ScSymId *out_name);

typedef struct ScAttrInfo {
    ScSymId drop_fn;
    ScSymId drop_ptr_fn;
    ScSymId tagged_by;
    ScSymId when_variant;
    ScSymId counted_by;
    ScSymId sized_by;
    ScSymId guarded_by;
    ScSymId requires_locks[SC_MAX_FUNC_LOCKS];
    uint8_t requires_lock_count;
    bool is_cell;
    bool is_packed;
    bool is_filc_extern;
    ScSpan cell_span;
    ScSpan guarded_by_span;
    ScSpan requires_lock_span;
    ScSpan filc_extern_span;
} ScAttrInfo;

[[nodiscard]] static bool sc_reject_misplaced_attrs(ScParser *p, const ScAttrInfo *attrs,
                                                    bool allow_cell, bool allow_guarded_by,
                                                    bool allow_requires_lock, bool allow_filc_extern) {
    if (!allow_cell && attrs->is_cell) {
        sc_diag_error(p->diag, "SC0110", attrs->cell_span,
                      "[[sc::cell]] is only valid on a struct or union definition");
        return false;
    }
    if (!allow_guarded_by && attrs->guarded_by != SC_SYM_NONE) {
        sc_diag_error(p->diag, "SC0110", attrs->guarded_by_span,
                      "[[sc::guarded_by]] is only valid on a global variable declaration");
        return false;
    }
    if (!allow_requires_lock && attrs->requires_lock_count > 0) {
        sc_diag_error(p->diag, "SC0110", attrs->requires_lock_span,
                      "[[sc::requires_lock]] is only valid on a function declaration");
        return false;
    }
    if (!allow_filc_extern && attrs->is_filc_extern) {
        sc_diag_error(p->diag, "SC0110", attrs->filc_extern_span,
                      "[[sc::filc_extern]] is only valid on a bodyless function declaration");
        return false;
    }
    return true;
}

/* What the parentheses after the name of an attribute may have in them. */
typedef enum ScAttrArguments : uint8_t { SC_ATTR_ANYTHING, SC_ATTR_MESSAGE, SC_ATTR_NOTHING } ScAttrArguments;

/* This knows the attributes of C, whose name may also be spelled with two underscores on each side. */
static ScAttrArguments sc_attr_arguments(const char *name) {
    static const struct { const char *name; ScAttrArguments arguments; } STANDARD[] = {
        { "deprecated", SC_ATTR_MESSAGE }, { "nodiscard", SC_ATTR_MESSAGE }, { "maybe_unused", SC_ATTR_NOTHING },
        { "noreturn", SC_ATTR_NOTHING }, { "_Noreturn", SC_ATTR_NOTHING }, { "fallthrough", SC_ATTR_NOTHING },
        { "unsequenced", SC_ATTR_NOTHING }, { "reproducible", SC_ATTR_NOTHING },
    };
    size_t len = strlen(name);
    if (len > 4 && strncmp(name, "__", 2) == 0 && strcmp(name + len - 2, "__") == 0) {
        name += 2;
        len -= 4;
    }
    for (size_t i = 0; i < sizeof STANDARD / sizeof *STANDARD; ++i) {
        if (strlen(STANDARD[i].name) == len && memcmp(name, STANDARD[i].name, len) == 0) return STANDARD[i].arguments;
    }
    return SC_ATTR_ANYTHING;
}

/* Parse [[ ... ]] attributes; extract sc::* safety attributes.
 * Returns false and emits SC0110 if an attribute list or argument is malformed,
 * duplicated, or hits EOF. */
[[nodiscard]] static bool sc_parse_attributes(ScParser *p, ScAttrInfo *out) {
    while (sc_match(p, SC_TOK_LBRACKET2)) {
        bool closed = false;
        bool starts = true; /* The next token begins an attribute, and is not in the arguments of one. */
        size_t depth = 0;
        while (sc_peek(p).kind != SC_TOK_EOF) {
            if (sc_match(p, SC_TOK_RBRACKET2)) {
                closed = true;
                break;
            }
            if (sc_peek(p).kind == SC_TOK_IDENT &&
                strcmp(sc_intern_str(p->intern, sc_peek(p).sym), "sc") == 0 &&
                sc_peek_at(p, 1).kind == SC_TOK_COLON2 &&
                sc_peek_at(p, 2).kind == SC_TOK_IDENT) {
                sc_advance(p); /* sc */
                sc_advance(p); /* :: */
                ScToken attr = sc_advance(p);
                const char *aname = sc_intern_str(p->intern, attr.sym);
                bool is_cell = strcmp(aname, "cell") == 0;
                bool is_packed = strcmp(aname, "packed") == 0;
                bool is_filc_extern = strcmp(aname, "filc_extern") == 0;
                bool is_guarded_by = strcmp(aname, "guarded_by") == 0;
                bool is_requires_lock = strcmp(aname, "requires_lock") == 0;

                if (is_cell || is_packed || is_filc_extern) {
                    if (sc_peek(p).kind == SC_TOK_LPAREN) {
                        sc_diag_error(p->diag, "SC0110", sc_peek(p).span,
                                      is_cell ? "[[sc::cell]] takes no arguments"
                                              : is_packed ? "[[sc::packed]] takes no arguments"
                                                          : "[[sc::filc_extern]] takes no arguments");
                        return false;
                    }
                    if (out != nullptr) {
                        if (is_cell) {
                            if (out->is_cell) {
                                sc_diag_error(p->diag, "SC0110", attr.span, "duplicate [[sc::cell]] attribute");
                                return false;
                            }
                            out->is_cell = true;
                            out->cell_span = attr.span;
                        } else if (is_filc_extern) {
                            if (out->is_filc_extern) {
                                sc_diag_error(p->diag, "SC0110", attr.span, "duplicate [[sc::filc_extern]] attribute");
                                return false;
                            }
                            out->is_filc_extern = true;
                            out->filc_extern_span = attr.span;
                        } else {
                            out->is_packed = true;
                        }
                    }
                    continue;
                }

                if (is_guarded_by || is_requires_lock) {
                    if (!sc_expect(p, SC_TOK_LPAREN, "expected '(' with mutex identifier in lock attribute")) {
                        return false;
                    }
                    if (sc_peek(p).kind != SC_TOK_IDENT) {
                        sc_diag_error(p->diag, "SC0110", sc_peek(p).span,
                                      "expected mutex identifier in lock attribute");
                        return false;
                    }
                    ScSymId arg = sc_advance(p).sym;
                    if (sc_peek(p).kind != SC_TOK_RPAREN) {
                        sc_diag_error(p->diag, "SC0110", sc_peek(p).span,
                                      "expected ')' after single mutex identifier in lock attribute");
                        return false;
                    }
                    sc_advance(p); /* ) */
                    if (out != nullptr) {
                        if (is_guarded_by) {
                            if (out->guarded_by != SC_SYM_NONE) {
                                sc_diag_error(p->diag, "SC0110", attr.span,
                                              "duplicate [[sc::guarded_by]] attribute on declaration");
                                return false;
                            }
                            out->guarded_by = arg;
                            out->guarded_by_span = attr.span;
                        } else {
                            for (uint8_t k = 0; k < out->requires_lock_count; ++k) {
                                if (out->requires_locks[k] == arg) {
                                    sc_diag_error(p->diag, "SC0110", attr.span,
                                                  "duplicate [[sc::requires_lock]] attribute for the same mutex");
                                    return false;
                                }
                            }
                            if (out->requires_lock_count >= SC_MAX_FUNC_LOCKS) {
                                sc_diag_error(p->diag, "SC0110", attr.span,
                                              "too many [[sc::requires_lock]] attributes on function (limit 8)");
                                return false;
                            }
                            if (out->requires_lock_count == 0) out->requires_lock_span = attr.span;
                            out->requires_locks[out->requires_lock_count++] = arg;
                        }
                    }
                    continue;
                }

                if (sc_match(p, SC_TOK_LPAREN)) {
                    if (sc_peek(p).kind == SC_TOK_IDENT) {
                        ScSymId arg = sc_advance(p).sym;
                        if (out != nullptr) {
                            if (strcmp(aname, "drop") == 0)            out->drop_fn = arg;
                            else if (strcmp(aname, "drop_ptr") == 0)   out->drop_ptr_fn = arg;
                            else if (strcmp(aname, "tagged_by") == 0)  out->tagged_by = arg;
                            else if (strcmp(aname, "when") == 0)       out->when_variant = arg;
                            else if (strcmp(aname, "counted_by") == 0)    out->counted_by = arg;
                            else if (strcmp(aname, "sized_by") == 0)      out->sized_by = arg;
                        }
                    }
                    while (sc_peek(p).kind != SC_TOK_EOF && sc_peek(p).kind != SC_TOK_RPAREN) {
                        sc_advance(p);
                    }
                    if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' in attribute argument")) {
                        return false;
                    }
                }
                continue;
            }
            if (starts && sc_peek(p).kind == SC_TOK_IDENT && sc_peek_at(p, 1).kind == SC_TOK_LPAREN) {
                const ScAttrArguments arguments = sc_attr_arguments(sc_intern_str(p->intern, sc_peek(p).sym));
                if (arguments == SC_ATTR_NOTHING) {
                    sc_diag_error(p->diag, "SC0110", sc_peek_at(p, 1).span, "this attribute takes no arguments");
                    return false;
                }
                if (arguments == SC_ATTR_MESSAGE) {
                    sc_advance(p);
                    sc_advance(p); /* ( */
                    ScSymId message;
                    if (!sc_parse_message(p, &message, "expected a string as the message of the attribute")) return false;
                    if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' after the message of the attribute")) return false;
                    continue;
                }
            }
            const ScTokKind kind = sc_advance(p).kind;
            if (kind == SC_TOK_LPAREN) ++depth;
            if (kind == SC_TOK_RPAREN && depth != 0) --depth;
            starts = kind == SC_TOK_COMMA && depth == 0;
        }
        if (!closed) {
            return sc_expect(p, SC_TOK_RBRACKET2, "expected ']]' to close attribute");
        }
    }
    return true;
}

/* Parse optional <'a, 'b> strictly in type/declaration positions (Q2).
 * Rejects >16 lifetimes or malformed lists cleanly without silent truncation. */
[[nodiscard]] static bool sc_parse_lifetime_params(ScParser *p, ScSymId **out_list, size_t *out_count) {
    if (sc_peek(p).kind != SC_TOK_LT || sc_peek_at(p, 1).kind != SC_TOK_LIFETIME) {
        return true;
    }
    sc_advance(p); /* < */
    ScSymId lts[16] = {};
    size_t count = 0;
    while (true) {
        if (sc_peek(p).kind != SC_TOK_LIFETIME) {
            sc_diag_error(p->diag, "SC0110", sc_peek(p).span, "expected lifetime parameter");
            return false;
        }
        if (count >= 16) {
            sc_diag_error(p->diag, "SC0110", sc_peek(p).span, "too many lifetime parameters (limit 16)");
            return false;
        }
        lts[count++] = sc_advance(p).sym;
        if (!sc_match(p, SC_TOK_COMMA)) break;
    }
    if (!sc_expect(p, SC_TOK_GT, "expected '>' after lifetime parameter list")) {
        return false;
    }
    if (out_list != nullptr && out_count != nullptr && count > 0) {
        *out_list = sc_arena_alloc_array(p->arena, ScSymId, count);
        memcpy(*out_list, lts, count * sizeof(ScSymId));
        *out_count = count;
    }
    return true;
}

/* Parse base type specifiers (const, unsigned, struct Foo, int32_t, etc.) */
static ScAstType *sc_parse_base_type(ScParser *p) {
    ScSpan start = sc_peek(p).span;
    bool is_const = false;
    bool is_constexpr = false;
    bool is_volatile = false;
    bool is_restrict = false;
    bool saw_unsigned = false;
    bool saw_signed = false;
    bool saw_short = false;
    size_t long_count = 0;
    bool saw_int = false;
    bool saw_char = false;
    bool saw_bool = false;
    bool saw_void = false;
    bool saw_float = false;
    bool saw_double = false;
    ScAstType *named = nullptr;

    while (true) {
        ScToken t = sc_peek(p);
        if (t.kind == SC_TOK_KW_AUTO) {
            sc_advance(p);
            ScAstType *at = sc_arena_alloc(p->arena, ScAstType);
            at->kind = SC_AST_TY_AUTO;
            at->span = t.span;
            at->is_const = is_const;
            at->is_volatile = is_volatile;
            at->is_restrict = is_restrict;
            at->is_constexpr = is_constexpr;
            return at;
        } else if (t.kind == SC_TOK_KW_TYPEOF || t.kind == SC_TOK_KW_TYPEOF_UNQUAL) {
            bool unqual = (t.kind == SC_TOK_KW_TYPEOF_UNQUAL);
            sc_advance(p);
            if (!sc_expect(p, SC_TOK_LPAREN, "expected '(' after typeof")) return nullptr;
            ScAstType *at = sc_arena_alloc(p->arena, ScAstType);
            at->kind = SC_AST_TY_TYPEOF;
            at->span = t.span;
            at->is_const = is_const && !unqual;
            at->is_volatile = is_volatile;
            at->is_restrict = is_restrict;
            at->typeof_t.unqual = unqual;
            if (sc_starts_type(p)) {
                at->typeof_t.type = sc_parse_type_with_declarator(p, nullptr);
                if (at->typeof_t.type == nullptr) return nullptr;
            } else {
                at->typeof_t.expr = sc_parse_expr(p);
                if (at->typeof_t.expr == nullptr) return nullptr;
            }
            if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' after typeof")) return nullptr;
            return at;
        } else if (t.kind == SC_TOK_KW_BITINT) {
            sc_advance(p);
            if (!sc_expect(p, SC_TOK_LPAREN, "expected '(' after _BitInt")) return nullptr;
            if (sc_peek(p).kind != SC_TOK_INT_LIT) {
                sc_diag_error(p->diag, "SC0129", sc_peek(p).span, "expected bit width in _BitInt(N)");
                return nullptr;
            }
            ScToken width = sc_advance(p);
            if (width.int_val < (saw_unsigned ? 1U : 2U) || width.int_val > UINT32_MAX) {
                sc_diag_error(p->diag, "SC0129", width.span, "invalid bit width in _BitInt(N)");
                return nullptr;
            }
            if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' after _BitInt(N)")) return nullptr;
            ScAstType *at = sc_arena_alloc(p->arena, ScAstType);
            at->kind = SC_AST_TY_BITINT;
            at->span = sc_span_merge(start, t.span);
            at->is_const = is_const;
            at->is_volatile = is_volatile;
            at->is_restrict = is_restrict;
            at->bitint.bits = (uint32_t)width.int_val;
            at->bitint.is_unsigned = saw_unsigned;
            return at;
        } else if (t.kind == SC_TOK_KW_ALIGNAS) {
            sc_diag_error(p->diag, "SC0112", t.span, "explicit object alignment is not supported in Safe C23");
            return nullptr;
        } else if (t.kind == SC_TOK_KW_CONST || t.kind == SC_TOK_KW_CONSTEXPR) {
            is_const = true;
            is_constexpr |= t.kind == SC_TOK_KW_CONSTEXPR;
            sc_advance(p);
        } else if (t.kind == SC_TOK_KW_VOLATILE) {
            is_volatile = true;
            sc_advance(p);
        } else if (t.kind == SC_TOK_KW_RESTRICT) {
            is_restrict = true;
            sc_advance(p);
        } else if (t.kind == SC_TOK_KW_UNSIGNED) {
            saw_unsigned = true;
            sc_advance(p);
        } else if (t.kind == SC_TOK_KW_SIGNED) {
            saw_signed = true;
            sc_advance(p);
        } else if (t.kind == SC_TOK_KW_SHORT) {
            saw_short = true;
            sc_advance(p);
        } else if (t.kind == SC_TOK_KW_LONG) {
            long_count++;
            sc_advance(p);
        } else if (t.kind == SC_TOK_KW_INT) {
            saw_int = true;
            sc_advance(p);
        } else if (t.kind == SC_TOK_KW_CHAR) {
            saw_char = true;
            sc_advance(p);
        } else if (t.kind == SC_TOK_KW_BOOL) {
            saw_bool = true;
            sc_advance(p);
        } else if (t.kind == SC_TOK_KW_VOID) {
            saw_void = true;
            sc_advance(p);
        } else if (t.kind == SC_TOK_KW_FLOAT) {
            saw_float = true;
            sc_advance(p);
        } else if (t.kind == SC_TOK_KW_DOUBLE) {
            saw_double = true;
            sc_advance(p);
        } else if (t.kind == SC_TOK_KW_STRUCT || t.kind == SC_TOK_KW_UNION || t.kind == SC_TOK_KW_ENUM) {
            sc_advance(p);
            if (sc_peek(p).kind != SC_TOK_IDENT) {
                sc_diag_error(p->diag, "SC0111", sc_peek(p).span, "expected tag name");
                return nullptr;
            }
            ScToken tag = sc_advance(p);
            named = sc_arena_alloc(p->arena, ScAstType);
            named->kind = SC_AST_TY_NAMED;
            named->span = sc_span_merge(start, tag.span);
            named->named.name = tag.sym;
            named->named.is_struct_tag = (t.kind == SC_TOK_KW_STRUCT);
            named->named.is_union_tag = (t.kind == SC_TOK_KW_UNION);
            named->named.is_enum_tag = (t.kind == SC_TOK_KW_ENUM);
            const ScLocalTag *local = sc_find_local_tag(p, tag.sym, nullptr);
            if (local != nullptr) {
                if (named->named.is_enum_tag || local->decl->record.is_union != named->named.is_union_tag) {
                    sc_diag_error(p->diag, "SC0227", tag.span, "record tag uses a different kind in this scope");
                    return nullptr;
                }
                named->named.name = local->decl->name;
            }
            if (t.kind == SC_TOK_KW_STRUCT) {
                if (!sc_parse_lifetime_params(p, nullptr, nullptr)) return nullptr;
            }
            break;
        } else if (t.kind == SC_TOK_IDENT && named == nullptr &&
                   !saw_int && !saw_char && !saw_bool && !saw_void &&
                   !saw_float && !saw_double && !saw_unsigned && !saw_signed &&
                   !saw_short && long_count == 0) {
            ScPrimKind prim = SC_PRIM_VOID;
            if (sc_is_builtin_type_name(p, t.sym, &prim)) {
                sc_advance(p);
                named = sc_arena_alloc(p->arena, ScAstType);
                named->kind = SC_AST_TY_PRIM;
                named->span = sc_span_merge(start, t.span);
                named->prim = prim;
                break;
            }
            if (sc_is_typedef_name(p, t.sym)) {
                sc_advance(p);
                named = sc_arena_alloc(p->arena, ScAstType);
                named->kind = SC_AST_TY_NAMED;
                named->span = sc_span_merge(start, t.span);
                named->named.name = t.sym;
                break;
            }
            break;
        } else {
            break;
        }
    }

    while (true) {
        if (sc_match(p, SC_TOK_KW_CONST)) is_const = true;
        else if (sc_match(p, SC_TOK_KW_VOLATILE)) is_volatile = true;
        else if (sc_match(p, SC_TOK_KW_RESTRICT)) is_restrict = true;
        else break;
    }

    if (named != nullptr) {
        named->is_const = is_const;
        named->is_constexpr = is_constexpr;
        named->is_volatile = is_volatile;
        named->is_restrict = is_restrict;
        return named;
    }

    ScAstType *ty = sc_arena_alloc(p->arena, ScAstType);
    ty->kind = SC_AST_TY_PRIM;
    ty->span = start;
    ty->is_const = is_const;
    ty->is_constexpr = is_constexpr;
    ty->is_volatile = is_volatile;
    ty->is_restrict = is_restrict;

    if (saw_void)        ty->prim = SC_PRIM_VOID;
    else if (saw_bool)   ty->prim = SC_PRIM_BOOL;
    else if (saw_float)  ty->prim = SC_PRIM_F32;
    else if (saw_double) ty->prim = SC_PRIM_F64;
    else if (saw_char)   ty->prim = saw_unsigned ? SC_PRIM_U8 : (saw_signed ? SC_PRIM_I8 : SC_PRIM_CHAR);
    else if (saw_short)  ty->prim = saw_unsigned ? SC_PRIM_U16 : SC_PRIM_I16;
    else if (long_count >= 2) ty->prim = saw_unsigned ? SC_PRIM_ULLONG : SC_PRIM_LLONG;
    else if (long_count == 1) ty->prim = saw_unsigned ? SC_PRIM_ULONG : SC_PRIM_LONG;
    else if (saw_unsigned)    ty->prim = SC_PRIM_U32;
    else if (saw_int || saw_signed) ty->prim = SC_PRIM_I32;
    else {
        sc_diag_error(p->diag, "SC0112", start, "expected type specifier");
        return nullptr;
    }
    return ty;
}

/* Parse pointer stars and slice/array suffixes around an optional declarator name */
static ScAstType *sc_parse_type_with_declarator_impl(ScParser *p, ScSymId *out_name);

static ScAstType *sc_parse_type_with_declarator(ScParser *p, ScSymId *out_name) {
    if (!sc_recursion_enter(p->diag, sc_peek(p).span)) return nullptr;
    ScAstType *result = sc_parse_type_with_declarator_impl(p, out_name);
    sc_recursion_leave(p->diag);
    return result;
}

static ScAstType *sc_parse_type_with_declarator_impl(ScParser *p, ScSymId *out_name) {
    ScAstType *ty = sc_parse_base_type(p);
    if (ty == nullptr) {
        return nullptr;
    }

    /* Prefix slice syntax: `const T[_Slice]` or `T[_Slice] _Owned` before name */
    if (sc_peek(p).kind == SC_TOK_LBRACKET && sc_peek_at(p, 1).kind == SC_TOK_KW_SLICE) {
        ScToken lb = sc_advance(p);
        sc_advance(p); /* _Slice */
        if (!sc_expect_rbracket(p, &(ScSpan){}, "expected ']' after _Slice")) {
            return nullptr;
        }
        ScAstType *sl = sc_arena_alloc(p->arena, ScAstType);
        sl->kind = SC_AST_TY_SLICE;
        sl->span = sc_span_merge(ty->span, lb.span);
        sl->is_const = ty->is_const;
        sl->is_volatile = ty->is_volatile;
        sl->slice.elem = ty;
        while (sc_peek(p).kind == SC_TOK_KW_OWNED || sc_peek(p).kind == SC_TOK_KW_CONST ||
               sc_peek(p).kind == SC_TOK_KW_VOLATILE) {
            if (sc_match(p, SC_TOK_KW_OWNED)) sl->is_owned = true;
            if (sc_match(p, SC_TOK_KW_CONST)) sl->is_const = true;
            if (sc_match(p, SC_TOK_KW_VOLATILE)) sl->is_volatile = true;
        }
        ty = sl;
    }

    /* Pointer chain with C qualifiers and MemSafeC ownership and lifetime qualifiers. */
    while (sc_match(p, SC_TOK_STAR)) {
        ScAstType *ptr = sc_arena_alloc(p->arena, ScAstType);
        ptr->kind = SC_AST_TY_PTR;
        ptr->span = ty->span;
        ptr->ptr.inner = ty;
        /* Pointee constness stays on inner; pointer-level qualifiers parsed here */
        while (true) {
            if (sc_match(p, SC_TOK_KW_CONST))          ptr->is_const = true;
            else if (sc_match(p, SC_TOK_KW_VOLATILE))  ptr->is_volatile = true;
            else if (sc_match(p, SC_TOK_KW_RESTRICT))  ptr->is_restrict = true;
            else if (sc_match(p, SC_TOK_KW_OWNED))     ptr->is_owned = true;
            else if (sc_match(p, SC_TOK_KW_NULLABLE))  ptr->is_nullable = true;
            else if (sc_match(p, SC_TOK_KW_NOESCAPE))  ptr->is_noescape = true;
            else if (sc_match(p, SC_TOK_KW_SC_STATIC)) ptr->is_static_lt = true;
            else if (sc_peek(p).kind == SC_TOK_LIFETIME) {
                ptr->lifetime = sc_advance(p).sym;
            } else {
                break;
            }
        }
        ty = ptr;
    }

    /* Function pointer declarator: `Ret (*[quals] [name])(ParamTypes...)` */
    if (sc_peek(p).kind == SC_TOK_LPAREN && sc_peek_at(p, 1).kind == SC_TOK_STAR) {
        sc_advance(p); /* ( */
        sc_advance(p); /* * */
        bool fp_const = false;
        bool fp_volatile = false;
        bool fp_nullable = false;
        bool fp_noescape = false;
        while (true) {
            if (sc_match(p, SC_TOK_KW_CONST))         fp_const = true;
            else if (sc_match(p, SC_TOK_KW_VOLATILE)) fp_volatile = true;
            else if (sc_match(p, SC_TOK_KW_NULLABLE)) fp_nullable = true;
            else if (sc_match(p, SC_TOK_KW_NOESCAPE)) fp_noescape = true;
            else break;
        }
        if (out_name != nullptr) {
            *out_name = SC_SYM_NONE;
            if (sc_peek(p).kind == SC_TOK_IDENT) {
                *out_name = sc_advance(p).sym;
            }
        }
        if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' in function pointer declarator")) {
            return nullptr;
        }
        if (!sc_expect(p, SC_TOK_LPAREN, "expected '(' for function pointer parameters")) {
            return nullptr;
        }
        ScAstType **params = nullptr;
        size_t pcount = 0;
        size_t pcap = 0;
        if (sc_peek(p).kind == SC_TOK_KW_VOID && sc_peek_at(p, 1).kind == SC_TOK_RPAREN) {
            sc_advance(p);
        } else if (sc_peek(p).kind != SC_TOK_RPAREN) {
            while (sc_peek(p).kind != SC_TOK_RPAREN && sc_peek(p).kind != SC_TOK_EOF) {
                ScSymId dummy_name = SC_SYM_NONE;
                ScAstType *pt = sc_parse_type_with_declarator(p, &dummy_name);
                if (pt == nullptr) { free(params); return nullptr; }
                if (pcount >= pcap) {
                    void *buf = params;
                    sc_parser_grow(&buf, &pcap, sizeof(ScAstType *), 4);
                    params = buf;
                }
                params[pcount++] = pt;
                if (!sc_match(p, SC_TOK_COMMA)) break;
                if (!sc_refuse_trailing_comma(p, "SC0112", "expected a parameter after ','")) { free(params); return nullptr; }
            }
        }
        ScToken rp = sc_peek(p);
        if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' after function pointer parameters")) {
            free(params);
            return nullptr;
        }
        ScAstType *fp = sc_arena_alloc(p->arena, ScAstType);
        fp->kind = SC_AST_TY_FUNC_PTR;
        fp->span = sc_span_merge(ty->span, rp.span);
        fp->is_const = fp_const;
        fp->is_volatile = fp_volatile;
        fp->is_nullable = fp_nullable;
        fp->is_noescape = fp_noescape;
        fp->func_ptr.ret = ty;
        fp->func_ptr.param_count = pcount;
        if (pcount > 0) {
            fp->func_ptr.params = sc_arena_alloc_array(p->arena, ScAstType *, pcount);
            memcpy(fp->func_ptr.params, params, pcount * sizeof(ScAstType *));
        }
        free(params);
        return fp;
    }

    if (out_name != nullptr) {
        *out_name = SC_SYM_NONE;
        if (sc_peek(p).kind == SC_TOK_IDENT) {
            *out_name = sc_advance(p).sym;
        }
    }

    /* Trailing array or slice brackets: `int a[10]` or `int s[_Slice]` */
    ScAstType **suffix = &ty;
    while (sc_match(p, SC_TOK_LBRACKET)) {
        if (sc_match(p, SC_TOK_KW_SLICE)) {
            if (!sc_expect_rbracket(p, &(ScSpan){}, "expected ']' after _Slice")) {
                return nullptr;
            }
            ScAstType *sl = sc_arena_alloc(p->arena, ScAstType);
            sl->kind = SC_AST_TY_SLICE;
            sl->span = (*suffix)->span;
            sl->is_const = (*suffix)->is_const;
            sl->is_volatile = (*suffix)->is_volatile;
            sl->slice.elem = *suffix;
            if (sc_match(p, SC_TOK_KW_OWNED)) {
                sl->is_owned = true;
            }
            *suffix = sl;
            suffix = &sl->slice.elem;
        } else {
            ScAstType *arr = sc_arena_alloc(p->arena, ScAstType);
            arr->kind = SC_AST_TY_ARRAY;
            arr->span = (*suffix)->span;
            arr->is_const = (*suffix)->is_const;
            arr->array.elem = *suffix;
            if (sc_peek(p).kind != SC_TOK_RBRACKET) {
                arr->array.len_expr = sc_parse_expr(p);
                if (arr->array.len_expr == nullptr) return nullptr;
            }
            if (!sc_expect_rbracket(p, &(ScSpan){}, "expected ']' in array declarator")) {
                return nullptr;
            }
            *suffix = arr;
            suffix = &arr->array.elem;
        }
    }

    return ty;
}

static ScExpr *sc_parse_init_list(ScParser *p, ScAstType *cast_type, ScSpan start) {
    if (!sc_expect(p, SC_TOK_LBRACE, "expected '{'")) {
        return nullptr;
    }
    ScInitItem *items = nullptr;
    size_t count = 0;
    size_t cap = 0;
    while (sc_peek(p).kind != SC_TOK_RBRACE && sc_peek(p).kind != SC_TOK_EOF) {
        ScInitItem item = { .field_name = SC_SYM_NONE, .span = sc_peek(p).span };
        if (sc_match(p, SC_TOK_DOT)) {
            if (sc_peek(p).kind != SC_TOK_IDENT) {
                sc_diag_error(p->diag, "SC0113", sc_peek(p).span, "expected field name after '.'");
                free(items);
                return nullptr;
            }
            item.field_name = sc_advance(p).sym;
            if (!sc_expect(p, SC_TOK_EQ, "expected '=' in designated initializer")) {
                free(items);
                return nullptr;
            }
        }
        item.value = sc_parse_assign(p);
        if (item.value == nullptr) {
            free(items);
            return nullptr;
        }
        if (count >= cap) {
            void *buf = items;
            sc_parser_grow(&buf, &cap, sizeof(ScInitItem), 8);
            items = buf;
        }
        items[count++] = item;
        if (!sc_match(p, SC_TOK_COMMA)) {
            break;
        }
    }
    ScToken rb = sc_peek(p);
    if (!sc_expect(p, SC_TOK_RBRACE, "expected '}'")) {
        free(items);
        return nullptr;
    }

    ScExpr *e = sc_arena_alloc(p->arena, ScExpr);
    e->kind = SC_EXPR_INIT_LIST;
    e->span = sc_span_merge(start, rb.span);
    e->init_list.type = cast_type;
    e->init_list.count = count;
    if (count > 0) {
        e->init_list.items = sc_arena_alloc_array(p->arena, ScInitItem, count);
        memcpy(e->init_list.items, items, count * sizeof(ScInitItem));
    }
    free(items);
    return e;
}

static ScExpr *sc_parse_primary(ScParser *p);

static ScExpr *sc_parse_generic(ScParser *p) {
    ScToken start = sc_advance(p);
    if (!sc_expect(p, SC_TOK_LPAREN, "expected '(' after _Generic")) return nullptr;
    ScExpr *control = sc_parse_assign(p);
    if (control == nullptr ||
        !sc_expect(p, SC_TOK_COMMA, "expected ',' after the _Generic controlling expression")) return nullptr;
    if (control->kind == SC_EXPR_INIT_LIST && control->init_list.type == nullptr) {
        sc_diag_error(p->diag, "SC0114", control->span, "_Generic requires a controlling expression");
        return nullptr;
    }

    ScGenericAssociation *items = nullptr;
    size_t count = 0, capacity = 0;
    do {
        ScSpan span = sc_peek(p).span;
        ScAstType *type = nullptr;
        if (!sc_match(p, SC_TOK_KW_DEFAULT)) {
            type = sc_parse_type_with_declarator(p, nullptr);
            if (type == nullptr) goto fail;
        }
        if (!sc_expect(p, SC_TOK_COLON, "expected ':' in _Generic association")) goto fail;
        ScExpr *expr = sc_parse_assign(p);
        if (expr == nullptr) goto fail;
        if (expr->kind == SC_EXPR_INIT_LIST && expr->init_list.type == nullptr) {
            sc_diag_error(p->diag, "SC0114", expr->span, "_Generic association requires an expression");
            goto fail;
        }
        if (count == capacity) {
            void *buf = items;
            sc_parser_grow(&buf, &capacity, sizeof(*items), 4);
            items = buf;
        }
        items[count++] = (ScGenericAssociation){ .type = type, .expr = expr, .span = span };
    } while (sc_match(p, SC_TOK_COMMA));

    ScToken end = sc_peek(p);
    if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' after _Generic associations")) goto fail;
    ScExpr *result = sc_arena_alloc(p->arena, ScExpr);
    result->kind = SC_EXPR_GENERIC;
    result->span = sc_span_merge(start.span, end.span);
    result->generic.control = control;
    result->generic.count = count;
    result->generic.associations = sc_arena_alloc_array(p->arena, ScGenericAssociation, count);
    memcpy(result->generic.associations, items, count * sizeof(*items));
    free(items);
    return result;

fail:
    free(items);
    return nullptr;
}

static ScExpr *sc_parse_nested_primary(ScParser *p) {
    if (!sc_recursion_enter(p->diag, sc_peek(p).span)) return nullptr;
    ScExpr *expr = sc_parse_primary(p);
    sc_recursion_leave(p->diag);
    return expr;
}

static ScExpr *sc_parse_primary(ScParser *p) {
    ScToken t = sc_peek(p);
    switch (t.kind) {
        case SC_TOK_KW_GENERIC:
            return sc_parse_generic(p);
        case SC_TOK_INT_LIT: {
            sc_advance(p);
            ScExpr *e = sc_arena_alloc(p->arena, ScExpr);
            e->kind = SC_EXPR_INT;
            e->span = t.span;
            e->int_lit.val = t.int_val;
            e->int_lit.is_unsigned = t.int_is_unsigned;
            e->int_lit.long_count = t.int_long_count;
            e->int_lit.is_decimal = t.int_is_decimal;
            return e;
        }
        case SC_TOK_FLOAT_LIT: {
            sc_advance(p);
            ScExpr *e = sc_arena_alloc(p->arena, ScExpr);
            e->kind = SC_EXPR_FLOAT;
            e->span = t.span;
            e->float_val = t.float_val;
            e->float_is_f32 = t.float_is_f32;
            return e;
        }
        case SC_TOK_KW_TRUE:
        case SC_TOK_KW_FALSE: {
            sc_advance(p);
            ScExpr *e = sc_arena_alloc(p->arena, ScExpr);
            e->kind = SC_EXPR_BOOL;
            e->span = t.span;
            e->bool_val = (t.kind == SC_TOK_KW_TRUE);
            return e;
        }
        case SC_TOK_CHAR_LIT: {
            sc_advance(p);
            ScExpr *e = sc_arena_alloc(p->arena, ScExpr);
            e->kind = SC_EXPR_CHAR;
            e->span = t.span;
            e->char_val = t.int_val;
            return e;
        }
        case SC_TOK_STR_LIT: {
            sc_advance(p);
            ScExpr *e = sc_arena_alloc(p->arena, ScExpr);
            e->kind = SC_EXPR_STR;
            e->span = t.span;
            e->str_sym = t.sym;
            e->str_inexact = t.str_inexact;
            return e;
        }
        case SC_TOK_KW_NULLPTR: {
            sc_advance(p);
            ScExpr *e = sc_arena_alloc(p->arena, ScExpr);
            e->kind = SC_EXPR_NULLPTR;
            e->span = t.span;
            return e;
        }
        case SC_TOK_IDENT: {
            if (strcmp(sc_intern_str(p->intern, t.sym), "arena_alloc") == 0 &&
                sc_peek_at(p, 1).kind == SC_TOK_LPAREN) {
                sc_advance(p); /* arena_alloc */
                sc_advance(p); /* ( */
                if (sc_peek(p).kind != SC_TOK_IDENT) {
                    sc_diag_error(p->diag, "SC0122", sc_peek(p).span,
                                  "expected arena name as first argument to arena_alloc(A, T)");
                    return nullptr;
                }
                ScSymId aname = sc_advance(p).sym;
                if (!sc_expect(p, SC_TOK_COMMA, "expected ',' in arena_alloc(A, T)")) return nullptr;
                ScAstType *aty = sc_parse_type_with_declarator(p, nullptr);
                if (aty == nullptr) return nullptr;
                ScToken rp = sc_peek(p);
                if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' after arena_alloc")) return nullptr;
                ScExpr *e = sc_arena_alloc(p->arena, ScExpr);
                e->kind = SC_EXPR_ARENA_ALLOC;
                e->span = sc_span_merge(t.span, rp.span);
                e->arena_alloc.arena_name = aname;
                e->arena_alloc.alloc_type = aty;
                return e;
            }
            sc_advance(p);
            ScExpr *e = sc_arena_alloc(p->arena, ScExpr);
            e->kind = SC_EXPR_IDENT;
            e->span = t.span;
            e->ident = t.sym;
            return e;
        }
        case SC_TOK_KW_TAKE: {
            sc_advance(p);
            if (!sc_expect(p, SC_TOK_LPAREN, "expected '(' after _Take")) return nullptr;
            ScExpr *place = sc_parse_expr(p);
            if (place == nullptr) return nullptr;
            ScToken rp = sc_peek(p);
            if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' after _Take operand")) return nullptr;
            ScExpr *e = sc_arena_alloc(p->arena, ScExpr);
            e->kind = SC_EXPR_TAKE;
            e->span = sc_span_merge(t.span, rp.span);
            e->take.place = place;
            return e;
        }
        case SC_TOK_KW_BIT_CAST: {
            sc_advance(p);
            if (!sc_expect(p, SC_TOK_LPAREN, "expected '(' after sc_bit_cast")) return nullptr;
            ScAstType *target = sc_parse_type_with_declarator(p, nullptr);
            if (target == nullptr) return nullptr;
            if (!sc_expect(p, SC_TOK_COMMA, "expected ',' in sc_bit_cast(To, expr)")) return nullptr;
            ScExpr *val = sc_parse_assign(p);
            if (val == nullptr) return nullptr;
            ScToken rp = sc_peek(p);
            if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' after sc_bit_cast")) return nullptr;
            ScExpr *e = sc_arena_alloc(p->arena, ScExpr);
            e->kind = SC_EXPR_BIT_CAST;
            e->span = sc_span_merge(t.span, rp.span);
            e->cast.target_type = target;
            e->cast.expr = val;
            return e;
        }
        case SC_TOK_LBRACE:
            return sc_parse_init_list(p, nullptr, t.span);
        case SC_TOK_LPAREN: {
            sc_advance(p);
            if (sc_starts_type(p)) {
                ScAstType *ty = sc_parse_type_with_declarator(p, nullptr);
                if (ty == nullptr) return nullptr;
                if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' after type")) return nullptr;
                if (sc_peek(p).kind == SC_TOK_LBRACE) {
                    return sc_parse_init_list(p, ty, t.span);
                }
                ScExpr *operand = sc_parse_nested_primary(p);
                if (operand == nullptr) return nullptr;
                ScExpr *e = sc_arena_alloc(p->arena, ScExpr);
                e->kind = SC_EXPR_CAST;
                e->span = sc_span_merge(t.span, operand->span);
                e->cast.target_type = ty;
                e->cast.expr = operand;
                return e;
            }
            ScExpr *inner = sc_parse_expr(p);
            if (inner == nullptr) return nullptr;
            if (!sc_expect(p, SC_TOK_RPAREN, "expected ')'")) return nullptr;
            return inner;
        }
        default:
            sc_diag_error(p->diag, "SC0114", t.span, "expected expression");
            return nullptr;
    }
}

/* A bound left out of a sub-slice, placed at the token that follows it. */
static ScExpr *sc_omitted_bound(ScParser *p, ScExprKind kind) {
    ScExpr *bound = sc_arena_alloc(p->arena, ScExpr);
    bound->kind = kind;
    bound->span = sc_peek(p).span;
    if (kind == SC_EXPR_INT) bound->int_lit.is_decimal = true;
    return bound;
}

/* The calls, subscripts, members and ++/-- that follow a primary expression
 * or a compound literal. */
static ScExpr *sc_parse_suffixes(ScParser *p, ScExpr *expr) {
    if (expr == nullptr) return nullptr;

    while (true) {
        ScToken t = sc_peek(p);
        if (sc_match(p, SC_TOK_LPAREN)) {
            ScExpr **args = nullptr;
            size_t count = 0;
            size_t cap = 0;
            while (sc_peek(p).kind != SC_TOK_RPAREN && sc_peek(p).kind != SC_TOK_EOF) {
                ScExpr *arg = sc_parse_assign(p);
                if (arg == nullptr) { free(args); return nullptr; }
                if (count >= cap) {
                    void *buf = args;
                    sc_parser_grow(&buf, &cap, sizeof(ScExpr *), 4);
                    args = buf;
                }
                args[count++] = arg;
                if (!sc_match(p, SC_TOK_COMMA)) break;
                if (!sc_refuse_trailing_comma(p, "SC0114", "expected an argument after ','")) { free(args); return nullptr; }
            }
            ScToken rp = sc_peek(p);
            if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' in call")) { free(args); return nullptr; }
            ScExpr *call = sc_arena_alloc(p->arena, ScExpr);
            call->kind = SC_EXPR_CALL;
            call->span = sc_span_merge(expr->span, rp.span);
            call->call.callee = expr;
            call->call.arg_count = count;
            if (count > 0) {
                call->call.args = sc_arena_alloc_array(p->arena, ScExpr *, count);
                memcpy(call->call.args, args, count * sizeof(ScExpr *));
            }
            free(args);
            expr = call;
        } else if (sc_match(p, SC_TOK_LBRACKET)) {
            /* `[..hi]` starts at 0 and `[lo..]` ends at the base's length. */
            ScExpr *first = sc_peek(p).kind == SC_TOK_DOTDOT ? sc_omitted_bound(p, SC_EXPR_INT) : sc_parse_expr(p);
            if (first == nullptr) return nullptr;
            if (sc_match(p, SC_TOK_DOTDOT)) {
                ScTokKind after = sc_peek(p).kind;
                bool open = after == SC_TOK_RBRACKET || after == SC_TOK_RBRACKET2;
                ScExpr *hi = open ? sc_omitted_bound(p, SC_EXPR_SIZEOF_EXPR) : sc_parse_expr(p);
                if (hi == nullptr) return nullptr;
                ScSpan rb;
                if (!sc_expect_rbracket(p, &rb, "expected ']' after sub-slice")) return nullptr;
                ScExpr *sub = sc_arena_alloc(p->arena, ScExpr);
                sub->kind = SC_EXPR_SUBSLICE;
                sub->span = sc_span_merge(expr->span, rb);
                sub->subslice.base = expr;
                sub->subslice.lo = first;
                sub->subslice.hi = hi;
                expr = sub;
            } else {
                ScSpan rb;
                if (!sc_expect_rbracket(p, &rb, "expected ']' after index")) return nullptr;
                ScExpr *idx = sc_arena_alloc(p->arena, ScExpr);
                idx->kind = SC_EXPR_INDEX;
                idx->span = sc_span_merge(expr->span, rb);
                idx->index.base = expr;
                idx->index.index = first;
                expr = idx;
            }
        } else if (t.kind == SC_TOK_DOT || t.kind == SC_TOK_ARROW) {
            sc_advance(p);
            if (sc_peek(p).kind != SC_TOK_IDENT) {
                sc_diag_error(p->diag, "SC0115", sc_peek(p).span, "expected field name");
                return nullptr;
            }
            ScToken fld = sc_advance(p);
            ScExpr *mem = sc_arena_alloc(p->arena, ScExpr);
            mem->kind = SC_EXPR_MEMBER;
            mem->span = sc_span_merge(expr->span, fld.span);
            mem->member.base = expr;
            mem->member.field = fld.sym;
            mem->member.is_arrow = (t.kind == SC_TOK_ARROW);
            expr = mem;
        } else if (t.kind == SC_TOK_PLUSPLUS || t.kind == SC_TOK_MINUSMINUS) {
            sc_advance(p);
            ScExpr *un = sc_arena_alloc(p->arena, ScExpr);
            un->kind = SC_EXPR_UNARY;
            un->span = sc_span_merge(expr->span, t.span);
            un->unary.op = t.kind;
            un->unary.is_postfix = true;
            un->unary.operand = expr;
            expr = un;
        } else {
            break;
        }
    }
    return expr;
}

static ScExpr *sc_parse_unary(ScParser *p);

static ScExpr *sc_parse_nested_unary(ScParser *p) {
    if (!sc_recursion_enter(p->diag, sc_peek(p).span)) return nullptr;
    ScExpr *expr = sc_parse_unary(p);
    sc_recursion_leave(p->diag);
    return expr;
}

static ScExpr *sc_parse_unary(ScParser *p) {
    ScToken t = sc_peek(p);
    if (t.kind == SC_TOK_KW_SIZEOF || t.kind == SC_TOK_KW_ALIGNOF) {
        bool alignment = t.kind == SC_TOK_KW_ALIGNOF;
        sc_advance(p);
        if (sc_peek(p).kind == SC_TOK_LPAREN && sc_peek_at(p, 1).kind != SC_TOK_EOF) {
            size_t saved = p->pos;
            sc_advance(p);
            if (sc_starts_type(p)) {
                ScAstType *ty = sc_parse_type_with_declarator(p, nullptr);
                ScToken rp = sc_peek(p);
                if (ty != nullptr && sc_expect(p, SC_TOK_RPAREN, alignment
                        ? "expected ')' after alignof type" : "expected ')' after sizeof type")) {
                    if (!alignment && sc_peek(p).kind == SC_TOK_LBRACE) {
                        /* sizeof applied to a compound literal, not to its type name. */
                        ScExpr *literal = sc_parse_suffixes(p, sc_parse_init_list(p, ty, rp.span));
                        if (literal == nullptr) return nullptr;
                        ScExpr *e = sc_arena_alloc(p->arena, ScExpr);
                        e->kind = SC_EXPR_SIZEOF_EXPR;
                        e->span = sc_span_merge(t.span, literal->span);
                        e->sizeof_expr.expr = literal;
                        return e;
                    }
                    ScExpr *e = sc_arena_alloc(p->arena, ScExpr);
                    e->kind = SC_EXPR_TYPE_QUERY;
                    e->span = sc_span_merge(t.span, rp.span);
                    e->type_query.target_type = ty;
                    e->type_query.alignment = alignment;
                    return e;
                }
                return nullptr;
            }
            p->pos = saved;
        }
        if (alignment) {
            sc_diag_error(p->diag, "SC0110", sc_peek(p).span, "alignof requires a parenthesized type name");
            return nullptr;
        }
        ScExpr *sub = sc_parse_nested_unary(p);
        if (sub == nullptr) return nullptr;
        ScExpr *e = sc_arena_alloc(p->arena, ScExpr);
        e->kind = SC_EXPR_SIZEOF_EXPR;
        e->span = sc_span_merge(t.span, sub->span);
        e->sizeof_expr.expr = sub;
        return e;
    }

    if (t.kind == SC_TOK_MINUS || t.kind == SC_TOK_PLUS || t.kind == SC_TOK_BANG ||
        t.kind == SC_TOK_TILDE || t.kind == SC_TOK_AMP || t.kind == SC_TOK_STAR ||
        t.kind == SC_TOK_PLUSPLUS || t.kind == SC_TOK_MINUSMINUS) {
        sc_advance(p);
        ScExpr *operand = sc_parse_nested_unary(p);
        if (operand == nullptr) return nullptr;
        ScExpr *e = sc_arena_alloc(p->arena, ScExpr);
        e->kind = SC_EXPR_UNARY;
        e->span = sc_span_merge(t.span, operand->span);
        e->unary.op = t.kind;
        e->unary.is_postfix = false;
        e->unary.operand = operand;
        return e;
    }

    /* Cast expression `(Type) unary` */
    if (t.kind == SC_TOK_LPAREN) {
        size_t saved = p->pos;
        sc_advance(p);
        if (sc_starts_type(p)) {
            ScAstType *ty = sc_parse_type_with_declarator(p, nullptr);
            if (ty == nullptr) return nullptr;
            if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' after cast type")) return nullptr;
            if (sc_peek(p).kind == SC_TOK_LBRACE) {
                return sc_parse_suffixes(p, sc_parse_init_list(p, ty, t.span));
            }
            ScExpr *operand = sc_parse_nested_unary(p);
            if (operand == nullptr) return nullptr;
            ScExpr *e = sc_arena_alloc(p->arena, ScExpr);
            e->kind = SC_EXPR_CAST;
            e->span = sc_span_merge(t.span, operand->span);
            e->cast.target_type = ty;
            e->cast.expr = operand;
            return e;
        }
        p->pos = saved;
    }

    return sc_parse_suffixes(p, sc_parse_primary(p));
}

static int sc_binop_prec(ScTokKind k) {
    switch (k) {
        case SC_TOK_STAR:
        case SC_TOK_SLASH:
        case SC_TOK_PERCENT:    return 10;
        case SC_TOK_PLUS:
        case SC_TOK_MINUS:      return 9;
        case SC_TOK_LSHIFT:
        case SC_TOK_RSHIFT:     return 8;
        case SC_TOK_LT:
        case SC_TOK_LT_EQ:
        case SC_TOK_GT:
        case SC_TOK_GT_EQ:      return 7;
        case SC_TOK_EQEQ:
        case SC_TOK_BANG_EQ:    return 6;
        case SC_TOK_AMP:        return 5;
        case SC_TOK_CARET:      return 4;
        case SC_TOK_PIPE:       return 3;
        case SC_TOK_AMPAMP:     return 2;
        case SC_TOK_PIPEPIPE:   return 1;
        default:                return 0;
    }
}

static ScExpr *sc_parse_binary(ScParser *p, int min_prec) {
    ScExpr *lhs = sc_parse_unary(p);
    if (lhs == nullptr) return nullptr;

    while (true) {
        ScToken op = sc_peek(p);
        int prec = sc_binop_prec(op.kind);
        if (prec < min_prec || prec == 0) {
            break;
        }
        sc_advance(p);
        ScExpr *rhs = sc_parse_binary(p, prec + 1);
        if (rhs == nullptr) return nullptr;
        ScExpr *bin = sc_arena_alloc(p->arena, ScExpr);
        bin->kind = SC_EXPR_BINARY;
        bin->span = sc_span_merge(lhs->span, rhs->span);
        bin->binary.op = op.kind;
        bin->binary.lhs = lhs;
        bin->binary.rhs = rhs;
        lhs = bin;
    }
    return lhs;
}

static bool sc_is_assign_op(ScTokKind k) {
    switch (k) {
        case SC_TOK_EQ:
        case SC_TOK_PLUS_EQ:
        case SC_TOK_MINUS_EQ:
        case SC_TOK_STAR_EQ:
        case SC_TOK_SLASH_EQ:
        case SC_TOK_PERCENT_EQ:
        case SC_TOK_AMP_EQ:
        case SC_TOK_PIPE_EQ:
        case SC_TOK_CARET_EQ:
        case SC_TOK_LSHIFT_EQ:
        case SC_TOK_RSHIFT_EQ:
            return true;
        default:
            return false;
    }
}

static ScExpr *sc_parse_assign_impl(ScParser *p);

static ScExpr *sc_parse_assign(ScParser *p) {
    if (!sc_recursion_enter(p->diag, sc_peek(p).span)) return nullptr;
    ScExpr *result = sc_parse_assign_impl(p);
    sc_recursion_leave(p->diag);
    return result;
}

static ScExpr *sc_parse_assign_impl(ScParser *p) {
    ScExpr *lhs = sc_parse_binary(p, 1);
    if (lhs == nullptr) return nullptr;
    if (sc_match(p, SC_TOK_QUESTION)) {
        ScExpr *then_e = sc_parse_expr(p);
        if (then_e == nullptr) return nullptr;
        if (!sc_expect(p, SC_TOK_COLON, "expected ':' in ternary expression")) return nullptr;
        ScExpr *else_e = sc_parse_assign(p);
        if (else_e == nullptr) return nullptr;
        ScExpr *ter = sc_arena_alloc(p->arena, ScExpr);
        ter->kind = SC_EXPR_TERNARY;
        ter->span = sc_span_merge(lhs->span, else_e->span);
        ter->ternary.cond = lhs;
        ter->ternary.then_expr = then_e;
        ter->ternary.else_expr = else_e;
        return ter;
    }
    if (sc_is_assign_op(sc_peek(p).kind)) {
        ScToken op = sc_advance(p);
        ScExpr *rhs = sc_parse_assign(p);
        if (rhs == nullptr) return nullptr;
        ScExpr *bin = sc_arena_alloc(p->arena, ScExpr);
        bin->kind = SC_EXPR_BINARY;
        bin->span = sc_span_merge(lhs->span, rhs->span);
        bin->binary.op = op.kind;
        bin->binary.lhs = lhs;
        bin->binary.rhs = rhs;
        return bin;
    }
    return lhs;
}

static ScExpr *sc_parse_expr(ScParser *p) {
    return sc_parse_assign(p);
}

static ScStmt *sc_parse_var_decl(ScParser *p, bool require_semi) {
    ScSpan start = sc_peek(p).span;
    bool is_static = sc_match(p, SC_TOK_KW_STATIC);
    ScSymId name = SC_SYM_NONE;
    ScAstType *ty = sc_parse_type_with_declarator(p, &name);
    if (ty == nullptr) return nullptr;
    if (name == SC_SYM_NONE) {
        sc_diag_error(p->diag, "SC0116", sc_peek(p).span, "expected variable name");
        return nullptr;
    }
    ScExpr *init = nullptr;
    if (sc_match(p, SC_TOK_EQ)) {
        init = sc_parse_assign(p);
        if (init == nullptr) return nullptr;
    }
    ScToken end = sc_peek(p);
    if (require_semi && !sc_expect(p, SC_TOK_SEMI, "expected ';' after variable declaration")) {
        return nullptr;
    }
    ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
    s->kind = SC_STMT_VAR;
    s->span = sc_span_merge(start, end.span);
    s->var.name = name;
    s->var.type = ty;
    s->var.init = init;
    s->var.is_const = ty->is_const;
    s->var.is_static = is_static;
    return s;
}

static ScStmt *sc_parse_block_item(ScParser *p) {
    ScToken kind = sc_peek(p);
    if ((kind.kind != SC_TOK_KW_STRUCT && kind.kind != SC_TOK_KW_UNION) ||
        sc_peek_at(p, 1).kind != SC_TOK_IDENT || sc_peek_at(p, 2).kind != SC_TOK_SEMI) {
        return sc_parse_stmt(p);
    }
    sc_advance(p);
    ScToken name = sc_advance(p);
    ScToken semi = sc_advance(p);
    bool is_union = kind.kind == SC_TOK_KW_UNION;
    const ScLocalTag *prior = sc_find_local_tag(p, name.sym, p->block_tags);
    if (prior != nullptr && prior->decl->record.is_union != is_union) {
        sc_diag_error(p->diag, "SC0227", name.span, "forward declaration conflicts with the kind of this tag");
        return nullptr;
    }
    if (prior == nullptr) {
        /* Backend A emits these opaque types as declarations with unique
         * names. References have already been bound in their block scope. */
        char unique[80];
        ScFileId root = p->toks[p->len - 1].span.file_id;
        if (p->local_tag_count == SIZE_MAX) abort();
        snprintf(unique, sizeof(unique), "_sc_local_tag_%u_%zu", root, p->local_tag_count++);
        ScDecl *decl = sc_arena_alloc(p->arena, ScDecl);
        *decl = (ScDecl){ .kind = SC_DECL_STRUCT, .name = sc_intern(p->intern, unique),
                         .span = name.span, .tag_input = root,
                         .record = { .is_forward = true, .is_union = is_union } };
        ScLocalTag *tag = sc_arena_alloc(p->arena, ScLocalTag);
        *tag = (ScLocalTag){ .name = name.sym, .decl = decl, .in_scope = p->local_tags, .all = p->all_local_tags };
        p->local_tags = p->all_local_tags = tag;
    }
    ScStmt *empty = sc_arena_alloc(p->arena, ScStmt);
    empty->kind = SC_STMT_BLOCK;
    empty->span = sc_span_merge(kind.span, semi.span);
    return empty;
}

static ScStmt *sc_parse_block(ScParser *p) {
    ScToken lb = sc_peek(p);
    if (!sc_expect(p, SC_TOK_LBRACE, "expected '{'")) return nullptr;

    ScStmt **stmts = nullptr;
    size_t count = 0;
    size_t cap = 0;
    const ScLocalTag *outer = p->block_tags;
    p->block_tags = p->local_tags;

    while (sc_peek(p).kind != SC_TOK_RBRACE && sc_peek(p).kind != SC_TOK_EOF) {
        size_t before = p->pos;
        ScStmt *st = sc_parse_block_item(p);
        if (st == nullptr || p->pos <= before) {
            p->local_tags = p->block_tags;
            p->block_tags = outer;
            free(stmts);
            return nullptr;
        }
        if (count >= cap) {
            void *buf = stmts;
            sc_parser_grow(&buf, &cap, sizeof(ScStmt *), 8);
            stmts = buf;
        }
        stmts[count++] = st;
    }
    ScToken rb = sc_peek(p);
    p->local_tags = p->block_tags;
    p->block_tags = outer;
    if (!sc_expect(p, SC_TOK_RBRACE, "expected '}'")) { free(stmts); return nullptr; }

    ScStmt *blk = sc_arena_alloc(p->arena, ScStmt);
    blk->kind = SC_STMT_BLOCK;
    blk->span = sc_span_merge(lb.span, rb.span);
    blk->block.count = count;
    if (count > 0) {
        blk->block.stmts = sc_arena_alloc_array(p->arena, ScStmt *, count);
        memcpy(blk->block.stmts, stmts, count * sizeof(ScStmt *));
    }
    free(stmts);
    return blk;
}

/* static_assert(condition, message); after its keyword. */
static bool sc_parse_static_assert(ScParser *p, ScExpr **condition, ScSymId *message, ScSpan *end) {
    *message = SC_SYM_NONE;
    if (!sc_expect(p, SC_TOK_LPAREN, "expected '(' after static_assert")) return false;
    *condition = sc_parse_assign(p);
    if (*condition == nullptr) return false;
    if (sc_match(p, SC_TOK_COMMA) && !sc_parse_message(p, message, "expected a string after ',' in static_assert")) return false;
    if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' after static_assert")) return false;
    *end = sc_peek(p).span;
    return sc_expect(p, SC_TOK_SEMI, "expected ';' after static_assert");
}

static ScStmt *sc_parse_stmt_impl(ScParser *p);

static ScStmt *sc_parse_stmt(ScParser *p) {
    if (!sc_recursion_enter(p->diag, sc_peek(p).span)) return nullptr;
    ScStmt *result = sc_parse_stmt_impl(p);
    sc_recursion_leave(p->diag);
    return result;
}

static ScStmt *sc_parse_stmt_impl(ScParser *p) {
    ScAttrInfo sattrs = {};
    if (!sc_parse_attributes(p, &sattrs)) return nullptr;
    if (sattrs.is_packed) {
        sc_diag_error(p->diag, "SC0245", sc_peek(p).span, "[[sc::packed]] belongs on a record definition");
        return nullptr;
    }
    if (!sc_reject_misplaced_attrs(p, &sattrs, false, false, false, false)) return nullptr;
    ScToken t = sc_peek(p);

    if (t.kind == SC_TOK_LBRACE) {
        return sc_parse_block(p);
    }
    if (t.kind == SC_TOK_KW_STATIC_ASSERT) {
        sc_advance(p);
        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_STATIC_ASSERT;
        ScSpan end;
        if (!sc_parse_static_assert(p, &s->static_assert_s.cond, &s->static_assert_s.msg, &end)) return nullptr;
        s->span = sc_span_merge(t.span, end);
        return s;
    }
    if (t.kind == SC_TOK_KW_ARENA) {
        sc_advance(p);
        if (sc_peek(p).kind != SC_TOK_IDENT) {
            sc_diag_error(p->diag, "SC0123", sc_peek(p).span, "expected arena region name after 'arena'");
            return nullptr;
        }
        ScToken aname = sc_advance(p);
        if (sc_peek(p).kind == SC_TOK_IDENT) {
            const char *op = sc_intern_str(p->intern, aname.sym);
            bool reset = strcmp(op, "reset") == 0;
            if (reset || strcmp(op, "free") == 0) {
                ScToken name = sc_advance(p);
                ScToken end = sc_peek(p);
                if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after arena operation")) return nullptr;
                ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
                s->kind = reset ? SC_STMT_ARENA_RESET : SC_STMT_ARENA_FREE;
                s->span = sc_span_merge(t.span, end.span);
                s->arena_op.name = name.sym;
                return s;
            }
        }
        ScStmt *body = sc_parse_block(p);
        if (body == nullptr) return nullptr;
        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_ARENA;
        s->span = sc_span_merge(t.span, body->span);
        s->arena_s.name = aname.sym;
        s->arena_s.body = body;
        return s;
    }
    if (t.kind == SC_TOK_KW_SWITCH) {
        sc_advance(p);
        if (!sc_expect(p, SC_TOK_LPAREN, "expected '(' after 'switch'")) return nullptr;
        ScExpr *cond = sc_parse_expr(p);
        if (cond == nullptr) return nullptr;
        if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' after switch condition")) return nullptr;
        if (!sc_expect(p, SC_TOK_LBRACE, "expected '{' in switch")) return nullptr;

        ScSwitchCase *cases = nullptr;
        size_t ccount = 0;
        size_t ccap = 0;
        const ScLocalTag *outer = p->block_tags;
        p->block_tags = p->local_tags;
        while (sc_peek(p).kind != SC_TOK_RBRACE && sc_peek(p).kind != SC_TOK_EOF) {
            ScSwitchCase sc = { .span = sc_peek(p).span };
            if (sc_match(p, SC_TOK_KW_CASE)) {
                sc.label = sc_parse_assign(p);
                if (sc.label == nullptr) { p->local_tags = p->block_tags; p->block_tags = outer; free(cases); return nullptr; }
                if (!sc_expect(p, SC_TOK_COLON, "expected ':' after case label")) { p->local_tags = p->block_tags; p->block_tags = outer; free(cases); return nullptr; }
            } else if (sc_match(p, SC_TOK_KW_DEFAULT)) {
                sc.is_default = true;
                if (!sc_expect(p, SC_TOK_COLON, "expected ':' after default")) { p->local_tags = p->block_tags; p->block_tags = outer; free(cases); return nullptr; }
            } else {
                sc_diag_error(p->diag, "SC0125", sc_peek(p).span, "expected 'case' or 'default' in structured switch");
                p->local_tags = p->block_tags;
                p->block_tags = outer;
                free(cases);
                return nullptr;
            }
            ScStmt **stmts = nullptr;
            size_t scount = 0;
            size_t scap = 0;
            while (sc_peek(p).kind != SC_TOK_KW_CASE &&
                   sc_peek(p).kind != SC_TOK_KW_DEFAULT &&
                   sc_peek(p).kind != SC_TOK_RBRACE &&
                   sc_peek(p).kind != SC_TOK_EOF) {
                if (sc_peek(p).kind == SC_TOK_LBRACKET2 && sc_peek_at(p, 1).kind == SC_TOK_IDENT &&
                    strcmp(sc_intern_str(p->intern, sc_peek_at(p, 1).sym), "fallthrough") == 0 &&
                    sc_peek_at(p, 2).kind == SC_TOK_RBRACKET2) {
                    ScSpan marker = sc_advance(p).span;
                    sc_advance(p);
                    sc_advance(p);
                    if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after [[fallthrough]]")) {
                        p->local_tags = p->block_tags;
                        p->block_tags = outer;
                        free(stmts);
                        free(cases);
                        return nullptr;
                    }
                    ScTokKind next = sc_peek(p).kind;
                    if (next != SC_TOK_KW_CASE && next != SC_TOK_KW_DEFAULT) {
                        sc_diag_error(p->diag, "SC0124", marker, "[[fallthrough]] must precede the next switch label");
                        p->local_tags = p->block_tags;
                        p->block_tags = outer;
                        free(stmts);
                        free(cases);
                        return nullptr;
                    }
                    sc.fallthrough = true;
                    break;
                }
                size_t before = p->pos;
                ScStmt *st = sc_parse_block_item(p);
                if (st == nullptr || p->pos <= before) {
                    p->local_tags = p->block_tags;
                    p->block_tags = outer;
                    free(stmts);
                    free(cases);
                    return nullptr;
                }
                if (scount >= scap) {
                    void *buf = stmts;
                    sc_parser_grow(&buf, &scap, sizeof(ScStmt *), 4);
                    stmts = buf;
                }
                stmts[scount++] = st;
            }
            sc.stmt_count = scount;
            if (scount > 0) {
                sc.stmts = sc_arena_alloc_array(p->arena, ScStmt *, scount);
                memcpy(sc.stmts, stmts, scount * sizeof(ScStmt *));
            }
            free(stmts);
            if (ccount >= ccap) {
                void *buf = cases;
                sc_parser_grow(&buf, &ccap, sizeof(ScSwitchCase), 4);
                cases = buf;
            }
            cases[ccount++] = sc;
        }
        ScToken rb = sc_peek(p);
        p->local_tags = p->block_tags;
        p->block_tags = outer;
        if (!sc_expect(p, SC_TOK_RBRACE, "expected '}' after switch")) { free(cases); return nullptr; }

        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_SWITCH;
        s->span = sc_span_merge(t.span, rb.span);
        s->switch_s.cond = cond;
        s->switch_s.case_count = ccount;
        if (ccount > 0) {
            s->switch_s.cases = sc_arena_alloc_array(p->arena, ScSwitchCase, ccount);
            memcpy(s->switch_s.cases, cases, ccount * sizeof(ScSwitchCase));
        }
        free(cases);
        return s;
    }
    if (t.kind == SC_TOK_KW_IF) {
        sc_advance(p);
        if (!sc_expect(p, SC_TOK_LPAREN, "expected '(' after 'if'")) return nullptr;
        ScExpr *cond = sc_parse_expr(p);
        if (cond == nullptr) return nullptr;
        if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' after if condition")) return nullptr;
        ScStmt *then_br = sc_parse_stmt(p);
        if (then_br == nullptr) return nullptr;
        ScStmt *else_br = nullptr;
        if (sc_match(p, SC_TOK_KW_ELSE)) {
            else_br = sc_parse_stmt(p);
            if (else_br == nullptr) return nullptr;
        }
        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_IF;
        s->span = sc_span_merge(t.span, else_br != nullptr ? else_br->span : then_br->span);
        s->if_s.cond = cond;
        s->if_s.then_br = then_br;
        s->if_s.else_br = else_br;
        return s;
    }
    if (t.kind == SC_TOK_KW_DO) {
        sc_advance(p);
        ScStmt *body = sc_parse_stmt(p);
        if (body == nullptr) return nullptr;
        if (!sc_expect(p, SC_TOK_KW_WHILE, "expected 'while' after 'do' body")) return nullptr;
        if (!sc_expect(p, SC_TOK_LPAREN, "expected '(' after 'while'")) return nullptr;
        ScExpr *cond = sc_parse_expr(p);
        if (cond == nullptr) return nullptr;
        if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' after do-while condition")) return nullptr;
        ScSpan end = sc_peek(p).span;
        if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after do-while statement")) return nullptr;
        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_DO_WHILE;
        s->span = sc_span_merge(t.span, end);
        s->while_s.cond = cond;
        s->while_s.body = body;
        return s;
    }
    if (t.kind == SC_TOK_KW_WHILE) {
        sc_advance(p);
        if (!sc_expect(p, SC_TOK_LPAREN, "expected '(' after 'while'")) return nullptr;
        ScExpr *cond = sc_parse_expr(p);
        if (cond == nullptr) return nullptr;
        if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' after while condition")) return nullptr;
        ScStmt *body = sc_parse_stmt(p);
        if (body == nullptr) return nullptr;
        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_WHILE;
        s->span = sc_span_merge(t.span, body->span);
        s->while_s.cond = cond;
        s->while_s.body = body;
        return s;
    }
    if (t.kind == SC_TOK_KW_FOR) {
        sc_advance(p);
        if (!sc_expect(p, SC_TOK_LPAREN, "expected '(' after 'for'")) return nullptr;
        ScStmt *init = nullptr;
        if (sc_peek(p).kind != SC_TOK_SEMI) {
            if (sc_starts_type(p)) {
                init = sc_parse_var_decl(p, true);
            } else {
                ScExpr *ie = sc_parse_expr(p);
                if (ie == nullptr) return nullptr;
                if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after for init")) return nullptr;
                init = sc_arena_alloc(p->arena, ScStmt);
                init->kind = SC_STMT_EXPR;
                init->span = ie->span;
                init->expr.expr = ie;
            }
            if (init == nullptr) return nullptr;
        } else {
            sc_advance(p);
        }
        ScExpr *cond = nullptr;
        if (sc_peek(p).kind != SC_TOK_SEMI) {
            cond = sc_parse_expr(p);
            if (cond == nullptr) return nullptr;
        }
        if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after for condition")) return nullptr;
        ScExpr *step = nullptr;
        if (sc_peek(p).kind != SC_TOK_RPAREN) {
            step = sc_parse_expr(p);
            if (step == nullptr) return nullptr;
        }
        if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' after for header")) return nullptr;
        ScStmt *body = sc_parse_stmt(p);
        if (body == nullptr) return nullptr;
        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_FOR;
        s->span = sc_span_merge(t.span, body->span);
        s->for_s.init = init;
        s->for_s.cond = cond;
        s->for_s.step = step;
        s->for_s.body = body;
        return s;
    }
    if (t.kind == SC_TOK_KW_RETURN) {
        sc_advance(p);
        ScExpr *val = nullptr;
        if (sc_peek(p).kind != SC_TOK_SEMI) {
            val = sc_parse_expr(p);
            if (val == nullptr) return nullptr;
        }
        ScToken semi = sc_peek(p);
        if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after return")) return nullptr;
        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_RETURN;
        s->span = sc_span_merge(t.span, semi.span);
        s->ret.expr = val;
        return s;
    }
    if (t.kind == SC_TOK_KW_BREAK) {
        sc_advance(p);
        ScToken semi = sc_peek(p);
        if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after break")) return nullptr;
        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_BREAK;
        s->span = sc_span_merge(t.span, semi.span);
        return s;
    }
    if (t.kind == SC_TOK_KW_CONTINUE) {
        sc_advance(p);
        ScToken semi = sc_peek(p);
        if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after continue")) return nullptr;
        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_CONTINUE;
        s->span = sc_span_merge(t.span, semi.span);
        return s;
    }
    if (t.kind == SC_TOK_KW_GOTO) {
        sc_advance(p);
        if (sc_peek(p).kind != SC_TOK_IDENT) {
            sc_diag_error(p->diag, "SC0117", sc_peek(p).span, "expected label name after goto");
            return nullptr;
        }
        ScToken lbl = sc_advance(p);
        if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after goto")) return nullptr;
        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_GOTO;
        s->span = sc_span_merge(t.span, lbl.span);
        s->goto_s.label = lbl.sym;
        return s;
    }
    if (t.kind == SC_TOK_KW_DEFER) {
        sc_advance(p);
        ScStmt *body = sc_parse_stmt(p);
        if (body == nullptr) return nullptr;
        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_DEFER;
        s->span = sc_span_merge(t.span, body->span);
        s->defer_s.body = body;
        return s;
    }
    if (t.kind == SC_TOK_IDENT && sc_peek_at(p, 1).kind == SC_TOK_COLON) {
        sc_advance(p);
        sc_advance(p);
        ScStmt *inner = sc_parse_stmt(p);
        if (inner == nullptr) return nullptr;
        ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
        s->kind = SC_STMT_LABEL;
        s->span = sc_span_merge(t.span, inner->span);
        s->label_s.label = t.sym;
        s->label_s.stmt = inner;
        return s;
    }
    if (t.kind == SC_TOK_KW_STATIC || sc_starts_type(p)) {
        return sc_parse_var_decl(p, true);
    }

    ScExpr *e = sc_parse_expr(p);
    if (e == nullptr) return nullptr;
    ScToken semi = sc_peek(p);
    if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after expression")) return nullptr;
    ScStmt *s = sc_arena_alloc(p->arena, ScStmt);
    s->kind = SC_STMT_EXPR;
    s->span = sc_span_merge(e->span, semi.span);
    s->expr.expr = e;
    return s;
}

static ScDecl *sc_parse_record_decl(ScParser *p, bool is_union, ScSpan start, const ScAttrInfo *attrs) {
    if (sc_peek(p).kind != SC_TOK_IDENT) {
        sc_diag_error(p->diag, "SC0118", sc_peek(p).span, "expected struct/union name");
        return nullptr;
    }
    ScToken name = sc_advance(p);
    ScSymId *lt_params = nullptr;
    size_t lt_count = 0;
    if (!sc_parse_lifetime_params(p, &lt_params, &lt_count)) return nullptr;

    ScToken semi = sc_peek(p);
    if (sc_match(p, SC_TOK_SEMI)) {
        if (!sc_reject_misplaced_attrs(p, attrs, false, false, false, false)) return nullptr;
        if (attrs->is_cell || attrs->is_packed || attrs->tagged_by != SC_SYM_NONE ||
            attrs->drop_fn != SC_SYM_NONE || attrs->drop_ptr_fn != SC_SYM_NONE || lt_count != 0) {
            sc_diag_error(p->diag, "SC0118", start, "record layout, ownership and lifetimes belong on the definition");
            return nullptr;
        }
        ScDecl *d = sc_arena_alloc(p->arena, ScDecl);
        d->kind = SC_DECL_STRUCT;
        d->name = name.sym;
        d->span = sc_span_merge(start, semi.span);
        d->record.is_union = is_union;
        d->record.is_forward = true;
        return d;
    }
    if (!sc_reject_misplaced_attrs(p, attrs, true, false, false, false)) return nullptr;

    if (!sc_expect(p, SC_TOK_LBRACE, "expected '{' in struct/union definition")) return nullptr;

    ScFieldDecl *fields = nullptr;
    size_t count = 0;
    size_t cap = 0;
    while (sc_peek(p).kind != SC_TOK_RBRACE && sc_peek(p).kind != SC_TOK_EOF) {
        ScAttrInfo fattr = {};
        if (!sc_parse_attributes(p, &fattr)) { free(fields); return nullptr; }
        if (fattr.is_packed) {
            sc_diag_error(p->diag, "SC0245", sc_peek(p).span, "[[sc::packed]] belongs on a record definition");
            free(fields);
            return nullptr;
        }
        if (!sc_reject_misplaced_attrs(p, &fattr, false, false, false, false)) { free(fields); return nullptr; }
        /* Anonymous tagged union block inside a struct: `union { [[sc::when(A)]] int a; ... };` */
        if (!is_union && sc_peek(p).kind == SC_TOK_KW_UNION && sc_peek_at(p, 1).kind == SC_TOK_LBRACE) {
            sc_advance(p); /* union */
            sc_advance(p); /* { */
            while (sc_peek(p).kind != SC_TOK_RBRACE && sc_peek(p).kind != SC_TOK_EOF) {
                ScAttrInfo vattr = {};
                if (!sc_parse_attributes(p, &vattr)) { free(fields); return nullptr; }
                if (!sc_reject_misplaced_attrs(p, &vattr, false, false, false, false)) { free(fields); return nullptr; }
                ScSpan vstart = sc_peek(p).span;
                ScSymId vname = SC_SYM_NONE;
                ScAstType *vty = sc_parse_type_with_declarator(p, &vname);
                if (vty == nullptr) { free(fields); return nullptr; }
                ScToken vsemi = sc_peek(p);
                if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after union variant")) { free(fields); return nullptr; }
                if (count >= cap) {
                    void *buf = fields;
                    sc_parser_grow(&buf, &cap, sizeof(ScFieldDecl), 8);
                    fields = buf;
                }
                fields[count++] = (ScFieldDecl){
                    .name = vname,
                    .type = vty,
                    .span = sc_span_merge(vstart, vsemi.span),
                    .is_union_variant = true,
                    .when_variant = vattr.when_variant,
                };
            }
            if (!sc_expect(p, SC_TOK_RBRACE, "expected '}' after union")) { free(fields); return nullptr; }
            if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after union")) { free(fields); return nullptr; }
            continue;
        }
        ScSpan fstart = sc_peek(p).span;
        ScSymId fname = SC_SYM_NONE;
        ScAstType *fty = sc_parse_type_with_declarator(p, &fname);
        if (fty == nullptr) { free(fields); return nullptr; }
        ScExpr *bw = nullptr;
        if (!is_union && sc_match(p, SC_TOK_COLON)) {
            bw = sc_parse_assign(p);
            if (bw == nullptr) { free(fields); return nullptr; }
        }
        if (fname == SC_SYM_NONE && bw == nullptr) {
            sc_diag_error(p->diag, "SC0119", sc_peek(p).span, "expected field name");
            free(fields);
            return nullptr;
        }
        ScToken semi = sc_peek(p);
        if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after struct field")) { free(fields); return nullptr; }
        if (count >= cap) {
            void *buf = fields;
            sc_parser_grow(&buf, &cap, sizeof(ScFieldDecl), 8);
            fields = buf;
        }
        fields[count++] = (ScFieldDecl){
            .name = fname,
            .type = fty,
            .span = sc_span_merge(fstart, semi.span),
            .counted_by = fattr.counted_by,
            .sized_by = fattr.sized_by,
            .bit_width = bw,
        };
    }
    ScToken rb = sc_peek(p);
    if (!sc_expect(p, SC_TOK_RBRACE, "expected '}'")) { free(fields); return nullptr; }
    if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after struct definition")) { free(fields); return nullptr; }

    ScDecl *d = sc_arena_alloc(p->arena, ScDecl);
    d->kind = SC_DECL_STRUCT;
    d->name = name.sym;
    d->span = sc_span_merge(start, rb.span);
    d->record.is_union = is_union;
    d->record.is_cell = attrs->is_cell;
    d->record.is_packed = attrs->is_packed;
    d->record.tagged_by = attrs->tagged_by;
    d->record.field_count = count;
    d->record.drop_fn = attrs->drop_fn;
    d->record.drop_ptr_fn = attrs->drop_ptr_fn;
    d->record.lifetime_params = lt_params;
    d->record.lifetime_param_count = lt_count;
    if (count > 0) {
        d->record.fields = sc_arena_alloc_array(p->arena, ScFieldDecl, count);
        memcpy(d->record.fields, fields, count * sizeof(ScFieldDecl));
    }
    free(fields);
    return d;
}

static bool sc_parse_enum_literal(ScParser *p, ScToken *lit, int64_t *out) {
    bool neg = sc_match(p, SC_TOK_MINUS);
    if (sc_peek(p).kind != SC_TOK_INT_LIT) {
        sc_diag_error(p->diag, "SC0128", sc_peek(p).span, "expected integer literal for enum value");
        return false;
    }
    *lit = sc_advance(p);
    if (lit->int_val > (uint64_t)INT64_MAX + (neg ? 1U : 0U)) {
        sc_diag_error(p->diag, "SC0128", lit->span, "enum value out of signed 64-bit range");
        return false;
    }
    *out = (int64_t)(neg ? 0 - lit->int_val : lit->int_val);
    return true;
}

/* An integer literal, negated or not. In parentheses another may be subtracted
 * from it, which is how <stdint.h> writes INT64_MIN. */
static bool sc_parse_enum_value(ScParser *p, int64_t *out) {
    bool parens = sc_match(p, SC_TOK_LPAREN);
    ScToken lit = {};
    if (!sc_parse_enum_literal(p, &lit, out)) return false;
    if (!parens) return true;
    if (sc_match(p, SC_TOK_MINUS)) {
        ScToken second = {};
        int64_t amount = 0;
        if (!sc_parse_enum_literal(p, &second, &amount)) return false;
        bool is_int = lit.int_long_count == 0 && lit.int_val <= INT32_MAX &&
                      second.int_long_count == 0 && second.int_val <= INT32_MAX;
        if (lit.int_is_unsigned || second.int_is_unsigned || ckd_sub(out, *out, amount) ||
            (is_int && (*out < INT32_MIN || *out > INT32_MAX))) {
            sc_diag_error(p->diag, "SC0128", lit.span, "enum value needs a signed difference in the range of its type");
            return false;
        }
    }
    return sc_expect(p, SC_TOK_RPAREN, "expected ')' after enum value");
}

static ScDecl *sc_parse_enum_decl(ScParser *p, ScSpan start) {
    if (sc_peek(p).kind != SC_TOK_IDENT) {
        sc_diag_error(p->diag, "SC0126", sc_peek(p).span, "expected enum name");
        return nullptr;
    }
    ScToken name = sc_advance(p);
    ScAstType *underlying = nullptr;
    if (sc_match(p, SC_TOK_COLON)) {
        underlying = sc_parse_base_type(p);
        if (underlying == nullptr) return nullptr;
    }
    if (!sc_expect(p, SC_TOK_LBRACE, "expected '{' in enum definition")) return nullptr;

    ScEnumVariant *vars = nullptr;
    size_t count = 0;
    size_t cap = 0;
    int64_t next_val = 0;
    bool next_val_overflow = false;
    while (sc_peek(p).kind != SC_TOK_RBRACE && sc_peek(p).kind != SC_TOK_EOF) {
        if (sc_peek(p).kind != SC_TOK_IDENT) {
            sc_diag_error(p->diag, "SC0127", sc_peek(p).span, "expected enum enumerator name");
            free(vars);
            return nullptr;
        }
        ScToken vt = sc_advance(p);
        int64_t val = next_val;
        if (sc_match(p, SC_TOK_EQ)) {
            if (!sc_parse_enum_value(p, &val)) {
                free(vars);
                return nullptr;
            }
        } else if (next_val_overflow) {
            sc_diag_error(p->diag, "SC0128", vt.span, "implicit enum value overflows signed 64-bit range");
            free(vars);
            return nullptr;
        }
        next_val_overflow = ckd_add(&next_val, val, (int64_t)1);
        if (count >= cap) {
            void *buf = vars;
            sc_parser_grow(&buf, &cap, sizeof(ScEnumVariant), 8);
            vars = buf;
        }
        vars[count++] = (ScEnumVariant){ .name = vt.sym, .value = val, .span = vt.span };
        if (!sc_match(p, SC_TOK_COMMA)) break;
    }
    ScToken rb = sc_peek(p);
    if (!sc_expect(p, SC_TOK_RBRACE, "expected '}' after enum")) { free(vars); return nullptr; }
    if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after enum")) { free(vars); return nullptr; }

    ScDecl *d = sc_arena_alloc(p->arena, ScDecl);
    d->kind = SC_DECL_ENUM;
    d->name = name.sym;
    d->span = sc_span_merge(start, rb.span);
    d->enum_d.variant_count = count;
    d->enum_d.underlying_type = underlying;
    if (count > 0) {
        d->enum_d.variants = sc_arena_alloc_array(p->arena, ScEnumVariant, count);
        memcpy(d->enum_d.variants, vars, count * sizeof(ScEnumVariant));
    }
    free(vars);
    return d;
}

static ScDecl *sc_parse_top_decl(ScParser *p) {
    ScAttrInfo attrs = {};
    if (!sc_parse_attributes(p, &attrs)) return nullptr;

    ScSpan start = sc_peek(p).span;
    if (attrs.is_packed && sc_peek(p).kind != SC_TOK_KW_STRUCT &&
        sc_peek(p).kind != SC_TOK_KW_UNION && sc_peek(p).kind != SC_TOK_KW_TYPEDEF) {
        sc_diag_error(p->diag, "SC0245", start, "[[sc::packed]] belongs on a record definition");
        return nullptr;
    }

    /* Top-level static_assert(...) */
    if (sc_peek(p).kind == SC_TOK_KW_STATIC_ASSERT) {
        if (!sc_reject_misplaced_attrs(p, &attrs, false, false, false, false)) return nullptr;
        sc_advance(p);
        ScDecl *d = sc_arena_alloc(p->arena, ScDecl);
        d->kind = SC_DECL_STATIC_ASSERT;
        ScSpan end;
        if (!sc_parse_static_assert(p, &d->static_assert_d.cond, &d->static_assert_d.msg, &end)) return nullptr;
        d->span = sc_span_merge(start, end);
        return d;
    }

    /* Standalone enum definition: `enum Kind [: uint8_t] { ... };` */
    if (sc_peek(p).kind == SC_TOK_KW_ENUM &&
        sc_peek_at(p, 1).kind == SC_TOK_IDENT &&
        (sc_peek_at(p, 2).kind == SC_TOK_LBRACE || sc_peek_at(p, 2).kind == SC_TOK_COLON)) {
        if (!sc_reject_misplaced_attrs(p, &attrs, false, false, false, false)) return nullptr;
        sc_advance(p);
        return sc_parse_enum_decl(p, start);
    }

    /* typedef */
    if (sc_match(p, SC_TOK_KW_TYPEDEF)) {
        if ((sc_peek(p).kind == SC_TOK_KW_STRUCT || sc_peek(p).kind == SC_TOK_KW_UNION) &&
            (sc_peek_at(p, 1).kind == SC_TOK_LBRACE ||
             (sc_peek_at(p, 1).kind == SC_TOK_IDENT && sc_peek_at(p, 2).kind == SC_TOK_LBRACE))) {
            if (!sc_reject_misplaced_attrs(p, &attrs, true, false, false, false)) return nullptr;
            bool is_union = (sc_advance(p).kind == SC_TOK_KW_UNION);
            ScSymId tag = SC_SYM_NONE;
            if (sc_peek(p).kind == SC_TOK_IDENT) {
                tag = sc_advance(p).sym;
            }
            if (sc_peek(p).kind == SC_TOK_LBRACE) {
                sc_advance(p);
                ScFieldDecl *fields = nullptr;
                size_t count = 0;
                size_t cap = 0;
                while (sc_peek(p).kind != SC_TOK_RBRACE && sc_peek(p).kind != SC_TOK_EOF) {
                    ScAttrInfo fattr = {};
                    if (!sc_parse_attributes(p, &fattr)) { free(fields); return nullptr; }
                    if (fattr.is_packed) {
                        sc_diag_error(p->diag, "SC0245", sc_peek(p).span, "[[sc::packed]] belongs on a record definition");
                        free(fields);
                        return nullptr;
                    }
                    if (!sc_reject_misplaced_attrs(p, &fattr, false, false, false, false)) { free(fields); return nullptr; }
                    ScSpan fstart = sc_peek(p).span;
                    ScSymId fname = SC_SYM_NONE;
                    ScAstType *fty = sc_parse_type_with_declarator(p, &fname);
                    if (fty == nullptr) { free(fields); return nullptr; }
                    ScExpr *bw = nullptr;
                    if (!is_union && sc_match(p, SC_TOK_COLON)) {
                        bw = sc_parse_assign(p);
                        if (bw == nullptr) { free(fields); return nullptr; }
                    }
                    if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after field")) { free(fields); return nullptr; }
                    if (count >= cap) {
                        void *buf = fields;
                        sc_parser_grow(&buf, &cap, sizeof(ScFieldDecl), 8);
                        fields = buf;
                    }
                    fields[count++] = (ScFieldDecl){ .name = fname, .type = fty, .span = fstart, .bit_width = bw };
                }
                if (!sc_expect(p, SC_TOK_RBRACE, "expected '}'")) { free(fields); return nullptr; }
                if (sc_peek(p).kind != SC_TOK_IDENT) {
                    sc_diag_error(p->diag, "SC0120", sc_peek(p).span, "expected typedef name");
                    free(fields);
                    return nullptr;
                }
                ScToken alias = sc_advance(p);
                if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after typedef")) { free(fields); return nullptr; }
                sc_register_typedef(p, alias.sym);
                ScDecl *d = sc_arena_alloc(p->arena, ScDecl);
                d->kind = SC_DECL_STRUCT;
                d->name = tag != SC_SYM_NONE ? tag : alias.sym;
                d->span = sc_span_merge(start, alias.span);
                d->record.is_union = is_union;
                d->record.is_cell = attrs.is_cell;
                d->record.is_packed = attrs.is_packed;
                d->record.tagged_by = attrs.tagged_by;
                d->record.field_count = count;
                d->record.drop_fn = attrs.drop_fn;
                d->record.drop_ptr_fn = attrs.drop_ptr_fn;
                if (count > 0) {
                    d->record.fields = sc_arena_alloc_array(p->arena, ScFieldDecl, count);
                    memcpy(d->record.fields, fields, count * sizeof(ScFieldDecl));
                }
                free(fields);
                return d;
            }
        }
        if (attrs.is_packed) {
            sc_diag_error(p->diag, "SC0245", start, "[[sc::packed]] belongs on a record definition");
            return nullptr;
        }
        if (!sc_reject_misplaced_attrs(p, &attrs, false, false, false, false)) return nullptr;
        ScSymId alias = SC_SYM_NONE;
        ScAstType *ty = sc_parse_type_with_declarator(p, &alias);
        if (ty == nullptr) return nullptr;
        if (alias == SC_SYM_NONE) {
            sc_diag_error(p->diag, "SC0120", sc_peek(p).span, "expected typedef name");
            return nullptr;
        }
        ScToken semi = sc_peek(p);
        if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after typedef")) return nullptr;
        sc_register_typedef(p, alias);
        ScDecl *d = sc_arena_alloc(p->arena, ScDecl);
        d->kind = SC_DECL_TYPEDEF;
        d->name = alias;
        d->span = sc_span_merge(start, semi.span);
        d->typedef_d.type = ty;
        return d;
    }

    /* Standalone struct/union definition or forward declaration. */
    if ((sc_peek(p).kind == SC_TOK_KW_STRUCT || sc_peek(p).kind == SC_TOK_KW_UNION) &&
        sc_peek_at(p, 1).kind == SC_TOK_IDENT &&
        (sc_peek_at(p, 2).kind == SC_TOK_LBRACE || sc_peek_at(p, 2).kind == SC_TOK_SEMI ||
         (sc_peek_at(p, 2).kind == SC_TOK_LT && sc_peek_at(p, 3).kind == SC_TOK_LIFETIME))) {
        bool is_union = (sc_advance(p).kind == SC_TOK_KW_UNION);
        return sc_parse_record_decl(p, is_union, start, &attrs);
    }

    if (attrs.is_packed) {
        sc_diag_error(p->diag, "SC0245", start, "[[sc::packed]] belongs on a record definition");
        return nullptr;
    }
    bool is_extern = false;
    bool is_static = false;
    bool is_atomic = false;
    bool is_thread_local = false;
    while (true) {
        if (sc_match(p, SC_TOK_KW_EXTERN))            is_extern = true;
        else if (sc_match(p, SC_TOK_KW_STATIC))       is_static = true;
        else if (sc_match(p, SC_TOK_KW_INLINE))       { /* accepted */ }
        else if (sc_match(p, SC_TOK_KW_ATOMIC))       is_atomic = true;
        else if (sc_match(p, SC_TOK_KW_THREAD_LOCAL)) is_thread_local = true;
        else if (sc_peek(p).kind == SC_TOK_LBRACKET2) {
            if (!sc_parse_attributes(p, &attrs)) return nullptr;
        }
        else break;
    }

    ScSymId name = SC_SYM_NONE;
    ScAstType *ret_or_var_ty = sc_parse_type_with_declarator(p, &name);
    if (ret_or_var_ty == nullptr) return nullptr;
    if (name == SC_SYM_NONE) {
        sc_diag_error(p->diag, "SC0121", sc_peek(p).span, "expected declaration name");
        return nullptr;
    }

    /* Function declaration or definition */
    if (sc_match(p, SC_TOK_LPAREN)) {
        if (!sc_reject_misplaced_attrs(p, &attrs, false, false, true, true)) return nullptr;
        if (is_atomic || is_thread_local) {
            sc_diag_error(p->diag, "SC0110", start,
                          "_Atomic and thread_local are not valid on function declarations");
            return nullptr;
        }
        ScParam *params = nullptr;
        size_t count = 0;
        size_t cap = 0;
        bool is_variadic = false;

        if (sc_peek(p).kind == SC_TOK_KW_VOID && sc_peek_at(p, 1).kind == SC_TOK_RPAREN) {
            sc_advance(p);
        } else {
            while (sc_peek(p).kind != SC_TOK_RPAREN && sc_peek(p).kind != SC_TOK_EOF) {
                if (sc_match(p, SC_TOK_ELLIPSIS)) {
                    is_variadic = true;
                    break;
                }
                ScSpan pstart = sc_peek(p).span;
                ScSymId pname = SC_SYM_NONE;
                ScAstType *pty = sc_parse_type_with_declarator(p, &pname);
                if (pty == nullptr) { free(params); return nullptr; }
                if (count >= cap) {
                    void *buf = params;
                    sc_parser_grow(&buf, &cap, sizeof(ScParam), 4);
                    params = buf;
                }
                params[count++] = (ScParam){
                    .name = pname,
                    .type = pty,
                    .span = pstart,
                };
                if (!sc_match(p, SC_TOK_COMMA)) break;
                if (!sc_refuse_trailing_comma(p, "SC0112", "expected a parameter after ','")) { free(params); return nullptr; }
            }
        }
        ScToken rp = sc_peek(p);
        if (!sc_expect(p, SC_TOK_RPAREN, "expected ')' after parameter list")) {
            free(params);
            return nullptr;
        }

        ScStmt *body = nullptr;
        ScSpan end_span = rp.span;
        if (sc_peek(p).kind == SC_TOK_LBRACE) {
            body = sc_parse_block(p);
            if (body == nullptr) { free(params); return nullptr; }
            end_span = body->span;
        } else {
            ScToken semi = sc_peek(p);
            if (!sc_expect(p, SC_TOK_SEMI, "expected ';' or '{' after function signature")) {
                free(params);
                return nullptr;
            }
            end_span = semi.span;
        }

        if (attrs.is_filc_extern) {
            if (body != nullptr) {
                sc_diag_error(p->diag, "SC0110", attrs.filc_extern_span,
                              "[[sc::filc_extern]] is only valid on a bodyless function declaration");
                free(params);
                return nullptr;
            }
            if (is_static) {
                sc_diag_error(p->diag, "SC0110", attrs.filc_extern_span,
                              "[[sc::filc_extern]] function declaration cannot be static");
                free(params);
                return nullptr;
            }
        }

        ScDecl *d = sc_arena_alloc(p->arena, ScDecl);
        d->kind = SC_DECL_FUNC;
        d->name = name;
        d->span = sc_span_merge(start, end_span);
        d->func.ret_type = ret_or_var_ty;
        d->func.param_count = count;
        d->func.body = body;
        d->func.is_extern = is_extern;
        d->func.is_filc_extern = attrs.is_filc_extern;
        d->func.is_static = is_static;
        d->func.is_variadic = is_variadic;
        d->func.requires_lock_count = attrs.requires_lock_count;
        for (uint8_t li = 0; li < attrs.requires_lock_count; ++li) {
            d->func.requires_locks[li] = attrs.requires_locks[li];
        }
        if (count > 0) {
            d->func.params = sc_arena_alloc_array(p->arena, ScParam, count);
            memcpy(d->func.params, params, count * sizeof(ScParam));
        }
        free(params);
        return d;
    }

    /* Global variable declaration */
    if (!sc_reject_misplaced_attrs(p, &attrs, false, true, false, false)) return nullptr;
    ScExpr *init = nullptr;
    if (sc_match(p, SC_TOK_EQ)) {
        init = sc_parse_assign(p);
        if (init == nullptr) return nullptr;
    }
    ScToken semi = sc_peek(p);
    if (!sc_expect(p, SC_TOK_SEMI, "expected ';' after global declaration")) return nullptr;

    ScDecl *d = sc_arena_alloc(p->arena, ScDecl);
    d->kind = SC_DECL_GLOBAL;
    d->name = name;
    d->span = sc_span_merge(start, semi.span);
    d->global.type = ret_or_var_ty;
    d->global.init = init;
    d->global.is_const = ret_or_var_ty->is_const;
    d->global.is_static = is_static;
    d->global.is_atomic = is_atomic;
    d->global.is_thread_local = is_thread_local;
    d->global.guarded_by = attrs.guarded_by;
    return d;
}

/* SC0240: the compiler declares hidden names of its own (`_sc_new`, `_sc_old`,
 * drop glue, the runtime header's macro locals) beside the user's, so a user
 * name in that prefix could be shadowed by one or shadow it. The check runs on
 * the preprocessed tokens and reports each name once, at its first appearance.
 * Reject the retired __unsafe keyword here as well, including macro expansions. */
static void sc_check_source_tokens(ScInterner *intern, ScDiagEngine *diag, const ScTokenVec *tokens) {
    ScSymId *seen = nullptr;
    size_t seen_count = 0;
    for (size_t i = 0; i < tokens->len; ++i) {
        const ScToken *t = &tokens->data[i];
        if (t->kind == SC_TOK_KW_UNSAFE) {
            sc_diag_error(diag, "SC0241", t->span, "__unsafe is disabled; use checked operations");
            sc_diag_suggest_edit(diag, t->span, "Remove the retired __unsafe keyword", "");
            continue;
        }
        if (t->kind != SC_TOK_IDENT) continue;
        const char *name = sc_intern_str(intern, t->sym);
        if (strncmp(name, "_sc_", 4) != 0) continue;
        bool reported = false;
        for (size_t k = 0; k < seen_count && !reported; ++k) reported = seen[k] == t->sym;
        if (reported) continue;
        ScSymId *grown = realloc(seen, (seen_count + 1) * sizeof(*seen));
        if (grown == nullptr) abort();
        seen = grown;
        seen[seen_count++] = t->sym;
        char msg[256];
        snprintf(msg, sizeof msg, "`%s` is in the `_sc_` prefix the compiler reserves for its hidden names; rename it",
                 name);
        sc_diag_error(diag, "SC0240", t->span, msg);
    }
    free(seen);
}

bool sc_parse(ScArena *arena,
              ScInterner *intern,
              ScDiagEngine *diag,
              const ScTokenVec *tokens,
              ScTranslationUnit *out_tu) {
    out_tu->decls = nullptr;
    out_tu->decl_count = 0;
    if (tokens == nullptr || tokens->data == nullptr || tokens->len == 0 ||
        tokens->data[tokens->len - 1].kind != SC_TOK_EOF) {
        sc_diag_error(diag, "SC0110", (ScSpan){},
                      "malformed token stream: missing end-of-file sentinel");
        return false;
    }

    sc_check_source_tokens(intern, diag, tokens);
    if (sc_diag_has_errors(diag)) return false;

    ScParser p = {
        .arena = arena,
        .intern = intern,
        .diag = diag,
        .toks = tokens->data,
        .len = tokens->len,
        .pos = 0,
    };

    ScDecl **decls = nullptr;
    size_t count = 0;
    size_t cap = 0;
    bool ok = true;

    while (sc_peek(&p).kind != SC_TOK_EOF) {
        size_t start = p.pos;
        ScDecl *d = sc_parse_top_decl(&p);
        if (d == nullptr || diag->recursion_limit_exceeded || p.pos <= start) {
            if (d != nullptr && !diag->recursion_limit_exceeded && p.pos <= start) {
                sc_diag_error(diag, "SC0110", sc_peek(&p).span, "parser failed to advance token cursor");
            }
            ok = false;
            break;
        }
        if (d->kind == SC_DECL_STRUCT || d->kind == SC_DECL_ENUM) {
            size_t length = p.pos - start;
            ScToken *definition = sc_arena_alloc_array(arena, ScToken, length);
            memcpy(definition, p.toks + start, length * sizeof(*definition));
            d->tag_tokens = definition;
            d->tag_token_count = length;
            d->tag_input = p.toks[p.len - 1].span.file_id;
        }
        if (count >= cap) {
            void *buf = decls;
            sc_parser_grow(&buf, &cap, sizeof(ScDecl *), 16);
            decls = buf;
        }
        decls[count++] = d;
    }

    if (ok && !sc_diag_has_errors(diag)) {
        if (p.local_tag_count > SIZE_MAX - count) abort();
        out_tu->decl_count = count + p.local_tag_count;
        if (out_tu->decl_count > 0) {
            out_tu->decls = sc_arena_alloc_array(arena, ScDecl *, out_tu->decl_count);
            size_t index = p.local_tag_count;
            for (const ScLocalTag *tag = p.all_local_tags; tag != nullptr; tag = tag->all) {
                out_tu->decls[--index] = tag->decl;
            }
            if (count > 0) memcpy(out_tu->decls + p.local_tag_count, decls, count * sizeof(ScDecl *));
        }
    }

    free(decls);
    free(p.typedefs);
    return ok && !sc_diag_has_errors(diag);
}
