#define _POSIX_C_SOURCE 200809L
#include "codegen/emit_c23.h"
#include "sema/ast_query.h"
#include "sema/checks.h"
#include "sema/ctype.h"
#include "sema/exits.h"
#include "sema/layout.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct ScSliceTypeReg {
    char name[128];
    const ScType *elem;
    bool is_const_elem;
    bool is_volatile_elem;
    size_t records_before; /* sc_type_records_before(elem) */
} ScSliceTypeReg;

typedef struct ScThreadSpawnSite {
    const ScExpr *call;
    const ScType *fn_type;
    bool is_scoped;
    size_t id;
    uint32_t owner;
} ScThreadSpawnSite;

static const char sc_hidden_visibility[] = "[[gnu::visibility(\"hidden\")]] ";
static const char sc_default_visibility[] = "[[gnu::visibility(\"default\")]] ";

/* Indexed by emitted symbol, independently of the synthetic declaration's
 * linkage and tu_id. Temporary cleanup belongs to the function using it. */
typedef struct ScSplitSymbol {
    const ScDecl *decl;
    uint32_t owner;
    bool generated;
    bool shared;
    const char *temporary_name;
    const char *forward;
} ScSplitSymbol;

typedef struct ScSplitLiteral {
    uint32_t owner;
    bool shared;
    const char *name;
} ScSplitLiteral;

typedef struct ScDropAlias {
    const ScSplitSymbol *symbol;
    struct ScDropAlias *next;
} ScDropAlias;

typedef struct ScSplitPlan {
    ScSplitSymbol *symbols;
    ScSplitLiteral *literals;
    const bool *selected;
    const ScTranslationUnit *tu;
    size_t *temporary_counts;
    ScDropAlias **aliases;
    size_t next_literal, next_spawn;
} ScSplitPlan;

typedef struct ScEmitter {
    const ScInterner *intern;
    const ScSemaContext *sema;
    const ScEmitOptions *opts;
    FILE *out;
    int indent;
    bool lvalue_ctx; /* M5c: emitting an assignment target or ++/-- operand */
    bool library; /* opts->library */
    bool static_init;
    ScSplitPlan *split;
    uint32_t owner;
    bool internal_types;
    bool unsequenced; /* C leaves this expression unsequenced with a sibling's */
    const ScType *return_type;
    const ScDecl *flag_params; /* ADR 0004: its flagged parameters get their drop flags at the body's top */

    ScSliceTypeReg *slices;
    size_t slice_count;
    size_t slice_cap;

    ScThreadSpawnSite *spawns;
    size_t spawn_count;
    size_t spawn_cap;

    ScSymId *bytes;
    size_t bytes_count;
    size_t bytes_cap;
} ScEmitter;

/* INT64_MIN as an expression, since C has no literal for it. */
static const char C_INT64_MIN[] = "(-9223372036854775807LL - 1)";

static void sc_indent(ScEmitter *em) {
    for (int i = 0; i < em->indent; ++i) {
        fputs("    ", em->out);
    }
}

static const char *sc_prim_c_name(ScPrimKind pk) {
    switch (pk) {
        case SC_PRIM_VOID:  return "void";
        case SC_PRIM_BOOL:  return "bool";
        case SC_PRIM_CHAR:  return "char";
        case SC_PRIM_I8:    return "int8_t";
        case SC_PRIM_U8:    return "uint8_t";
        case SC_PRIM_I16:   return "int16_t";
        case SC_PRIM_U16:   return "uint16_t";
        case SC_PRIM_I32:    return "int32_t";
        case SC_PRIM_U32:    return "uint32_t";
        case SC_PRIM_LONG:   return "long";
        case SC_PRIM_ULONG:  return "unsigned long";
        case SC_PRIM_LLONG:  return "long long";
        case SC_PRIM_ULLONG: return "unsigned long long";
        case SC_PRIM_I64:    return "int64_t";
        case SC_PRIM_U64:   return "uint64_t";
        case SC_PRIM_ISIZE: return "ssize_t";
        case SC_PRIM_USIZE: return "size_t";
        case SC_PRIM_F32:   return "float";
        case SC_PRIM_F64:   return "double";
    }
    return "int";
}

/* A C identifier under construction. One too long for `text` ends in a hash of all of it. */
typedef struct ScNameWriter {
    char *text;
    size_t cap;
    size_t len;
    uint64_t hash;
    bool in_function; /* Several names follow each other, so tags are written after their length. */
} ScNameWriter;

static void sc_name_append(ScNameWriter *w, const char *part);

static void sc_name_append_tag(ScNameWriter *w, const char *kind, const char *tag) {
    sc_name_append(w, kind);
    if (w->in_function) {
        char length[32];
        snprintf(length, sizeof length, "%zu_", strlen(tag));
        sc_name_append(w, length);
    }
    sc_name_append(w, tag);
}

static void sc_name_append(ScNameWriter *w, const char *part) {
    for (; *part != '\0'; ++part) {
        char c = *part == ' ' ? '_' : *part; /* As in `unsigned long`. */
        w->hash = (w->hash ^ (unsigned char)c) * 0x100000001b3U;
        if (w->len < w->cap) w->text[w->len] = c;
        ++w->len;
    }
}

static void sc_name_finish(ScNameWriter *w) {
    static constexpr size_t TAIL = sizeof "_0123456789abcdef";
    if (w->len < w->cap) w->text[w->len] = '\0';
    else snprintf(w->text + w->cap - TAIL, TAIL, "_%016llx", (unsigned long long)w->hash);
}

static const char *sc_qualifier_part(bool is_const, bool is_volatile) {
    if (is_const) return is_volatile ? "cv_" : "c_";
    return is_volatile ? "v_" : "";
}

/* Appends a name that only this C type has, as sc_emit_type writes it: tags keep
 * their case and their kind. Returns false for nullptr_t and what contains it. */
static bool sc_append_type_name(ScNameWriter *w, const ScInterner *intern, const ScType *ty) {
    switch (ty->kind) {
        case SC_TY_PRIM:
            sc_name_append(w, sc_prim_c_name(ty->prim));
            return true;
        case SC_TY_STRUCT:
            sc_name_append_tag(w, "struct_", sc_intern_str(intern, ty->record->name));
            return true;
        case SC_TY_ENUM:
            sc_name_append_tag(w, "enum_", sc_intern_str(intern, ty->enum_info->name));
            return true;
        case SC_TY_BITINT: {
            char bits[32];
            snprintf(bits, sizeof bits, "%sbitint_%u", ty->bitint.is_unsigned ? "u" : "", ty->bitint.bits);
            sc_name_append(w, bits);
            return true;
        }
        case SC_TY_PTR:
            sc_name_append(w, "ptr_");
            /* A const slice is written without its const, and names its own elements' qualifiers. */
            if (ty->ptr.inner->kind != SC_TY_SLICE) {
                sc_name_append(w, sc_qualifier_part(ty->ptr.inner->is_const, ty->ptr.inner->is_volatile));
            }
            return sc_append_type_name(w, intern, ty->ptr.inner);
        case SC_TY_SLICE:
            sc_name_append(w, "slice_");
            sc_name_append(w, sc_qualifier_part(ty->slice.is_const_elem, ty->is_volatile));
            return sc_append_type_name(w, intern, ty->slice.elem);
        case SC_TY_ARRAY: {
            char bound[32];
            snprintf(bound, sizeof bound, "array%llu_", (unsigned long long)ty->array.len);
            sc_name_append(w, bound);
            return sc_append_type_name(w, intern, ty->array.elem);
        }
        case SC_TY_FUNC: {
            char count[32];
            snprintf(count, sizeof count, "fn%zu", ty->func.param_count);
            sc_name_append(w, count);
            bool nested = w->in_function;
            w->in_function = true;
            /* Qualifiers of the result and the parameters themselves are not part of the type. */
            for (size_t i = 0; i <= ty->func.param_count; ++i) {
                sc_name_append(w, "__");
                const ScType *part = i == 0 ? ty->func.ret : ty->func.params[i - 1];
                if (!sc_append_type_name(w, intern, part)) return false;
            }
            w->in_function = nested;
            return true;
        }
        default:
            return false;
    }
}

/* `sc_slice_<element>`, with `c_`, `v_` or `cv_` before a const or volatile
 * element. Elements without a name of their own share `any`. */
static void sc_format_slice_name(const ScInterner *intern, const ScType *sl, char *buf, size_t cap) {
    const char *quals = sc_qualifier_part(sl->slice.is_const_elem, sl->is_volatile);
    ScNameWriter w = { .text = buf, .cap = cap, .hash = 0xcbf29ce484222325U };
    sc_name_append(&w, "sc_slice_");
    sc_name_append(&w, quals);
    if (sc_append_type_name(&w, intern, sl->slice.elem)) sc_name_finish(&w);
    else snprintf(buf, cap, "sc_slice_%sany", quals);
}

/* How many of the unit's records must be defined before C accepts `ty` as the
 * target of a pointer: an array needs its elements complete at any depth. */
static size_t sc_type_records_before(const ScEmitter *em, const ScType *ty) {
    if (ty == nullptr) return 0;
    switch (ty->kind) {
        case SC_TY_PTR: return sc_type_records_before(em, ty->ptr.inner);
        case SC_TY_SLICE: return sc_type_records_before(em, ty->slice.elem);
        case SC_TY_ARRAY:
            if (ty->array.elem->kind != SC_TY_STRUCT) return sc_type_records_before(em, ty->array.elem);
            for (size_t i = 0; i < em->sema->struct_count; ++i) {
                if (em->sema->structs[i] == ty->array.elem->record) return i + 1;
            }
            return 0;
        case SC_TY_FUNC: {
            size_t last = sc_type_records_before(em, ty->func.ret);
            for (size_t i = 0; i < ty->func.param_count; ++i) {
                size_t records = sc_type_records_before(em, ty->func.params[i]);
                if (records > last) last = records;
            }
            return last;
        }
        default: return 0;
    }
}

static void sc_register_slice(ScEmitter *em, const ScType *sl) {
    while (sl != nullptr && (sl->kind == SC_TY_PTR || sl->kind == SC_TY_ARRAY)) {
        sl = sl->kind == SC_TY_PTR ? sl->ptr.inner : sl->array.elem;
    }
    if (sl != nullptr && sl->kind == SC_TY_FUNC) {
        sc_register_slice(em, sl->func.ret);
        for (size_t i = 0; i < sl->func.param_count; ++i) sc_register_slice(em, sl->func.params[i]);
        return;
    }
    if (sl == nullptr || sl->kind != SC_TY_SLICE) return;
    sc_register_slice(em, sl->slice.elem); /* A slice in it is defined first. */
    char sname[128] = {};
    sc_format_slice_name(em->intern, sl, sname, sizeof(sname));
    for (size_t i = 0; i < em->slice_count; ++i) {
        if (strcmp(em->slices[i].name, sname) == 0) {
            return;
        }
    }
    if (em->slice_count >= em->slice_cap) {
        size_t nc = em->slice_cap == 0 ? 8 : em->slice_cap * 2;
        ScSliceTypeReg *ns = realloc(em->slices, nc * sizeof(ScSliceTypeReg));
        if (ns == nullptr) abort();
        em->slices = ns;
        em->slice_cap = nc;
    }
    ScSliceTypeReg reg = { .elem = sl->slice.elem, .is_const_elem = sl->slice.is_const_elem,
                           .is_volatile_elem = sl->is_volatile,
                           .records_before = sc_type_records_before(em, sl->slice.elem) };
    strncpy(reg.name, sname, sizeof(reg.name) - 1);
    em->slices[em->slice_count++] = reg;
}

/* String literals used as byte slices are emitted as file-scope arrays named
 * by their position here, one per distinct content, in order of first use. */
static size_t sc_bytes_index(const ScEmitter *em, ScSymId text) {
    size_t i = 0;
    while (i < em->bytes_count && em->bytes[i] != text) ++i;
    return i;
}

static char *sc_split_id(ScArena *arena, const char *prefix, const char *module) {
    static const char digits[] = "0123456789abcdef";
    size_t n = strlen(prefix);
    char *name = sc_arena_alloc_array(arena, char, n + 2 * strlen(module) + 1);
    memcpy(name, prefix, n);
    for (const unsigned char *p = (const unsigned char *)module; *p; ++p) {
        name[n++] = digits[*p >> 4];
        name[n++] = digits[*p & 15];
    }
    return name;
}

static void sc_register_bytes(ScEmitter *em, ScSymId text) {
    bool seen = sc_bytes_index(em, text) < em->bytes_count;
    if (em->split) {
        ScSplitLiteral *literal = &em->split->literals[text];
        if (!seen) {
            char prefix[48];
            snprintf(prefix, sizeof prefix, "_sc_bytes_%zu_", em->split->next_literal++);
            literal->owner = em->owner;
            literal->name = sc_split_id(em->sema->arena, prefix, em->split->tu->module_ids[em->owner]);
        } else if (literal->owner != em->owner) literal->shared = true;
    }
    if (seen) return;
    if (em->bytes_count >= em->bytes_cap) {
        size_t cap = em->bytes_cap == 0 ? 8 : em->bytes_cap * 2;
        ScSymId *grown = realloc(em->bytes, cap * sizeof(ScSymId));
        if (grown == nullptr) abort();
        em->bytes = grown;
        em->bytes_cap = cap;
    }
    em->bytes[em->bytes_count++] = text;
}

static void sc_emit_bytes_arrays(ScEmitter *em) {
    for (size_t i = 0; i < em->bytes_count; ++i) {
        const char *text = sc_intern_str(em->intern, em->bytes[i]);
        size_t len = sc_intern_len(em->intern, em->bytes[i]);
        /* C has no empty array. One unused byte keeps the slice's pointer valid. */
        if (em->split) {
            const ScSplitLiteral *literal = &em->split->literals[em->bytes[i]];
            if (literal->owner != em->owner) continue;
            fprintf(em->out, "%sconst uint8_t %s[%zu] = { ", literal->shared ? sc_hidden_visibility : "[[maybe_unused]] static ",
                    literal->name, len > 0 ? len : 1);
        } else {
            fprintf(em->out, "[[maybe_unused]] static const uint8_t _sc_bytes_%zu[%zu] = { ", i, len > 0 ? len : 1);
        }
        if (len == 0) fputs("0", em->out);
        for (size_t b = 0; b < len; ++b) fprintf(em->out, "%s0x%02x", b > 0 ? ", " : "", (unsigned)(uint8_t)text[b]);
        fputs(" };\n", em->out);
    }
    if (!em->split && em->bytes_count > 0) fputc('\n', em->out);
}

static void sc_emit_bytes_slice(ScEmitter *em, const ScExpr *e) {
    size_t index = sc_bytes_index(em, e->str_sym);
    if (index == em->bytes_count) abort(); /* sc_collect_unit visits every emitted expression. */
    char name[128];
    sc_format_slice_name(em->intern, e->ty, name, sizeof(name));
    if (em->split) {
        fprintf(em->out, "((%s){ .ptr = %s, .len = %zu })", name, em->split->literals[e->str_sym].name,
                sc_intern_len(em->intern, e->str_sym));
    } else {
        fprintf(em->out, "((%s){ .ptr = _sc_bytes_%zu, .len = %zu })", name, index, sc_intern_len(em->intern, e->str_sym));
    }
}

static void sc_collect_slices_expr(ScEmitter *em, const ScExpr *e) {
    if (e == nullptr) return;
    if (e->ty != nullptr && e->ty->kind == SC_TY_SLICE) {
        sc_register_slice(em, e->ty);
        if (e->kind == SC_EXPR_STR) sc_register_bytes(em, e->str_sym);
    }
    if (e->kind == SC_EXPR_TYPE_QUERY && !e->type_query.alignment) sc_register_slice(em, e->type_query.resolved_type);
    if (e->kind == SC_EXPR_SIZEOF_EXPR) sc_collect_slices_expr(em, e->sizeof_expr.expr); /* The C23 has it too. */
    for (size_t i = 0; i < sc_operand_count(e); ++i) sc_collect_slices_expr(em, sc_operand(e, i));
}

static void sc_collect_slices_stmt(ScEmitter *em, const ScStmt *s) {
    if (s == nullptr) return;
    if (s->kind == SC_STMT_VAR) sc_register_slice(em, s->var.resolved_type);
    if (s->kind == SC_STMT_EXPR && sc_overwrite_body(s) != nullptr) {
        sc_collect_slices_stmt(em, sc_overwrite_body(s));
        return;
    }
    ScStmtParts parts = { .stmt = s };
    for (ScStmtPart part; sc_next_part(&parts, &part);) {
        sc_collect_slices_expr(em, part.expr);
        sc_collect_slices_stmt(em, part.stmt);
    }
}

typedef struct ScRestrictRec {
    const ScStructInfo *record;
    const struct ScRestrictRec *parent;
} ScRestrictRec;

/* Q4 & Q7: Never emit `restrict` on interior-mutable ([[sc::cell]]) types,
 * `void *` (which erases pointee type and Cell provenance), or any composite
 * type containing them. Fail closed on nullptr. */
static bool sc_type_blocks_restrict(const ScType *ty, const ScRestrictRec *records) {
    if (ty == nullptr) return true;
    switch (ty->kind) {
        case SC_TY_PRIM:
            return ty->prim == SC_PRIM_VOID;
        case SC_TY_STRUCT: {
            if (ty->record == nullptr || ty->record->is_interior_mutable || ty->record->is_runtime_builtin) return true;
            for (const ScRestrictRec *r = records; r != nullptr; r = r->parent) {
                if (r->record == ty->record) return false;
            }
            ScRestrictRec cur = { .record = ty->record, .parent = records };
            for (size_t i = 0; i < ty->record->field_count; ++i) {
                if (sc_type_blocks_restrict(ty->record->fields[i].type, &cur)) return true;
            }
            return false;
        }
        case SC_TY_ARRAY:
            return sc_type_blocks_restrict(ty->array.elem, records);
        case SC_TY_SLICE:
            return sc_type_blocks_restrict(ty->slice.elem, records);
        case SC_TY_PTR:
            return sc_type_blocks_restrict(ty->ptr.inner, records);
        default:
            return false;
    }
}

static void sc_emit_type(ScEmitter *em, const ScType *ty, const char *decl_name, bool allow_restrict);

/* Writes `ty` so that a `*`, a name or a parameter list can follow it. C puts
 * the bounds of an array and the parameters of a function pointer after the
 * name, so those need typeof(). */
static void sc_emit_base_type(ScEmitter *em, const ScType *ty) {
    bool wrapped = ty != nullptr && (ty->kind == SC_TY_ARRAY ||
                                     (ty->kind == SC_TY_PTR && ty->ptr.inner != nullptr && ty->ptr.inner->kind == SC_TY_FUNC));
    if (wrapped) fputs("typeof(", em->out);
    sc_emit_type(em, ty, nullptr, false);
    if (wrapped) fputc(')', em->out);
}

/* C ignores the qualifiers of a returned value and filcc warns about them. */
static void sc_emit_return_type(ScEmitter *em, const ScType *ty, const char *name) {
    ScType plain = *ty;
    plain.is_const = false;
    if (ty->kind != SC_TY_SLICE) plain.is_volatile = false; /* A slice's describes its elements. */
    if (ty->kind == SC_TY_PTR && ty->ptr.inner->kind != SC_TY_FUNC) {
        sc_emit_type(em, &plain, name, false);
    } else {
        sc_emit_base_type(em, &plain);
        if (name != nullptr) fprintf(em->out, " %s", name);
    }
}

static void sc_emit_quals(ScEmitter *em, const ScType *ty) {
    if (ty->is_const) fputs("const ", em->out);
    if (ty->is_volatile) fputs("volatile ", em->out);
}

static void sc_emit_type(ScEmitter *em, const ScType *ty, const char *decl_name, bool allow_restrict) {
    if (ty == nullptr) {
        fputs("int", em->out);
        if (decl_name != nullptr && decl_name[0] != '\0') fprintf(em->out, " %s", decl_name);
        return;
    }
    /* A destructor may write to the object it drops, so C must not see it as
     * const. The checker has already refused any other write. */
    ScType object = *ty;
    if (decl_name != nullptr && ty->is_const && sc_type_needs_drop(ty)) {
        object.is_const = false;
        ty = &object;
    }
    switch (ty->kind) {
        case SC_TY_PRIM:
            sc_emit_quals(em, ty);
            fputs(sc_prim_c_name(ty->prim), em->out);
            if (decl_name != nullptr && decl_name[0] != '\0') fprintf(em->out, " %s", decl_name);
            break;
        case SC_TY_STRUCT:
            sc_emit_quals(em, ty);
            fprintf(em->out, "%s %s", ty->record->is_union ? "union" : "struct",
                    sc_intern_str(em->intern, ty->record->name));
            if (decl_name != nullptr && decl_name[0] != '\0') fprintf(em->out, " %s", decl_name);
            break;
        case SC_TY_ENUM:
            sc_emit_quals(em, ty);
            fprintf(em->out, "enum %s", sc_intern_str(em->intern, ty->enum_info->name));
            if (decl_name != nullptr && decl_name[0] != '\0') fprintf(em->out, " %s", decl_name);
            break;
        case SC_TY_PTR: {
            if (ty->ptr.inner != nullptr && ty->ptr.inner->kind == SC_TY_FUNC) {
                const ScType *ft = ty->ptr.inner;
                sc_emit_return_type(em, ft->func.ret, nullptr);
                fputs(" (*", em->out);
                sc_emit_quals(em, ty);
                if (decl_name != nullptr && decl_name[0] != '\0') fputs(decl_name, em->out);
                fputs(")(", em->out);
                if (ft->func.param_count == 0) {
                    fputs("void", em->out);
                } else {
                    for (size_t pi = 0; pi < ft->func.param_count; ++pi) {
                        if (pi > 0) fputs(", ", em->out);
                        sc_emit_type(em, ft->func.params[pi], nullptr, false);
                    }
                }
                fputc(')', em->out);
                break;
            }
            sc_emit_base_type(em, ty->ptr.inner);
            fputs(" *", em->out);
            /* Q4 & Q7: emit restrict on exclusive mutable borrows, NEVER on
             * interior-mutable types, void *, or structs containing void * */
            bool is_excl_mut_borrow =
                allow_restrict && !ty->ptr.is_owned && !ty->ptr.inner->is_const &&
                !sc_type_blocks_restrict(ty->ptr.inner, nullptr);
            if (is_excl_mut_borrow) {
                fputs("restrict ", em->out);
            }
            sc_emit_quals(em, ty);
            if (decl_name != nullptr && decl_name[0] != '\0') {
                fputs(decl_name, em->out);
            }
            break;
        }
        case SC_TY_ARRAY: {
            const ScType *element = ty;
            while (element != nullptr && element->kind == SC_TY_ARRAY) element = element->array.elem;
            sc_emit_base_type(em, element);
            if (decl_name != nullptr && decl_name[0] != '\0') fprintf(em->out, " %s", decl_name);
            for (const ScType *array = ty; array != nullptr && array->kind == SC_TY_ARRAY; array = array->array.elem) {
                fprintf(em->out, "[%llu]", (unsigned long long)array->array.len);
            }
            break;
        }
        case SC_TY_SLICE: {
            char sname[128] = {};
            sc_format_slice_name(em->intern, ty, sname, sizeof(sname));
            fputs(sname, em->out);
            if (decl_name != nullptr && decl_name[0] != '\0') fprintf(em->out, " %s", decl_name);
            break;
        }
        case SC_TY_BITINT:
            sc_emit_quals(em, ty);
            if (ty->bitint.is_unsigned) fputs("unsigned ", em->out);
            fprintf(em->out, "_BitInt(%u)", ty->bitint.bits);
            if (decl_name != nullptr && decl_name[0] != '\0') fprintf(em->out, " %s", decl_name);
            break;
        default:
            fputs("void", em->out);
            if (decl_name != nullptr && decl_name[0] != '\0') fprintf(em->out, " %s", decl_name);
            break;
    }
}

/* Observe actual references, including partial moves and exit plans, while
 * rendering. Only a resolved checked private destructor needs a bridge. */
static const char *sc_split_reference(ScEmitter *em, ScSymId id) {
    const char *name = sc_intern_str(em->intern, id);
    ScSplitSymbol *sym = &em->split->symbols[id];
    if (!sym->decl) return name;
    if (sym->owner == UINT32_MAX) {
        sym->owner = em->owner;
        /* The checker's program-wide ordinal is not a stable private name
         * when a preceding module gains an unrelated temporary. */
        char local[48];
        snprintf(local, sizeof local, "_sc_drop_temporary_%zu", em->split->temporary_counts[em->owner]++);
        sym->temporary_name = sc_arena_strdup(em->sema->arena, local);
    }
    if (sym->temporary_name) return sym->temporary_name;
    if (sym->owner == em->owner) return name;
    sym->shared = true;
    if (sym->generated) return name;
    if (!sym->forward) {
        size_t n = sizeof "_sc_forward_" + strlen(name);
        char *forward = sc_arena_alloc_array(em->sema->arena, char, n);
        snprintf(forward, n, "_sc_forward_%s", name);
        sym->forward = forward;
    }
    return sym->forward;
}

/* A short drop is not a call expression. Keep the checked exit plan and
 * its lowering intact. Import its mangled private name only in TUs that
 * need it. Canonical mangling already rejects source identifier collisions. */
static void sc_split_import_drops(ScEmitter *em, const ScExitPlan *exit) {
    for (uint32_t i = 0; i < exit->count; ++i) {
        const ScExitAction *action = &exit->actions[i];
        if (action->kind != SC_EXIT_DROP) continue;
        ScDropPlan drop = sc_exit_drop_plan(action);
        if (drop.destructor == SC_SYM_NONE) continue;
        ScSplitSymbol *sym = &em->split->symbols[drop.destructor];
        if (!sym->decl || sym->owner == em->owner) continue;
        ScDropAlias **list = &em->split->aliases[em->owner];
        ScDropAlias *entry = *list;
        while (entry && entry->symbol != sym) entry = entry->next;
        if (entry) continue;
        (void)sc_split_reference(em, drop.destructor);
        entry = sc_arena_alloc(em->sema->arena, ScDropAlias);
        *entry = (ScDropAlias){ sym, *list };
        *list = entry;
    }
}

static void sc_emit_short_drop(ScEmitter *em, ScSymId name, const ScDropPlan *drop) {
    if (drop->short_drop == SC_SHORT_DROP_NONE) return;
    const char *nm = sc_intern_str(em->intern, name);
    sc_indent(em);
    switch (drop->short_drop) {
        case SC_SHORT_DROP_NONE: break;
        case SC_SHORT_DROP_HANDLE:
            fprintf(em->out, "if (%s != nullptr) { %s(%s); %s = nullptr; }\n",
                    nm, sc_intern_str(em->intern, drop->destructor), nm, nm);
            break;
        case SC_SHORT_DROP_POINTER_VALUE:
            fprintf(em->out, "if (%s != nullptr) { %s(%s); SC_FREE_SIZED(%s, sizeof(*%s)); %s = nullptr; }\n",
                    nm, sc_intern_str(em->intern, drop->destructor), nm, nm, nm, nm);
            break;
        case SC_SHORT_DROP_POINTER_FREE:
            fprintf(em->out, "if (%s != nullptr) { free(%s); %s = nullptr; }\n", nm, nm, nm);
            break;
        case SC_SHORT_DROP_POINTER_SIZED:
            fprintf(em->out, "if (%s != nullptr) { SC_FREE_SIZED(%s, sizeof(*%s)); %s = nullptr; }\n",
                    nm, nm, nm, nm);
            break;
        case SC_SHORT_DROP_SLICE:
            fprintf(em->out, "if (%s.ptr != nullptr) { free(%s.ptr); %s.ptr = nullptr; }\n", nm, nm, nm);
            break;
        case SC_SHORT_DROP_RECORD_VALUE:
            fprintf(em->out, "%s(&%s);\n", sc_intern_str(em->intern, drop->destructor), nm);
            break;
    }
}

static void sc_emit_stmt(ScEmitter *em, const ScStmt *s);

/* ADR 0004: a flagged variable's drop flag, `_sc_live_<name>`, declared beside
 * it: true when it starts out holding a value. */
static void sc_emit_drop_flag_decl(ScEmitter *em, ScSymId name, bool live, bool is_static) {
    sc_indent(em);
    fprintf(em->out, "%sbool _sc_live_%s = %s;\n", is_static ? "static " : "",
            sc_intern_str(em->intern, name), live ? "true" : "false");
}

static void sc_emit_exit(ScEmitter *em, const ScExitPlan *plan);

/* A jump statement: its cleanup, then `jump`, braced so it stays one
 * statement under an unbraced `if`. */
static void sc_emit_jump(ScEmitter *em, const ScStmt *s, const char *jump) {
    sc_indent(em);
    if (s->exit.count == 0) {
        fputs(jump, em->out);
        return;
    }
    fputs("{\n", em->out);
    em->indent++;
    sc_emit_exit(em, &s->exit);
    sc_indent(em);
    fputs(jump, em->out);
    em->indent--;
    sc_indent(em);
    fputs("}\n", em->out);
}

/* Lower an exit plan (sema/exits.h). */
static void sc_emit_exit(ScEmitter *em, const ScExitPlan *plan) {
    for (uint32_t i = 0; i < plan->count; ++i) {
        const ScExitAction *a = &plan->actions[i];
        switch (a->kind) {
            case SC_EXIT_DEFER:
                sc_emit_stmt(em, a->stmt);
                break;
            case SC_EXIT_DROP: {
                ScDropPlan drop = sc_exit_drop_plan(a);
                if (drop.guard == SC_DROP_SKIP) break;
                bool tested = drop.guard != SC_DROP_ALWAYS;
                if (tested) {
                    sc_indent(em);
                    fprintf(em->out, "if (%s%s) {\n", drop.guard == SC_DROP_SCOPE_FLAG ? "_sc_live_" : "",
                            sc_intern_str(em->intern, drop.flag));
                    em->indent++;
                }
                if (drop.full_body != nullptr) sc_emit_stmt(em, drop.full_body);
                else sc_emit_short_drop(em, a->name, &drop);
                if (tested) {
                    em->indent--;
                    sc_indent(em);
                    fputs("}\n", em->out);
                }
                break;
            }
            case SC_EXIT_ARENA:
                sc_indent(em);
                fprintf(em->out, "sc_rt_arena_free(&_sc_arena_%s);\n", sc_intern_str(em->intern, a->stmt->arena_s.name));
                break;
        }
    }
}

static const char *sc_binop_c(ScTokKind op) {
    switch (op) {
        case SC_TOK_PLUS:       return "+";
        case SC_TOK_MINUS:      return "-";
        case SC_TOK_STAR:       return "*";
        case SC_TOK_SLASH:      return "/";
        case SC_TOK_PERCENT:    return "%";
        case SC_TOK_LSHIFT:     return "<<";
        case SC_TOK_RSHIFT:     return ">>";
        case SC_TOK_AMP:        return "&";
        case SC_TOK_PIPE:       return "|";
        case SC_TOK_CARET:      return "^";
        case SC_TOK_EQEQ:       return "==";
        case SC_TOK_BANG_EQ:    return "!=";
        case SC_TOK_LT:         return "<";
        case SC_TOK_LT_EQ:      return "<=";
        case SC_TOK_GT:         return ">";
        case SC_TOK_GT_EQ:      return ">=";
        case SC_TOK_AMPAMP:     return "&&";
        case SC_TOK_PIPEPIPE:   return "||";
        case SC_TOK_EQ:         return "=";
        case SC_TOK_PLUS_EQ:    return "+=";
        case SC_TOK_MINUS_EQ:   return "-=";
        case SC_TOK_STAR_EQ:    return "*=";
        case SC_TOK_SLASH_EQ:   return "/=";
        case SC_TOK_PERCENT_EQ: return "%=";
        case SC_TOK_AMP_EQ:     return "&=";
        case SC_TOK_PIPE_EQ:    return "|=";
        case SC_TOK_CARET_EQ:   return "^=";
        case SC_TOK_LSHIFT_EQ:  return "<<=";
        case SC_TOK_RSHIFT_EQ:  return ">>=";
        default:                return "?";
    }
}

static void sc_emit_escaped_str(FILE *out, const char *s, size_t len) {
    fputc('"', out);
    for (size_t i = 0; i < len; ++i) {
        unsigned char c = (unsigned char)s[i];
        switch (c) {
            /* Three digits, so that a digit after it is not part of the escape. */
            case '\0': fputs("\\000", out); break;
            case '\n': fputs("\\n", out); break;
            case '\r': fputs("\\r", out); break;
            case '\t': fputs("\\t", out); break;
            case '\\': fputs("\\\\", out); break;
            case '"':  fputs("\\\"", out); break;
            default:   fputc(c, out); break;
        }
    }
    fputc('"', out);
}

static void sc_emit_expr(ScEmitter *em, const ScExpr *e, bool is_move_pos, const ScType *target_ty);

/* M5c: integer operand (division/shift checks apply only to integers). */
static bool sc_emit_is_int(const ScType *ty) {
    if (ty == nullptr) return false;
    if (ty->kind == SC_TY_BITINT || ty->kind == SC_TY_ENUM) return true;
    if (ty->kind != SC_TY_PRIM) return false;
    return ty->prim != SC_PRIM_F32 && ty->prim != SC_PRIM_F64 && ty->prim != SC_PRIM_VOID;
}

/* M5c: an integer type that is not bit-precise (and enums). */
static bool sc_emit_is_ovf_int(const ScType *ty) {
    return sc_emit_is_int(ty) && ty->kind != SC_TY_BITINT;
}

/* The C type of an expression (sema/ctype.h), which decides --trap-overflow. */
static ScCType sc_emit_ctype(ScEmitter *em, const ScExpr *e) {
    return sc_ctype_of_expr(em->sema->target, em->sema->diag, e);
}

static bool sc_emit_is_comparison(ScTokKind op) {
    return op == SC_TOK_EQEQ || op == SC_TOK_BANG_EQ || op == SC_TOK_LT ||
           op == SC_TOK_LT_EQ || op == SC_TOK_GT || op == SC_TOK_GT_EQ;
}

static bool sc_emit_is_bool(const ScType *ty) {
    return ty != nullptr && ty->kind == SC_TY_PRIM && ty->prim == SC_PRIM_BOOL;
}

static const char *sc_compound_c(ScTokKind op) {
    switch (op) {
        case SC_TOK_PLUS_EQ:    return "+";
        case SC_TOK_MINUS_EQ:   return "-";
        case SC_TOK_STAR_EQ:    return "*";
        case SC_TOK_SLASH_EQ:   return "/";
        case SC_TOK_PERCENT_EQ: return "%";
        case SC_TOK_AMP_EQ:     return "&";
        case SC_TOK_PIPE_EQ:    return "|";
        case SC_TOK_CARET_EQ:   return "^";
        case SC_TOK_LSHIFT_EQ:  return "<<";
        case SC_TOK_RSHIFT_EQ:  return ">>";
        default: return nullptr;
    }
}

/* Opens `({` and binds `_sc_s` to the record that holds a bitfield or packed member,
 * so the record expression is evaluated exactly once. */
static void sc_emit_pin_record(ScEmitter *em, const ScExpr *m) {
    if (m->member.is_arrow) {
        fputs("({ auto _sc_s = (", em->out);
        sc_emit_expr(em, m->member.base, false, nullptr);
        fputs("); ", em->out);
    } else {
        fputs("({ __typeof__(", em->out);
        sc_emit_expr(em, m->member.base, false, nullptr);
        fputs(") *_sc_s = &(", em->out);
        sc_emit_expr(em, m->member.base, false, nullptr);
        fputs("); ", em->out);
    }
}

static void sc_emit_expr_inner(ScEmitter *em, const ScExpr *e, bool is_move_pos, const ScType *target_ty);

/* An operand, argument or initializer next to others. The back end evaluates
 * them left to right, as Safe C23 requires, but C does not sequence them:
 * assignments within become statement expressions, which do not interleave. */
static void sc_emit_sibling(ScEmitter *em, const ScExpr *e, bool unsequenced, bool is_move_pos, const ScType *target_ty) {
    bool outer = em->unsequenced;
    em->unsequenced = outer || unsequenced;
    sc_emit_expr(em, e, is_move_pos, target_ty);
    em->unsequenced = outer;
}

static void sc_emit_byte_slice_call(ScEmitter *em, const ScExpr *call, const ScByteCallPlan *plan) {
    const ScExtentCheck *check = call->call.extent_check;
    fputs("({ ", em->out);
    for (size_t i = 0; i < call->call.arg_count; ++i) {
        const ScExpr *index = plan->indices[i];
        char name[32];
        if (index != nullptr) {
            snprintf(name, sizeof name, "_sc_slice%zu", i);
            sc_emit_type(em, index->index.base->ty, name, false);
            fprintf(em->out, "; size_t _sc_index%zu; ", i);
        }
        snprintf(name, sizeof name, "_sc_arg%zu", i);
        const ScType *param = sc_call_param(call, i);
        sc_emit_type(em, param, name, false);
        fputs("; ", em->out);
    }

    /* Keep argument evaluation and the call in one full expression so any
     * array within a temporary argument lives through the call. */
    fputc('(', em->out);
    for (size_t s = 0; s < plan->step_count; ++s) {
        const ScByteCallStep *step = &plan->steps[s];
        size_t i = step->arg;
        if (step->check_extent) {
            fprintf(em->out, "_sc_arg%zu <= _sc_slice%zu.len - _sc_index%zu ? (void)0 : SC_TRAP(), ",
                    plan->length_arg, i, i);
            continue;
        }
        const ScExpr *index = step->byte_index;
        if (index != nullptr) {
            fprintf(em->out, "_sc_slice%zu = (", i);
            sc_emit_expr(em, index->index.base, false, nullptr);
            fprintf(em->out, "), _sc_index%zu = (size_t)(", i);
            sc_emit_expr(em, index->index.index, false, nullptr);
            fprintf(em->out, "), _sc_index%zu < _sc_slice%zu.len ? (void)0 : SC_TRAP(), ", i, i);
        }
        fprintf(em->out, "_sc_arg%zu = (", i);
        if (i == 0 && check->stdout_byte_arg) fputs("(const char *)", em->out);
        if (index != nullptr) fprintf(em->out, "&_sc_slice%zu.ptr[_sc_index%zu]", i, i);
        else sc_emit_expr(em, call->call.args[i], true, sc_call_param(call, i));
        fputs("), ", em->out);
    }
    sc_emit_expr(em, call->call.callee, false, nullptr);
    fputc('(', em->out);
    for (size_t i = 0; i < call->call.arg_count; ++i) {
        if (i > 0) fputs(", ", em->out);
        fprintf(em->out, "_sc_arg%zu", i);
    }
    fputs(")); })", em->out);
}

static void sc_emit_call_arg(ScEmitter *em, const ScExpr *call, size_t index) {
    const ScType *param = sc_call_param(call, index);
    bool stdout_byte_arg = index == 0 && call->call.extent_check != nullptr &&
                           call->call.extent_check->stdout_byte_arg;
    /* The back end copies a named record or slice argument at the call itself,
     * after a later argument could have changed it. */
    const ScExpr *arg = call->call.args[index];
    bool hold = sc_call_holds_arg(call, index);
    /* Only drop glue passes a const or volatile object to a function that takes a
     * mutable one: the program can no longer use the value. */
    const ScType *object = arg->ty->kind == SC_TY_PTR ? arg->ty->ptr.inner : nullptr;
    bool unqualify = param != nullptr && param->kind == SC_TY_PTR && object != nullptr &&
                     ((object->is_const && !param->ptr.inner->is_const) ||
                      (object->is_volatile && !param->ptr.inner->is_volatile));
    if (unqualify) {
        fputc('(', em->out);
        sc_emit_type(em, param, nullptr, false);
        fputs(")(", em->out);
    }
    if (stdout_byte_arg) fputs("(const char *)(", em->out);
    if (hold) fputs("({ auto _sc_v = (", em->out);
    sc_emit_sibling(em, arg, call->call.arg_count > 1, true, param);
    if (hold) fputs("); _sc_v; })", em->out);
    if (stdout_byte_arg) fputc(')', em->out);
    if (unqualify) fputc(')', em->out);
}

static void sc_emit_call_sequence_decls(ScEmitter *em, const ScCallSequence *plan) {
    for (; plan != nullptr; plan = plan->next) {
        if (plan->indirect) {
            ScType *callee_type = plan->call->call.callee->ty;
            ScType pointer = callee_type->kind == SC_TY_PTR ? *callee_type
                : (ScType){ .kind = SC_TY_PTR, .ptr.inner = callee_type };
            pointer.is_const = false;
            char name[48];
            snprintf(name, sizeof name, "_sc_callee_%zu", plan->id);
            sc_indent(em);
            sc_emit_type(em, &pointer, name, false);
            fputs(";\n", em->out);
        }
        for (size_t i = 0; i < plan->call->call.arg_count; ++i) {
            const ScType *param = plan->signature->func.params[i];
            sc_indent(em);
            fputs("struct { ", em->out);
            if (param->kind == SC_TY_ARRAY) {
                fputs("typeof(&((", em->out);
                sc_emit_type(em, param, nullptr, false);
                fputs("){})[0]) value", em->out);
            } else {
                sc_emit_type(em, param, "value", false);
            }
            fprintf(em->out, "; } *_sc_arg_%zu_%zu;\n", plan->id, i);
        }
    }
}

static void sc_emit_sequenced_call(ScEmitter *em, const ScExpr *call) {
    const ScCallSequence *plan = call->call.sequence;
    /* Keep the arguments and call in the same expression and scope. Use
     * initialization so a by-value record may contain const fields. */
    fputc('(', em->out);
    if (plan->indirect) {
        fprintf(em->out, "_sc_callee_%zu = (", plan->id);
        sc_emit_expr(em, call->call.callee, false, nullptr);
        fputs("), ", em->out);
    }
    for (size_t i = 0; i < call->call.arg_count; ++i) {
        fprintf(em->out, "_sc_arg_%zu_%zu = &(typeof(*_sc_arg_%zu_%zu)){ .value = (", plan->id, i, plan->id, i);
        sc_emit_call_arg(em, call, i);
        fputs(") }, ", em->out);
    }
    if (plan->indirect) fprintf(em->out, "_sc_callee_%zu", plan->id);
    else sc_emit_expr(em, call->call.callee, false, nullptr);
    fputc('(', em->out);
    for (size_t i = 0; i < call->call.arg_count; ++i) {
        if (i != 0) fputs(", ", em->out);
        fprintf(em->out, "_sc_arg_%zu_%zu->value", plan->id, i);
    }
    fputs("))", em->out);
}

/* A spawn calls the starter written for this call (sc_register_spawn). */
static void sc_emit_spawn_call(ScEmitter *em, const ScExpr *e) {
    const ScThreadSpawnSite *sp = nullptr;
    for (size_t si = 0; si < em->spawn_count; ++si) {
        if (em->spawns[si].call == e) {
            sp = &em->spawns[si];
            break;
        }
    }
    if (sp == nullptr) abort(); /* sc_collect_spawns_expr finds every call */
    const char *pfx = sp->is_scoped ? "_sc_thr_scope_spawn_" : "_sc_thr_spawn_";
    if (e->call.sequence != nullptr) {
        const ScCallSequence *plan = e->call.sequence;
        fputc('(', em->out);
        for (size_t i = 0; i < e->call.arg_count; ++i) {
            fprintf(em->out, "_sc_arg_%zu_%zu = &(typeof(*_sc_arg_%zu_%zu)){ .value = (",
                    plan->id, i, plan->id, i);
            sc_emit_call_arg(em, e, i);
            fputs(") }, ", em->out);
        }
        fprintf(em->out, "%s%zu(", pfx, sp->id);
        for (size_t i = 0; i < e->call.arg_count; ++i) {
            if (i != 0) fputs(", ", em->out);
            fprintf(em->out, "_sc_arg_%zu_%zu->value", plan->id, i);
        }
        fputs("))", em->out);
        return;
    }
    fprintf(em->out, "%s%zu(", pfx, sp->id);
    for (size_t i = 0; i < e->call.arg_count; ++i) {
        if (i > 0) fputs(", ", em->out);
        sc_emit_call_arg(em, e, i);
    }
    fputc(')', em->out);
}

/* Write a call of a built-in that has no C23 function of its own. Returns
 * whether e is one. */
static bool sc_emit_builtin_call(ScEmitter *em, const ScExpr *e) {
    switch (sc_call_builtin(e)) {
    case SC_BI_THREAD_SPAWN:
    case SC_BI_THREAD_SCOPE_SPAWN:
        sc_emit_spawn_call(em, e);
        return true;
    case SC_BI_CELL_GET: {
        fputs("({ const ", em->out);
        sc_emit_type(em, e->ty, nullptr, false);
        fputs(" *_sc_cp = (", em->out);
        sc_emit_expr(em, e->call.args[0], false, nullptr);
        fputs("); *_sc_cp; })", em->out);
        return true;
    }
    case SC_BI_CELL_SET: {
        ScType unqual = *e->call.args[1]->ty;
        unqual.is_const = false;
        fputs("({ ", em->out);
        sc_emit_type(em, &unqual, nullptr, false);
        fputs(" *_sc_cp = (", em->out);
        sc_emit_type(em, &unqual, nullptr, false);
        fputs(" *)(", em->out);
        sc_emit_expr(em, e->call.args[0], false, nullptr);
        fputs("); ", em->out);
        sc_emit_type(em, &unqual, "_sc_cv", false);
        fputs(" = (", em->out);
        sc_emit_expr(em, e->call.args[1], false, &unqual);
        fputs("); *_sc_cp = _sc_cv; (void)0; })", em->out);
        return true;
    }
    case SC_BI_CELL_REPLACE: {
        fputs("({ ", em->out);
        sc_emit_type(em, e->ty, nullptr, false);
        fputs(" *_sc_cp = (", em->out);
        sc_emit_type(em, e->ty, nullptr, false);
        fputs(" *)(", em->out);
        sc_emit_expr(em, e->call.args[0], false, nullptr);
        fputs("); ", em->out);
        sc_emit_type(em, e->ty, "_sc_cv", false);
        fputs(" = (", em->out);
        sc_emit_expr(em, e->call.args[1], false, e->ty);
        fputs("); ", em->out);
        sc_emit_type(em, e->ty, "_sc_old", false);
        fputs(" = *_sc_cp; *_sc_cp = _sc_cv; _sc_old; })", em->out);
        return true;
    }
    default: return false;
    }
}

static void sc_emit_temporary_decls(ScEmitter *em, const ScTemporaryDrop *plan) {
    for (; plan != nullptr; plan = plan->next) {
        /* Copy through the byte member so records containing const fields
         * need no C assignment. The value member supplies type and alignment. */
        sc_indent(em);
        fputs("union { ", em->out);
        sc_emit_type(em, plan->type, "value", false);
        fputs("; unsigned char bytes[sizeof(", em->out);
        sc_emit_type(em, plan->type, nullptr, false);
        fprintf(em->out, ")]; } %s;\n", sc_intern_str(em->intern, plan->storage));
        sc_indent(em);
        fprintf(em->out, "bool %s = false;\n", sc_intern_str(em->intern, plan->live));
    }
}

static void sc_emit_temporary_drops(ScEmitter *em, const ScTemporaryDrop *plan) {
    for (; plan != nullptr; plan = plan->next) sc_emit_stmt(em, plan->drop);
}

/* M5c: only a member access at the top of an assignment target or ++/-- operand
 * is in lvalue context; every subexpression of anything else is an rvalue. */
static void sc_emit_expr_value(ScEmitter *em, const ScExpr *e, bool is_move_pos, const ScType *target_ty) {
    bool lv = em->lvalue_ctx;
    if (e != nullptr && e->kind != SC_EXPR_MEMBER) em->lvalue_ctx = false;
    const ScTemporaryDrop *capture = e != nullptr ? e->capture_temporary : nullptr;
    if (capture != nullptr) fputs("({ auto _sc_captured = (", em->out);
    if (target_ty != nullptr && target_ty->kind == SC_TY_SLICE && target_ty->slice.is_const_elem &&
        e != nullptr && e->ty != nullptr && e->ty->kind == SC_TY_SLICE && !e->ty->slice.is_const_elem &&
        e->kind != SC_EXPR_SUBSLICE && e->kind != SC_EXPR_TERNARY) {
        char name[128];
        sc_format_slice_name(em->intern, target_ty, name, sizeof(name));
        fputs("({ auto _sc_view = (", em->out);
        sc_emit_expr_inner(em, e, is_move_pos, nullptr);
        fprintf(em->out, "); (%s){ .ptr = _sc_view.ptr, .len = _sc_view.len }; })", name);
    } else {
        sc_emit_expr_inner(em, e, is_move_pos, target_ty);
    }
    if (capture != nullptr) {
        fprintf(em->out, "); __builtin_memcpy(%s.bytes, &_sc_captured, sizeof _sc_captured); "
                "%s = true; _sc_captured; })", sc_intern_str(em->intern, capture->storage),
                sc_intern_str(em->intern, capture->live));
    }
    em->lvalue_ctx = lv;
}

/* A temporary that is dropped whole is read or borrowed where it is kept. */
static void sc_emit_kept_value(ScEmitter *em, const ScExpr *e, bool is_move_pos, const ScType *target_ty) {
    const ScTemporaryDrop *capture = e != nullptr ? e->capture_temporary : nullptr;
    bool kept = capture != nullptr && capture->moved_depth == 0;
    if (kept) fputs("(*({ (void)", em->out);
    sc_emit_expr_value(em, e, is_move_pos, target_ty);
    if (kept) fprintf(em->out, "; &%s.value; }))", sc_intern_str(em->intern, capture->storage));
}

static void sc_emit_expr(ScEmitter *em, const ScExpr *e, bool is_move_pos, const ScType *target_ty) {
    const ScTemporaryDrop *plan = e != nullptr ? e->temporary_drops : nullptr;
    if (plan == nullptr) {
        sc_emit_kept_value(em, e, is_move_pos, target_ty);
        return;
    }
    bool yields_value = e->ty->kind != SC_TY_PRIM || e->ty->prim != SC_PRIM_VOID;
    fputs("({\n", em->out);
    em->indent++;
    sc_emit_temporary_decls(em, plan);
    sc_emit_call_sequence_decls(em, e->call_sequences);
    sc_indent(em);
    fputs(yields_value ? "auto _sc_expr_result = (" : "(void)(", em->out);
    sc_emit_kept_value(em, e, is_move_pos, target_ty);
    fputs(");\n", em->out);
    sc_emit_temporary_drops(em, plan);
    if (yields_value) {
        sc_indent(em);
        fputs("_sc_expr_result;\n", em->out);
    }
    em->indent--;
    sc_indent(em);
    fputs("})", em->out);
}

/* emits an assignment target or ++/-- operand */
static void sc_emit_lvalue(ScEmitter *em, const ScExpr *e) {
    bool lv = em->lvalue_ctx;
    em->lvalue_ctx = true;
    sc_emit_expr(em, e, false, nullptr);
    em->lvalue_ctx = lv;
}

static void sc_emit_condition(ScEmitter *em, const ScExpr *e) {
    fputc('(', em->out);
    sc_emit_expr(em, e, false, nullptr);
    fputs(") != 0", em->out);
}

static void sc_emit_bitwise_operand(ScEmitter *em, const ScExpr *e) {
    if (sc_emit_is_bool(e->ty)) {
        fputs("+(", em->out);
        sc_emit_expr(em, e, false, nullptr);
        fputc(')', em->out);
    } else {
        sc_emit_expr(em, e, false, nullptr);
    }
}

/* Pin each operand once. The C compiler supplies the actual common type,
 * including integer promotions, enum and bitfield types, and target ranks. */
static void sc_emit_int_compare(ScEmitter *em, const ScExpr *e) {
    fputs("({ auto _sc_cmp_a = +(", em->out);
    sc_emit_expr(em, e->binary.lhs, false, nullptr);
    fputs("); auto _sc_cmp_b = +(", em->out);
    sc_emit_expr(em, e->binary.rhs, false, nullptr);
    fprintf(em->out, "); typeof(_sc_cmp_a + _sc_cmp_b) _sc_cmp_x = _sc_cmp_a, _sc_cmp_y = _sc_cmp_b; "
            "_sc_cmp_x %s _sc_cmp_y; })", sc_binop_c(e->binary.op));
}

/* Emits the runtime check `check` for `a op b` (C expressions), followed by
 * "; ". A shift checks the count against the promoted left operand's width:
 * sizeof in the header for ordinary types, the declared N for _BitInt(N),
 * which is not promoted and may be narrower than its storage. */
static void sc_emit_arith_check(ScEmitter *em, ScArithCheck check, const ScType *lhs_ty, const char *a,
                                const char *b) {
    if (check == SC_ARITH_DIVISOR) {
        fprintf(em->out, "SC_DIV_CHECK(%s, %s); ", a, b);
    } else if (check == SC_ARITH_SHIFT && lhs_ty != nullptr && lhs_ty->kind == SC_TY_BITINT) {
        fprintf(em->out, "SC_SHIFT_CHECK_WIDTH(%s, %uU); ", b, lhs_ty->bitint.bits);
    } else if (check == SC_ARITH_SHIFT) {
        fprintf(em->out, "SC_SHIFT_CHECK(%s, %s); ", a, b);
    }
}

/* `x op= y`, and x++ / x-- with rhs == nullptr (y is the int 1). The place is
 * evaluated once: a bitfield pins its containing record, anything else its
 * address. Runs the check, stores (T)(x op y), and yields the stored value,
 * or with yield_old the value x had (postfix ++). overflow, if set, is the
 * SC_OVF_* macro the arithmetic plan calls for. */
static void sc_emit_place_update(ScEmitter *em, const ScExpr *lhs, const ScExpr *rhs, const char *op,
                                 ScArithCheck check, const char *overflow, bool yield_old, bool value_first) {
    if (value_first) {
        fputs("({ auto _sc_b = +(", em->out);
        sc_emit_expr(em, rhs, false, nullptr);
        fputs("); ", em->out);
    }
    const char *place = "(*_sc_p)";
    char bf_place[512];
    if (sc_expr_bitfield(lhs) != nullptr || sc_expr_packed_member(lhs)) {
        sc_emit_pin_record(em, lhs);
        snprintf(bf_place, sizeof bf_place, "(_sc_s->%s)", sc_intern_str(em->intern, lhs->member.field));
        place = bf_place;
    } else {
        fputs("({ auto _sc_p = &(", em->out);
        sc_emit_lvalue(em, lhs);
        fputs("); ", em->out);
    }
    if (!value_first) {
        fputs("auto _sc_b = +(", em->out);
        if (rhs != nullptr) sc_emit_expr(em, rhs, false, nullptr);
        else fputc('1', em->out);
        fputs("); ", em->out);
    }
    if (yield_old) fprintf(em->out, "auto _sc_old = +%s; ", place);
    sc_emit_arith_check(em, check, lhs->ty, place, "_sc_b");
    fprintf(em->out, "%s = (", place);
    sc_emit_type(em, lhs->ty, nullptr, false);
    fputs(")(", em->out);
    if (overflow != nullptr) fprintf(em->out, "%s(%s, _sc_b)", overflow, place);
    else fprintf(em->out, "%s %s _sc_b", place, op);
    fputs(yield_old ? "); _sc_old; })" : "); })", em->out);
    if (value_first) fputs("; })", em->out);
}

/* Whether Backend A renders some arithmetic in a constant as a checked
 * statement expression, which C does not allow in a static initializer. */
static bool sc_emit_is_checked_arith(ScEmitter *em, const ScExpr *e) {
    bool trap = em->opts != nullptr && em->opts->trap_overflow;
    switch (e->kind) {
        case SC_EXPR_UNARY:
            return (trap && e->unary.op == SC_TOK_MINUS) || sc_emit_is_checked_arith(em, e->unary.operand);
        case SC_EXPR_BINARY: {
            bool overflows = e->binary.op == SC_TOK_PLUS || e->binary.op == SC_TOK_MINUS || e->binary.op == SC_TOK_STAR;
            return (trap && overflows) || (sc_arith_check(e->binary.op) != SC_ARITH_NONE &&
                                           sc_emit_is_int(e->binary.lhs->ty) && sc_emit_is_int(e->binary.rhs->ty)) ||
                   sc_emit_is_checked_arith(em, e->binary.lhs) || sc_emit_is_checked_arith(em, e->binary.rhs);
        }
        case SC_EXPR_TERNARY:
            return sc_emit_is_checked_arith(em, e->ternary.cond) || sc_emit_is_checked_arith(em, e->ternary.then_expr) ||
                   sc_emit_is_checked_arith(em, e->ternary.else_expr);
        case SC_EXPR_CAST:
            return sc_emit_is_checked_arith(em, e->cast.expr);
        default:
            return false;
    }
}

/* The value type checking computed for a static initializer, as a literal. */
static void sc_emit_static_value(ScEmitter *em, const ScExpr *e, const ScType *type) {
    ScCType to = sc_ctype_of_type(em->sema->target, type);
    if (to.kind == SC_C_FLOAT) {
        ScExpr literal = { .kind = SC_EXPR_FLOAT, .float_is_f32 = to.bits == 32 };
        if (literal.float_is_f32) {
            uint32_t word = (uint32_t)e->static_bits;
            float single;
            memcpy(&single, &word, sizeof single);
            literal.float_val = single;
        } else {
            memcpy(&literal.float_val, &e->static_bits, sizeof literal.float_val);
        }
        sc_emit_expr_inner(em, &literal, false, nullptr);
    } else if (to.kind == SC_C_BOOL) {
        fputs(e->static_bits != 0 ? "true" : "false", em->out);
    } else if (to.is_u) {
        fprintf(em->out, "%llu%s", (unsigned long long)e->static_bits, e->static_bits > UINT32_MAX ? "ULL" : "U");
    } else {
        int64_t value = (int64_t)e->static_bits;
        if (value == INT64_MIN) fputs(C_INT64_MIN, em->out);
        else fprintf(em->out, "%lld%s", (long long)value, value > INT32_MAX || value <= INT32_MIN ? "LL" : "");
    }
}

/* The array is in a value without a name: a compound literal, or part of what
 * a call, `?:` or assignment yields. */
static bool sc_emit_is_temporary_array(const ScExpr *e) {
    while (true) {
        if (e->kind == SC_EXPR_INDEX && e->index.base->ty->kind == SC_TY_ARRAY) {
            e = e->index.base;
        } else if (e->kind == SC_EXPR_MEMBER && !e->member.is_arrow) {
            e = e->member.base;
        } else if (e->kind == SC_EXPR_TERNARY && e->ty->kind == SC_TY_ARRAY) {
            if (sc_emit_is_temporary_array(e->ternary.then_expr)) return true;
            e = e->ternary.else_expr;
        } else {
            return e->kind == SC_EXPR_INIT_LIST || e->kind == SC_EXPR_CALL || e->kind == SC_EXPR_TERNARY ||
                   e->kind == SC_EXPR_BINARY || e->kind == SC_EXPR_BIT_CAST;
        }
    }
}

static void sc_emit_expr_kind(ScEmitter *em, const ScExpr *e, bool is_move_pos, const ScType *target_ty);

/* C does not sequence the operands of most operators, so an assignment or ++/--
 * among them is written `({ ...; })`, which does not interleave with the rest. */
static void sc_emit_expr_inner(ScEmitter *em, const ScExpr *e, bool is_move_pos, const ScType *target_ty) {
    if (e == nullptr) return;
    bool outer = em->unsequenced, changes = false;
    if (e->kind == SC_EXPR_UNARY) {
        changes = e->unary.op == SC_TOK_PLUSPLUS || e->unary.op == SC_TOK_MINUSMINUS;
    } else if (e->kind == SC_EXPR_BINARY) {
        changes = sc_is_assign_tok(e->binary.op);
        if (e->binary.op != SC_TOK_AMPAMP && e->binary.op != SC_TOK_PIPEPIPE) em->unsequenced = !em->static_init;
    }
    /* A slice of volatile elements is a C type of its own, like a const one. */
    bool view = target_ty != nullptr && target_ty->kind == SC_TY_SLICE && target_ty->is_volatile &&
                e->ty != nullptr && e->ty->kind == SC_TY_SLICE && !e->ty->is_volatile &&
                e->kind != SC_EXPR_SUBSLICE && e->kind != SC_EXPR_TERNARY;
    if (view) fputs("({ auto _sc_view = (", em->out);
    if (outer && changes) fputs("({ ", em->out);
    sc_emit_expr_kind(em, e, is_move_pos, view ? nullptr : target_ty);
    if (outer && changes) fputs("; })", em->out);
    if (view) {
        char name[128];
        sc_format_slice_name(em->intern, target_ty, name, sizeof name);
        fprintf(em->out, "); (%s){ .ptr = _sc_view.ptr, .len = _sc_view.len }; })", name);
    }
    em->unsequenced = outer;
}

static void sc_emit_expr_kind(ScEmitter *em, const ScExpr *e, bool is_move_pos, const ScType *target_ty) {
    if (em->static_init && e->has_static_bits && target_ty != nullptr &&
        (e->static_narrows || sc_emit_is_checked_arith(em, e))) {
        sc_emit_static_value(em, e, target_ty);
        return;
    }
    switch (e->kind) {
        case SC_EXPR_INT: {
            if (!e->int_lit.is_unsigned && e->int_lit.val > (uint64_t)INT64_MAX) {
                /* M5c: typeck gives this literal unsigned long long; say so explicitly */
                fprintf(em->out, "%lluULL", (unsigned long long)e->int_lit.val);
                break;
            }
            /* Decimal output must retain the unsigned type inferred for a
             * hexadecimal, octal, or binary literal. */
            bool is_unsigned = e->int_lit.is_unsigned ||
                               (!e->int_lit.is_decimal && e->int_lit.val > INT32_MAX &&
                                sc_ctype_is_unsigned(em->sema->target, e->ty));
            fprintf(em->out, "%llu%s%s", (unsigned long long)e->int_lit.val,
                    is_unsigned ? "U" : "",
                    e->int_lit.long_count == 2 ? "LL" : e->int_lit.long_count == 1 ? "L" : "");
            break;
        }
        case SC_EXPR_FLOAT: {
            if (isinf(e->float_val)) {
                if (e->float_val < 0) fputc('-', em->out);
                fputs(e->float_is_f32 ? "HUGE_VALF" : "HUGE_VAL", em->out);
                break;
            }
            if (isnan(e->float_val)) {
                fputs(e->float_is_f32 ? "NAN" : "((double)NAN)", em->out);
                break;
            }
            /* M5c: %.17g prints 1.0 as "1", which C reads as an int, so 1.0 / 2
             * became integer division and -0.0 became +0. Keep it a double. */
            char fb[64];
            snprintf(fb, sizeof fb, "%.17g", e->float_val);
            fputs(fb, em->out);
            if (strpbrk(fb, ".eEn") == nullptr) fputs(".0", em->out);
            if (e->float_is_f32) fputc('f', em->out);
            break;
        }
        case SC_EXPR_BOOL:
            fputs(e->bool_val ? "true" : "false", em->out);
            break;
        case SC_EXPR_CHAR:
            fprintf(em->out, "(%lld)", (long long)(int64_t)e->char_val);
            break;
        case SC_EXPR_STR:
            if (e->ty != nullptr && e->ty->kind == SC_TY_SLICE) {
                sc_emit_bytes_slice(em, e);
                break;
            }
            sc_emit_escaped_str(em->out, sc_intern_str(em->intern, e->str_sym),
                                sc_intern_len(em->intern, e->str_sym));
            break;
        case SC_EXPR_NULLPTR:
            fputs("nullptr", em->out);
            break;
        case SC_EXPR_IDENT: {
            const char *nm = sc_intern_str(em->intern, e->ident);
            if (e->is_drop_temporary) {
                fprintf(em->out, "%s.value", nm);
            } else if (e->clears_drop_flag) {
                /* ADR 0004: the move leaves the variable without a value. */
                fprintf(em->out, "(_sc_live_%s = false, ", nm);
                if (e->ty != nullptr && e->ty->kind == SC_TY_PTR && e->ty->ptr.is_owned) fprintf(em->out, "_Take(%s)", nm);
                else fputs(nm, em->out);
                fputc(')', em->out);
            } else if (is_move_pos && e->ty != nullptr && e->ty->kind == SC_TY_PTR && e->ty->ptr.is_owned) {
                /* Zero moved-from owned pointer so scope-exit drop is a safe no-op */
                fprintf(em->out, "_Take(%s)", nm);
            } else {
                fputs(nm, em->out);
            }
            break;
        }
        case SC_EXPR_TAKE:
            if (sc_place_has_index(e->take.place)) {
                fputs("({ auto _sc_slot = &(", em->out);
                sc_emit_expr(em, e->take.place, false, nullptr);
                fputs("); _Take(*_sc_slot); })", em->out);
            } else {
                fputs("_Take(", em->out);
                sc_emit_expr(em, e->take.place, false, nullptr);
                fputc(')', em->out);
            }
            break;
        case SC_EXPR_TERNARY:
            /* C needs both arms to have one slice struct type. */
            if (target_ty == nullptr && e->ty != nullptr && e->ty->kind == SC_TY_SLICE) target_ty = e->ty;
            fputs("((", em->out);
            sc_emit_condition(em, e->ternary.cond);
            fputs(") ? (", em->out);
            sc_emit_expr(em, e->ternary.then_expr, is_move_pos, target_ty);
            fputs(") : (", em->out);
            sc_emit_expr(em, e->ternary.else_expr, is_move_pos, target_ty);
            fputs("))", em->out);
            break;
        case SC_EXPR_BIT_CAST:
            fputs("sc_bit_cast(", em->out);
            sc_emit_type(em, e->ty, nullptr, false);
            fputs(", ((", em->out);
            sc_emit_type(em, e->cast.expr->ty, nullptr, false);
            fputs(")(", em->out);
            sc_emit_expr(em, e->cast.expr, false, nullptr);
            fputs(")))", em->out);
            break;
        case SC_EXPR_CAST:
            fputs("((", em->out);
            sc_emit_type(em, e->ty, nullptr, false);
            fputs(")(", em->out);
            if (sc_emit_is_bool(e->ty) && sc_emit_is_int(e->cast.expr->ty)) {
                sc_emit_condition(em, e->cast.expr);
            } else {
                sc_emit_expr(em, e->cast.expr, is_move_pos, nullptr);
            }
            fputs("))", em->out);
            break;
        case SC_EXPR_TYPE_QUERY:
            if (e->type_query.alignment) {
                fprintf(em->out, "((size_t)%llu)", (unsigned long long)e->type_query.value);
            } else {
                fputs("sizeof(", em->out);
                sc_emit_type(em, e->type_query.resolved_type, nullptr, false);
                fputc(')', em->out);
            }
            break;
        case SC_EXPR_SIZEOF_EXPR:
            if (sc_expr_is_open_end(e)) {
                fputs("_sc_base.len", em->out); /* The enclosing sub-slice captured its base first. */
            } else if (e->sizeof_expr.expr->is_array_param) {
                fprintf(em->out, "((size_t)%llu)", (unsigned long long)e->sizeof_expr.value);
            } else {
                fputs("sizeof(", em->out);
                sc_emit_expr(em, e->sizeof_expr.expr, false, nullptr);
                fputc(')', em->out);
            }
            break;
        case SC_EXPR_UNARY: {
            bool trap = em->opts != nullptr && em->opts->trap_overflow;
            ScCType operand_c = trap ? sc_emit_ctype(em, e->unary.operand) : (ScCType){};
            bool ovf_neg = e->unary.op == SC_TOK_MINUS && sc_arith_plan_negate(operand_c, trap).trap_overflow;
            bool ovf_incdec = (e->unary.op == SC_TOK_PLUSPLUS || e->unary.op == SC_TOK_MINUSMINUS) &&
                              sc_arith_plan_incdec(e->unary.op, operand_c, trap).trap_overflow;
            if (ovf_neg) {
                /* M5c: --trap-overflow: -x is 0 - x in the promoted type */
                fputs("SC_OVF_SUB(0, ", em->out);
                sc_emit_expr(em, e->unary.operand, false, nullptr);
                fputc(')', em->out);
                break;
            }
            if (ovf_incdec) {
                /* M5c: --trap-overflow: x++ is x += 1, through the same place update
                 * as compound assignment; a postfix form yields the old value. */
                bool inc = e->unary.op == SC_TOK_PLUSPLUS;
                sc_emit_place_update(em, e->unary.operand, nullptr, inc ? "+" : "-", SC_ARITH_NONE,
                                     inc ? "SC_OVF_ADD" : "SC_OVF_SUB", e->unary.is_postfix, false);
                break;
            }
            const char *op = "";
            switch (e->unary.op) {
                case SC_TOK_MINUS:      op = "-"; break;
                case SC_TOK_PLUS:       op = "+"; break;
                case SC_TOK_BANG:       op = "!"; break;
                case SC_TOK_TILDE:      op = "~"; break;
                case SC_TOK_AMP:        op = "&"; break;
                case SC_TOK_STAR:       op = "*"; break;
                case SC_TOK_PLUSPLUS:   op = "++"; break;
                case SC_TOK_MINUSMINUS: op = "--"; break;
                default: break;
            }
            if (e->unary.is_postfix) {
                fputc('(', em->out);
                if (e->unary.op == SC_TOK_PLUSPLUS || e->unary.op == SC_TOK_MINUSMINUS) sc_emit_lvalue(em, e->unary.operand);
                else sc_emit_expr(em, e->unary.operand, false, nullptr);
                fprintf(em->out, "%s)", op);
            } else {
                fprintf(em->out, "(%s", op);
                if (e->unary.op == SC_TOK_PLUSPLUS || e->unary.op == SC_TOK_MINUSMINUS) sc_emit_lvalue(em, e->unary.operand);
                else if (e->unary.op == SC_TOK_TILDE && sc_emit_is_bool(e->unary.operand->ty)) {
                    if (em->static_init) {
                        fputs("((typeof(+(", em->out);
                        sc_emit_expr(em, e->unary.operand, false, nullptr);
                        fputs(")))0 + (", em->out);
                        sc_emit_expr(em, e->unary.operand, false, nullptr);
                        fputs("))", em->out);
                    } else {
                        fputs("({ auto _sc_bits = ", em->out);
                        sc_emit_bitwise_operand(em, e->unary.operand);
                        fputs("; _sc_bits; })", em->out);
                    }
                } else sc_emit_expr(em, e->unary.operand, false, nullptr);
                fputc(')', em->out);
            }
            break;
        }
        case SC_EXPR_BINARY: {
            ScTokKind op = e->binary.op;
            bool int_operands = sc_emit_is_int(e->binary.lhs->ty) && sc_emit_is_int(e->binary.rhs->ty);
            /* The plan decides from C's types, not the recorded ones: u17 * u16 is
             * int and checked; (i32 * bi40) + i32 is bit-precise and wraps. */
            bool ovf_ints = em->opts != nullptr && em->opts->trap_overflow && int_operands &&
                            sc_arith_plan(op, sc_emit_ctype(em, e->binary.lhs), sc_emit_ctype(em, e->binary.rhs),
                                          true).trap_overflow;
            const char *ovf_mac = nullptr;
            bool ovf_compound = false;
            switch (op) {
                case SC_TOK_PLUS:     ovf_mac = "SC_OVF_ADD"; break;
                case SC_TOK_MINUS:    ovf_mac = "SC_OVF_SUB"; break;
                case SC_TOK_STAR:     ovf_mac = "SC_OVF_MUL"; break;
                case SC_TOK_PLUS_EQ:  ovf_mac = "SC_OVF_ADD"; ovf_compound = true; break;
                case SC_TOK_MINUS_EQ: ovf_mac = "SC_OVF_SUB"; ovf_compound = true; break;
                case SC_TOK_STAR_EQ:  ovf_mac = "SC_OVF_MUL"; ovf_compound = true; break;
                default: break;
            }
            const char *compound = int_operands ? sc_compound_c(op) : nullptr;
            if (compound != nullptr) {
                sc_emit_place_update(em, e->binary.lhs, e->binary.rhs, compound, sc_arith_check(op),
                                     ovf_ints && ovf_compound ? ovf_mac : nullptr, false, sc_assign_value_first(e));
            } else if (ovf_ints && ovf_mac != nullptr && !ovf_compound) {
                /* M5c: --trap-overflow, binary + - * */
                fprintf(em->out, "%s(", ovf_mac);
                sc_emit_expr(em, e->binary.lhs, false, nullptr);
                fputs(", ", em->out);
                sc_emit_expr(em, e->binary.rhs, false, nullptr);
                fputc(')', em->out);
            } else if (int_operands && sc_arith_check(op) != SC_ARITH_NONE) {
                /* Q13 / M5c: integer division traps on zero and MIN / -1; shifts trap on
                 * counts outside [0, promoted width). Same rules as native LIR. */
                fputs("({ auto _sc_a = (", em->out);
                sc_emit_expr(em, e->binary.lhs, false, nullptr);
                fputs("); auto _sc_b = (", em->out);
                sc_emit_expr(em, e->binary.rhs, false, nullptr);
                fputs("); ", em->out);
                sc_emit_arith_check(em, sc_arith_check(op), e->binary.lhs->ty, "_sc_a", "_sc_b");
                fputs("_sc_a ", em->out);
                fputs(sc_binop_c(op), em->out);
                fputs(" _sc_b; })", em->out);
            } else if (sc_is_assign_tok(op) && sc_assign_target_first(e)) {
                /* Plain C assignment does not sequence the target before the value. */
                const ScExpr *lhs = e->binary.lhs;
                if (sc_expr_bitfield(lhs) != nullptr || sc_expr_packed_member(lhs)) {
                    sc_emit_pin_record(em, lhs);
                    fprintf(em->out, "(_sc_s->%s %s ", sc_intern_str(em->intern, lhs->member.field), sc_binop_c(op));
                } else {
                    fputs("({ auto _sc_dest = &(", em->out);
                    sc_emit_lvalue(em, lhs);
                    fprintf(em->out, "); (*_sc_dest %s ", sc_binop_c(op));
                }
                sc_emit_expr(em, e->binary.rhs, op == SC_TOK_EQ, op == SC_TOK_EQ ? lhs->ty : nullptr);
                fputs("); })", em->out);
            } else if (op == SC_TOK_EQ && sc_assign_value_first(e) &&
                       (e->binary.lhs->ty->kind == SC_TY_STRUCT || e->binary.lhs->ty->kind == SC_TY_SLICE)) {
                /* The back end would evaluate a record's target first. */
                fputs("({ auto _sc_v = (", em->out);
                sc_emit_expr(em, e->binary.rhs, true, e->binary.lhs->ty);
                fputs("); (", em->out);
                sc_emit_lvalue(em, e->binary.lhs);
                fputs(" = _sc_v); })", em->out);
            } else if (int_operands && sc_emit_is_comparison(op) && !em->static_init) {
                sc_emit_int_compare(em, e);
            } else {
                bool rhs_move = (op == SC_TOK_EQ);
                /* ADR 0004: storing a whole flagged variable gives it a value again,
                 * once the store is done: `(x = v, _sc_live_x = true, x)`. */
                const char *flag = e->sets_drop_flag && e->binary.lhs->kind == SC_EXPR_IDENT
                                       ? sc_intern_str(em->intern, e->binary.lhs->ident) : nullptr;
                if (flag != nullptr) fputc('(', em->out);
                bool bitwise = op == SC_TOK_AMP || op == SC_TOK_PIPE || op == SC_TOK_CARET;
                fputc('(', em->out);
                if (sc_is_assign_tok(op)) sc_emit_lvalue(em, e->binary.lhs);
                else if (bitwise) sc_emit_bitwise_operand(em, e->binary.lhs);
                else sc_emit_expr(em, e->binary.lhs, false, nullptr);
                fprintf(em->out, " %s ", sc_binop_c(op));
                /* A variable assigned to itself: clang -Wself-assign (an error
                 * under Fil-C's -Werror) rejects `x = x`, so the right-hand side
                 * is written `+x` for an integer and `*&x` for anything else. An
                 * owned pointer is moved as `_Take(x)`, which clang accepts. */
                if (rhs_move && e->binary.lhs->kind == SC_EXPR_IDENT && e->binary.rhs->kind == SC_EXPR_IDENT &&
                    e->binary.lhs->ident == e->binary.rhs->ident &&
                    !e->binary.rhs->clears_drop_flag) {
                    const ScType *rty = e->binary.rhs->ty;
                    if (int_operands) fputc('+', em->out);
                    else if (rty == nullptr || rty->kind != SC_TY_PTR || !rty->ptr.is_owned) fputs("*&", em->out);
                }
                if (bitwise) sc_emit_bitwise_operand(em, e->binary.rhs);
                else sc_emit_expr(em, e->binary.rhs, rhs_move, rhs_move ? e->binary.lhs->ty : nullptr);
                fputc(')', em->out);
                if (flag != nullptr) fprintf(em->out, ", _sc_live_%s = true, %s)", flag, flag);
            }
            break;
        }
        case SC_EXPR_CALL: {
            if (sc_emit_builtin_call(em, e)) break;
            ScByteCallPlan plan = sc_byte_call_plan(e);
            if (plan.step_count != 0) {
                sc_emit_byte_slice_call(em, e, &plan);
                break;
            }
            if (e->call.sequence != nullptr) {
                sc_emit_sequenced_call(em, e);
                break;
            }
            const ScExpr *callee = e->call.callee;
            if (em->split && callee->kind == SC_EXPR_IDENT && em->split->symbols[callee->ident].decl)
                fputs(sc_split_reference(em, callee->ident), em->out);
            else sc_emit_expr(em, callee, false, nullptr);
            fputc('(', em->out);
            for (size_t i = 0; i < e->call.arg_count; ++i) {
                if (i > 0) fputs(", ", em->out);
                sc_emit_call_arg(em, e, i);
            }
            fputc(')', em->out);
            break;
        }
        case SC_EXPR_MEMBER: {
            /* M5c: a bitfield declared with a type wider than 32 bits is read as that
             * type. GCC otherwise evaluates `uint64_t x : 40` arithmetic modulo 2^40
             * while Clang/Fil-C and native use uint64_t. */
            bool lv = em->lvalue_ctx;
            bool wide_bf = !lv && sc_expr_bitfield(e) != nullptr && sc_emit_is_ovf_int(e->ty) &&
                           sc_layout_of(em->sema->target, e->ty).size > 4;
            if (wide_bf) {
                fputs("((", em->out);
                sc_emit_type(em, e->ty, nullptr, false);
                fputs(")(", em->out);
            }
            em->lvalue_ctx = false;
            sc_emit_expr(em, e->member.base, false, nullptr);
            em->lvalue_ctx = lv;
            fputs(e->member.is_arrow ? "->" : ".", em->out);
            fputs(sc_intern_str(em->intern, e->member.field), em->out);
            if (wide_bf) fputs("))", em->out);
            break;
        }
        case SC_EXPR_INDEX: {
            const ScType *bty = e->index.base->ty;
            ScIndexPlan plan = sc_index_plan(e, false);
            bool base_first = plan.base_first;
            if (plan.kind == SC_INDEX_ARRAY && !em->static_init && (plan.check_bounds || base_first) &&
                sc_emit_is_temporary_array(e->index.base)) {
                /* The array ends with the expression it appears in, so no
                 * statement expression may yield an address in it. */
                fputs("(", em->out);
                sc_emit_expr(em, e->index.base, false, nullptr);
                fputs(")[({ size_t _sc_i = (size_t)(", em->out);
                sc_emit_expr(em, e->index.index, false, nullptr);
                fputs("); ", em->out);
                if (plan.check_bounds) {
                    fprintf(em->out, "if (_sc_i >= %lluU) SC_TRAP(); ", (unsigned long long)bty->array.len);
                }
                fputs("_sc_i; })]", em->out);
            } else if (plan.kind == SC_INDEX_CSTR) {
                fputs("({ ", em->out);
                if (base_first) {
                    fputs("const char *_sc_argtext = ", em->out);
                    sc_emit_expr(em, e->index.base, false, nullptr);
                    fputs("; ", em->out);
                }
                fputs("uint64_t _sc_argi = (uint64_t)(", em->out);
                sc_emit_expr(em, e->index.index, false, nullptr);
                fputs(")", em->out);
                if (!base_first) {
                    fputs("; const char *_sc_argtext = ", em->out);
                    sc_emit_expr(em, e->index.base, false, nullptr);
                }
                fputs("; if (_sc_argi >= sc_strlen(_sc_argtext)) SC_TRAP(); _sc_argtext[_sc_argi]; })", em->out);
            } else if (plan.kind == SC_INDEX_ARGV) {
                bool checked = plan.check_bounds;
                bool bytes = e->ty->kind == SC_TY_SLICE;
                if (bytes) fputs("({ const char *_sc_arg = ", em->out);
                if (checked) {
                    fputs("({ uint64_t _sc_argi = (uint64_t)(", em->out);
                    sc_emit_expr(em, e->index.index, false, nullptr);
                    fputs("); if (_sc_argi >= (uint64_t)", em->out);
                    sc_emit_expr(em, plan.argv_count, false, nullptr);
                    fputs(") SC_TRAP(); ", em->out);
                } else fputc('(', em->out);
                fputs("(const char *)", em->out);
                sc_emit_expr(em, e->index.base, false, nullptr);
                if (!checked) {
                    fputc('[', em->out);
                    sc_emit_expr(em, e->index.index, false, nullptr);
                    fputs("])", em->out);
                } else fputs("[_sc_argi]; })", em->out);
                if (bytes) {
                    char name[128];
                    sc_format_slice_name(em->intern, e->ty, name, sizeof name);
                    fprintf(em->out, "; (%s){ .ptr = (const uint8_t *)_sc_arg, .len = sc_strlen(_sc_arg) }; })", name);
                }
            } else if (plan.kind == SC_INDEX_ARRAY && plan.check_bounds &&
                       !(em->static_init && e->index.index->kind == SC_EXPR_INT &&
                         e->index.index->int_lit.val < bty->array.len)) { /* Such an element is a C address constant. */
                fputs("(*({ ", em->out);
                if (base_first) {
                    fputs("auto _sc_a = (", em->out);
                    sc_emit_expr(em, e->index.base, false, nullptr);
                    fputs(") + 0; ", em->out);
                }
                fputs("size_t _sc_i = (size_t)(", em->out);
                sc_emit_expr(em, e->index.index, false, nullptr);
                fprintf(em->out, "); if (_sc_i >= %lluU) SC_TRAP(); &(",
                        (unsigned long long)bty->array.len);
                if (base_first) fputs("_sc_a", em->out);
                else sc_emit_expr(em, e->index.base, false, nullptr);
                fputs(")[_sc_i]; }))", em->out);
            } else if (plan.kind == SC_INDEX_SLICE && plan.check_bounds) {
                fputs("(*({ auto _sc_s = (", em->out);
                sc_emit_expr(em, e->index.base, false, nullptr);
                fputs("); size_t _sc_i = (size_t)(", em->out);
                sc_emit_expr(em, e->index.index, false, nullptr);
                fputs("); if (_sc_i >= _sc_s.len) SC_TRAP(); &_sc_s.ptr[_sc_i]; }))", em->out);
            } else if (base_first) {
                fputs("(*({ auto _sc_a = (", em->out);
                sc_emit_expr(em, e->index.base, false, nullptr);
                fputs(plan.kind == SC_INDEX_SLICE ? ").ptr; &_sc_a[" : ") + 0; &_sc_a[", em->out);
                sc_emit_expr(em, e->index.index, false, nullptr);
                fputs("]; }))", em->out);
            } else if (plan.kind == SC_INDEX_SLICE) {
                sc_emit_expr(em, e->index.base, false, nullptr);
                fputs(".ptr[", em->out);
                sc_emit_expr(em, e->index.index, false, nullptr);
                fputc(']', em->out);
            } else {
                sc_emit_expr(em, e->index.base, false, nullptr);
                fputc('[', em->out);
                sc_emit_expr(em, e->index.index, false, nullptr);
                fputc(']', em->out);
            }
            break;
        }
        case SC_EXPR_SUBSLICE: {
            const ScType *sl_ty = (target_ty != nullptr && target_ty->kind == SC_TY_SLICE) ? target_ty : e->ty;
            char sname[128] = {};
            sc_format_slice_name(em->intern, sl_ty, sname, sizeof(sname));
            const ScType *bty = e->subslice.base->ty;
            bool capture = sc_subslice_capture_first(e);
            if (capture) {
                fputs("({ auto _sc_base = (", em->out);
                sc_emit_expr(em, e->subslice.base, false, nullptr);
                fputs(bty->kind == SC_TY_ARRAY ? ") + 0; " : "); ", em->out);
            } else fputs("({ ", em->out);
            fputs("size_t _sc_lo = (size_t)(", em->out);
            sc_emit_expr(em, e->subslice.lo, false, nullptr);
            fputs("); size_t _sc_hi = (size_t)(", em->out);
            sc_emit_expr(em, e->subslice.hi, false, nullptr);
            if (bty != nullptr && bty->kind == SC_TY_ARRAY) {
                fprintf(em->out, "); if (_sc_lo > _sc_hi || _sc_hi > %lluU) SC_TRAP(); (%s){ .ptr = &(",
                        (unsigned long long)bty->array.len, sname);
                if (capture) fputs("_sc_base", em->out);
                else sc_emit_expr(em, e->subslice.base, false, nullptr);
                fputs(")[_sc_lo], .len = _sc_hi - _sc_lo }; })", em->out);
            } else {
                fputs("); auto _sc_b = (", em->out);
                if (capture) fputs("_sc_base", em->out);
                else sc_emit_expr(em, e->subslice.base, false, nullptr);
                fprintf(em->out, "); if (_sc_lo > _sc_hi || _sc_hi > _sc_b.len) SC_TRAP(); (%s){ .ptr = _sc_b.ptr + _sc_lo, .len = _sc_hi - _sc_lo }; })",
                        sname);
            }
            break;
        }
        case SC_EXPR_INIT_LIST: {
            if (e->init_list.type != nullptr && e->ty != nullptr &&
                !(e->ty->kind == SC_TY_PRIM && e->ty->prim == SC_PRIM_VOID)) {
                fputc('(', em->out);
                sc_emit_type(em, e->ty, nullptr, false);
                fputc(')', em->out);
            }
            fputs("{ ", em->out);
            for (size_t i = 0; i < e->init_list.count; ++i) {
                if (i > 0) fputs(", ", em->out);
                const ScInitItem *item = &e->init_list.items[i];
                if (item->field_name != SC_SYM_NONE) {
                    fprintf(em->out, ".%s = ", sc_intern_str(em->intern, item->field_name));
                }
                sc_emit_sibling(em, item->value, e->init_list.count > 1, true, item->destination_type);
            }
            fputs(" }", em->out);
            break;
        }
        case SC_EXPR_ARENA_ALLOC: {
            const ScType *elem = (e->ty != nullptr && e->ty->kind == SC_TY_PTR)
                                     ? e->ty->ptr.inner
                                     : em->sema->ty_i32;
            fputs("((", em->out);
            sc_emit_base_type(em, elem);
            fprintf(em->out, " *)sc_rt_arena_alloc(&_sc_arena_%s, sizeof(",
                    sc_intern_str(em->intern, e->arena_alloc.arena_name));
            sc_emit_type(em, elem, nullptr, false);
            fputs("), alignof(", em->out);
            sc_emit_type(em, elem, nullptr, false);
            fputs(")))", em->out);
            break;
        }
        case SC_EXPR_GENERIC: /* type checking must select and erase it */
            abort();
        case SC_EXPR_DROP_FREE: {
            /* Drop glue frees as the short drop does; the place is non-null. */
            const ScExpr *place = e->drop_free.place;
            const ScType *object = place->ty->kind == SC_TY_SLICE ? nullptr : place->ty->ptr.inner;
            bool qualified = object == nullptr ? place->ty->slice.is_const_elem || place->ty->is_volatile
                                               : object->is_const || object->is_volatile;
            const char *cast = qualified ? "(void *)" : "";
            if (object == nullptr) {
                fprintf(em->out, "free(%s", cast);
                sc_emit_expr(em, place, false, nullptr);
                fputs(".ptr)", em->out);
            } else if (object->kind == SC_TY_PRIM && object->prim == SC_PRIM_VOID) {
                fprintf(em->out, "free(%s", cast);
                sc_emit_expr(em, place, false, nullptr);
                fputc(')', em->out);
            } else {
                fprintf(em->out, "SC_FREE_SIZED(%s", cast);
                sc_emit_expr(em, place, false, nullptr);
                fputs(", sizeof(*", em->out);
                sc_emit_expr(em, place, false, nullptr);
                fputs("))", em->out);
            }
            break;
        }
    }
}

static void sc_emit_stmt(ScEmitter *em, const ScStmt *s) {
    if (s == nullptr) return;
    if (em->split) sc_split_import_drops(em, &s->exit);
    switch (s->kind) {
        case SC_STMT_BLOCK: {
            sc_indent(em);
            fputs("{\n", em->out);
            em->indent++;
            if (em->flag_params != nullptr) {
                /* A function body: each flagged parameter holds its value. */
                const ScDecl *fn = em->flag_params;
                em->flag_params = nullptr;
                for (size_t p = 0; p < fn->func.param_count; ++p) {
                    if (fn->func.params[p].drop_flag) sc_emit_drop_flag_decl(em, fn->func.params[p].name, true, false);
                }
            }
            for (size_t i = 0; i < s->block.count; ++i) {
                sc_emit_stmt(em, s->block.stmts[i]);
            }
            sc_emit_exit(em, &s->exit);
            em->indent--;
            sc_indent(em);
            fputs("}\n", em->out);
            break;
        }
        case SC_STMT_VAR: {
            const ScTemporaryDrop *plan = s->var.init != nullptr ? s->var.init->temporary_drops : nullptr;
            sc_emit_temporary_decls(em, plan);
            if (s->var.init != nullptr) sc_emit_call_sequence_decls(em, s->var.init->call_sequences);
            sc_indent(em);
            if (s->var.used_at_compile_time || s->var.renamed_for_defer) fputs("[[maybe_unused]] ", em->out);
            if (s->var.is_static) fputs("static ", em->out);
            sc_emit_type(em, s->var.resolved_type, sc_intern_str(em->intern, s->var.name), false);
            if (s->var.init != nullptr) {
                fputs(" = ", em->out);
                em->static_init = s->var.is_static;
                sc_emit_expr_value(em, s->var.init, true, s->var.resolved_type);
                em->static_init = false;
            } else if (sc_type_is_owned(s->var.resolved_type)) {
                /* An owned pointer starts null; an owned slice or a droppable
                 * struct starts zeroed (`= nullptr` is not valid C for one). */
                fputs(s->var.resolved_type->kind == SC_TY_PTR ? " = nullptr" : " = {}", em->out);
            }
            fputs(";\n", em->out);
            sc_emit_temporary_drops(em, plan);
            if (s->var.drop_flag) sc_emit_drop_flag_decl(em, s->var.name, s->var.is_static || s->var.init != nullptr, s->var.is_static);
            break;
        }
        case SC_STMT_EXPR: {
            const ScStmt *overwrite = sc_overwrite_body(s);
            if (overwrite != nullptr) {
                const ScTemporaryDrop *plan = s->expr.expr->temporary_drops;
                if (plan != nullptr) {
                    sc_indent(em);
                    fputs("{\n", em->out);
                    em->indent++;
                    sc_emit_temporary_decls(em, plan);
                    sc_emit_call_sequence_decls(em, s->expr.expr->call_sequences);
                }
                sc_emit_stmt(em, overwrite);
                if (plan != nullptr) {
                    sc_emit_temporary_drops(em, plan);
                    em->indent--;
                    sc_indent(em);
                    fputs("}\n", em->out);
                }
                break;
            }
            sc_indent(em);
            fputs("(void)(", em->out);
            sc_emit_expr(em, s->expr.expr, false, nullptr);
            fputs(");\n", em->out);
            break;
        }
        case SC_STMT_IF:
            sc_indent(em);
            fputs("if (", em->out);
            sc_emit_condition(em, s->if_s.cond);
            fputs(")\n", em->out);
            sc_emit_stmt(em, s->if_s.then_br);
            if (s->if_s.else_br != nullptr) {
                sc_indent(em);
                fputs("else\n", em->out);
                sc_emit_stmt(em, s->if_s.else_br);
            }
            break;
        case SC_STMT_DO_WHILE:
            sc_indent(em);
            fputs("do\n", em->out);
            sc_emit_stmt(em, s->while_s.body);
            sc_indent(em);
            fputs("while (", em->out);
            sc_emit_condition(em, s->while_s.cond);
            fputs(");\n", em->out);
            break;
        case SC_STMT_WHILE:
            sc_indent(em);
            fputs("while (", em->out);
            sc_emit_condition(em, s->while_s.cond);
            fputs(")\n", em->out);
            sc_emit_stmt(em, s->while_s.body);
            break;
        case SC_STMT_FOR: {
            /* Statement-style initialization belongs in the surrounding block
             * when it needs temporary declarations or drops. */
            const ScStmt *init = s->for_s.init;
            const ScExpr *value = nullptr;
            if (init != nullptr) {
                if (init->kind == SC_STMT_VAR) value = init->var.init;
                else if (init->kind == SC_STMT_EXPR && sc_overwrite_body(init) != nullptr) value = init->expr.expr;
            }
            bool hoist = s->exit.count > 0 || (value != nullptr && value->temporary_drops != nullptr);
            if (hoist) {
                sc_indent(em);
                fputs("{\n", em->out);
                em->indent++;
                sc_emit_stmt(em, s->for_s.init);
            }
            sc_indent(em);
            fputs("for (", em->out);
            if (s->for_s.init != nullptr && !hoist) {
                if (s->for_s.init->kind == SC_STMT_VAR) {
                    if (s->for_s.init->var.used_at_compile_time || s->for_s.init->var.renamed_for_defer) fputs("[[maybe_unused]] ", em->out);
                    sc_emit_type(em, s->for_s.init->var.resolved_type,
                                 sc_intern_str(em->intern, s->for_s.init->var.name), false);
                    if (s->for_s.init->var.init != nullptr) {
                        fputs(" = ", em->out);
                        sc_emit_expr(em, s->for_s.init->var.init, true, s->for_s.init->var.resolved_type);
                    }
                } else if (s->for_s.init->kind == SC_STMT_EXPR) {
                    fputs("(void)(", em->out);
                    sc_emit_expr(em, s->for_s.init->expr.expr, false, nullptr);
                    fputc(')', em->out);
                }
            }
            fputs("; ", em->out);
            if (s->for_s.cond != nullptr) sc_emit_condition(em, s->for_s.cond);
            fputs("; ", em->out);
            if (s->for_s.step != nullptr) {
                fputs("(void)(", em->out);
                sc_emit_expr(em, s->for_s.step, false, nullptr);
                fputc(')', em->out);
            }
            fputs(")\n", em->out);
            sc_emit_stmt(em, s->for_s.body);
            if (hoist) {
                sc_emit_exit(em, &s->exit);
                em->indent--;
                sc_indent(em);
                fputs("}\n", em->out);
            }
            break;
        }
        case SC_STMT_RETURN: {
            if (s->ret.expr != nullptr) {
                if (s->exit.count > 0) {
                    sc_indent(em);
                    fputs("{ auto _sc_ret = ", em->out);
                    sc_emit_expr(em, s->ret.expr, true, em->return_type);
                    fputs(";\n", em->out);
                    em->indent++;
                    sc_emit_exit(em, &s->exit);
                    sc_indent(em);
                    fputs("return _sc_ret;\n", em->out);
                    em->indent--;
                    sc_indent(em);
                    fputs("}\n", em->out);
                } else {
                    sc_indent(em);
                    fputs("return ", em->out);
                    sc_emit_expr(em, s->ret.expr, true, em->return_type);
                    fputs(";\n", em->out);
                }
                break;
            }
            sc_emit_jump(em, s, "return;\n");
            break;
        }
        case SC_STMT_BREAK:
            sc_emit_jump(em, s, "break;\n");
            break;
        case SC_STMT_CONTINUE:
            sc_emit_jump(em, s, "continue;\n");
            break;
        case SC_STMT_GOTO: {
            char jump[160];
            snprintf(jump, sizeof jump, "goto %s;\n", sc_intern_str(em->intern, s->goto_s.label));
            sc_emit_jump(em, s, jump);
            break;
        }
        case SC_STMT_LABEL:
            fprintf(em->out, "%s:\n", sc_intern_str(em->intern, s->label_s.label));
            sc_emit_stmt(em, s->label_s.stmt);
            break;
        case SC_STMT_STATIC_ASSERT:
            break;
        case SC_STMT_DEFER:
            break; /* emitted where an exit plan names it */
        case SC_STMT_ARENA: {
            const char *aname = sc_intern_str(em->intern, s->arena_s.name);
            sc_indent(em);
            fputs("{\n", em->out);
            em->indent++;
            sc_indent(em);
            fprintf(em->out, "ScRtArena _sc_arena_%s = sc_rt_arena_new(4096);\n", aname);
            sc_emit_stmt(em, s->arena_s.body);
            sc_indent(em);
            fprintf(em->out, "sc_rt_arena_free(&_sc_arena_%s);\n", aname);
            em->indent--;
            sc_indent(em);
            fputs("}\n", em->out);
            break;
        }
        case SC_STMT_ARENA_RESET:
        case SC_STMT_ARENA_FREE:
            /* Free empties the chain and preserves the allocation size for a reset. */
            sc_indent(em);
            fprintf(em->out, "sc_rt_arena_free(&_sc_arena_%s);\n", sc_intern_str(em->intern, s->arena_op.name));
            break;
        case SC_STMT_SWITCH: {
            const ScExpr *condition = s->switch_s.cond;
            ScCType control = sc_ctype_promote(sc_ctype_of_expr(em->sema->target, em->sema->diag, condition));
            sc_indent(em);
            fputs("switch (", em->out);
            if (control.bit_precise) {
                fprintf(em->out, "(%s_BitInt(%u))(", control.is_u ? "unsigned " : "", control.bits);
            } else {
                fprintf(em->out, "(%sint%u_t)(", control.is_u ? "u" : "", control.bits);
            }
            sc_emit_expr(em, condition, false, nullptr);
            fputs(")) {\n", em->out);
            em->indent++;
            for (size_t ci = 0; ci < s->switch_s.case_count; ++ci) {
                const ScSwitchCase *c = &s->switch_s.cases[ci];
                sc_indent(em);
                if (c->is_default) {
                    fputs("default:\n", em->out);
                } else if (control.is_u && c->value < 0) {
                    fprintf(em->out, "case %lluULL:\n", (unsigned long long)c->value);
                } else if (c->value == INT64_MIN) {
                    fprintf(em->out, "case %s:\n", C_INT64_MIN);
                } else {
                    fprintf(em->out, "case %lld:\n", (long long)c->value);
                }
                em->indent++;
                for (size_t si = 0; si < c->stmt_count; ++si) {
                    sc_emit_stmt(em, c->stmts[si]);
                }
                if (c->fallthrough) {
                    sc_indent(em);
                    fputs("[[fallthrough]];\n", em->out);
                }
                em->indent--;
            }
            em->indent--;
            sc_indent(em);
            fputs("}\n", em->out);
            break;
        }
    }
}

/* A function definition, or only its prototype (ending in ";\n") when
 * `prototype_only`; a declaration without a body is always a prototype. */
static void sc_emit_function(ScEmitter *em, const ScDecl *d, bool prototype_only) {
    FILE *out = em->out;
    bool with_body = d->func.body != nullptr && !prototype_only;
    const ScSplitSymbol *symbol = em->split ? &em->split->symbols[sc_decl_emitted_name(d)] : nullptr;
    bool generated = symbol && symbol->generated;
    if (!generated && d->func.is_static && em->library) fputs("[[maybe_unused]] ", out);
    if (!generated && d->func.is_static) fputs("static ", out);
    if (em->split && !generated && !d->func.is_static && d->func.body)
        fputs(em->split->selected[d->name] ? sc_default_visibility : sc_hidden_visibility, out);
    if (d->func.is_extern || d->func.is_filc_extern) fputs("extern ", out);
    const char *name = symbol && symbol->temporary_name ? symbol->temporary_name
                                                       : sc_intern_str(em->intern, sc_decl_emitted_name(d));
    sc_emit_return_type(em, d->func.resolved_ret_type, name);
    fputc('(', out);
    if (d->func.param_count == 0 && !d->func.is_variadic) {
        fputs("void", out);
    } else {
        for (size_t p = 0; p < d->func.param_count; ++p) {
            if (p > 0) fputs(", ", out);
            const char *pname = d->func.params[p].name != SC_SYM_NONE
                                    ? sc_intern_str(em->intern, d->func.params[p].name)
                                    : "";
            if (d->func.body != nullptr && pname[0] != '\0') fputs("[[maybe_unused]] ", out);
            sc_emit_type(em, d->func.params[p].resolved_type, pname, true);
        }
        if (d->func.is_variadic) {
            if (d->func.param_count > 0) fputs(", ", out);
            fputs("...", out);
        }
    }
    fputc(')', out);
    if (prototype_only && d->func.body != nullptr) {
        fputs(";\n", out);
    } else if (!with_body) {
        fputs(";\n\n", out);
    } else {
        fputc('\n', out);
        em->return_type = d->func.resolved_ret_type;
        em->flag_params = d;
        sc_emit_stmt(em, d->func.body);
        fputc('\n', out);
    }
}

static bool sc_type_uses_sync(const ScType *ty) {
    if (ty == nullptr) return false;
    switch (ty->kind) {
        case SC_TY_STRUCT:
            return ty->record != nullptr && ty->record->is_runtime_builtin;
        case SC_TY_PTR:
            return sc_type_uses_sync(ty->ptr.inner);
        case SC_TY_ARRAY:
            return sc_type_uses_sync(ty->array.elem);
        case SC_TY_SLICE:
            return sc_type_uses_sync(ty->slice.elem);
        default:
            return false;
    }
}

static void sc_register_spawn(ScEmitter *em, const ScExpr *e, bool is_scoped) {
    size_t fn_idx = is_scoped ? 1 : 0;
    if (e->call.arg_count <= fn_idx) return;
    const ScType *ft = e->call.args[fn_idx]->ty;
    if (ft != nullptr && ft->kind == SC_TY_PTR) ft = ft->ptr.inner;
    if (ft == nullptr || ft->kind != SC_TY_FUNC || ft->func.param_count != 1) return;
    sc_register_slice(em, ft->func.params[0]);
    if (em->spawn_count >= em->spawn_cap) {
        size_t nc = em->spawn_cap == 0 ? 8 : em->spawn_cap * 2;
        ScThreadSpawnSite *ns = realloc(em->spawns, nc * sizeof(ScThreadSpawnSite));
        if (ns == nullptr) abort();
        em->spawns = ns;
        em->spawn_cap = nc;
    }
    size_t id = em->spawn_count++;
    em->spawns[id] = (ScThreadSpawnSite){
        .call = e,
        .fn_type = ft,
        .is_scoped = is_scoped,
        .id = em->split ? em->split->next_spawn++ : id,
        .owner = em->owner,
    };
}

static void sc_collect_spawns_expr(ScEmitter *em, const ScExpr *e) {
    if (e == nullptr) return;
    if (e->kind == SC_EXPR_CALL && sc_call_builtin(e) == SC_BI_THREAD_SPAWN) sc_register_spawn(em, e, false);
    if (e->kind == SC_EXPR_CALL && sc_call_builtin(e) == SC_BI_THREAD_SCOPE_SPAWN) sc_register_spawn(em, e, true);
    if (e->kind == SC_EXPR_SIZEOF_EXPR) sc_collect_spawns_expr(em, e->sizeof_expr.expr); /* The C23 has it too. */
    for (size_t i = 0; i < sc_operand_count(e); ++i) sc_collect_spawns_expr(em, sc_operand(e, i));
}

static void sc_collect_spawns_stmt(ScEmitter *em, const ScStmt *s) {
    if (s == nullptr) return;
    ScStmtParts parts = { .stmt = s };
    for (ScStmtPart part; sc_next_part(&parts, &part);) {
        sc_collect_spawns_expr(em, part.expr);
        sc_collect_spawns_stmt(em, part.stmt);
    }
}

static void sc_emit_thread_trampoline(ScEmitter *em, const ScThreadSpawnSite *sp) {
    FILE *out = em->out;
    const ScType *ft = sp->fn_type;
    const ScType *raw_param = ft->func.params[0];
    ScType param_ty = *raw_param;
    if (param_ty.kind == SC_TY_ARRAY) {
        param_ty = (ScType){ .kind = SC_TY_PTR, .ptr.inner = raw_param->array.elem };
    } else {
        param_ty.is_const = false;
        param_ty.is_restrict = false;
    }
    ScType fn_ptr_ty = { .kind = SC_TY_PTR, .ptr.inner = (ScType *)ft };
    bool is_void_ret = ft->func.ret != nullptr && ft->func.ret->kind == SC_TY_PRIM &&
                       ft->func.ret->prim == SC_PRIM_VOID;

    fprintf(out, "typedef struct _sc_thr_box_%zu { ", sp->id);
    sc_emit_type(em, &fn_ptr_ty, "fn", false);
    fputs("; ", out);
    sc_emit_type(em, &param_ty, "arg", false);
    fprintf(out, "; } _sc_thr_box_%zu;\n", sp->id);

    fprintf(out, "static int64_t _sc_thr_tramp_%zu(void *_sc_raw) {\n", sp->id);
    fprintf(out, "    _sc_thr_box_%zu *_sc_box = (_sc_thr_box_%zu *)_sc_raw;\n    ", sp->id, sp->id);
    sc_emit_type(em, &fn_ptr_ty, "_sc_fn", false);
    fputs(" = _sc_box->fn;\n    ", out);
    sc_emit_type(em, &param_ty, "_sc_arg", false);
    fputs(" = _sc_box->arg;\n"
          "    free(_sc_box);\n",
          out);
    if (is_void_ret) {
        fputs("    _sc_fn(_sc_arg);\n"
              "    return 0;\n",
              out);
    } else {
        fputs("    return (int64_t)_sc_fn(_sc_arg);\n", out);
    }
    fputs("}\n", out);

    if (sp->is_scoped) {
        fprintf(out, "static inline void _sc_thr_scope_spawn_%zu(struct ScThreadScope *_sc_scope, ", sp->id);
    } else {
        fprintf(out, "static inline struct ScJoinHandle _sc_thr_spawn_%zu(", sp->id);
    }
    sc_emit_type(em, &fn_ptr_ty, "_sc_fn", false);
    fputs(", ", out);
    sc_emit_type(em, &param_ty, "_sc_arg", false);
    fputs(") {\n", out);
    fprintf(out, "    _sc_thr_box_%zu *_sc_box = (_sc_thr_box_%zu *)malloc(sizeof(_sc_thr_box_%zu));\n"
                 "    if (_sc_box == nullptr) SC_TRAP();\n"
                 "    _sc_thr_box_%zu _sc_init = { .fn = _sc_fn, .arg = _sc_arg };\n"
                 "    memcpy(_sc_box, &_sc_init, sizeof(_sc_thr_box_%zu));\n",
            sp->id, sp->id, sp->id, sp->id, sp->id);
    if (sp->is_scoped) {
        fprintf(out, "    sc_thread_scope_spawn_raw(_sc_scope, _sc_thr_tramp_%zu, _sc_box);\n}\n\n", sp->id);
    } else {
        fprintf(out, "    return sc_thread_spawn_raw(_sc_thr_tramp_%zu, _sc_box);\n}\n\n", sp->id);
    }
}

static bool sc_stmt_uses_sync(const ScStmt *s) {
    if (s == nullptr) return false;
    switch (s->kind) {
        case SC_STMT_BLOCK:
            for (size_t i = 0; i < s->block.count; ++i) {
                if (sc_stmt_uses_sync(s->block.stmts[i])) return true;
            }
            return false;
        case SC_STMT_VAR:
            return sc_type_uses_sync(s->var.resolved_type);
        case SC_STMT_IF:
            return sc_stmt_uses_sync(s->if_s.then_br) || sc_stmt_uses_sync(s->if_s.else_br);
        case SC_STMT_WHILE:
        case SC_STMT_DO_WHILE:
            return sc_stmt_uses_sync(s->while_s.body);
        case SC_STMT_FOR:
            return sc_stmt_uses_sync(s->for_s.init) || sc_stmt_uses_sync(s->for_s.body);
        case SC_STMT_LABEL:
            return sc_stmt_uses_sync(s->label_s.stmt);
        case SC_STMT_DEFER:
            return sc_stmt_uses_sync(s->defer_s.body);
        case SC_STMT_ARENA:
            return sc_stmt_uses_sync(s->arena_s.body);
        case SC_STMT_SWITCH:
            for (size_t ci = 0; ci < s->switch_s.case_count; ++ci) {
                for (size_t si = 0; si < s->switch_s.cases[ci].stmt_count; ++si) {
                    if (sc_stmt_uses_sync(s->switch_s.cases[ci].stmts[si])) return true;
                }
            }
            return false;
        default:
            return false;
    }
}

/* Type definitions shared by the program and its [filc_c] bridge headers, so
 * both sides of a bridge call see one layout. */
static void sc_emit_enum_def(ScEmitter *em, const ScEnumInfo *ei) {
    FILE *out = em->out;
    fprintf(out, "enum %s : %s {\n",
            sc_intern_str(em->intern, ei->name),
            sc_prim_c_name(ei->underlying));
    for (size_t v = 0; v < ei->variant_count; ++v) {
        const ScEnumVariant *variant = &ei->variants[v];
        fprintf(out, "    %s = ", sc_intern_str(em->intern, variant->name));
        if (variant->value == INT64_MIN) fputs(C_INT64_MIN, out);
        else fprintf(out, "%lld", (long long)variant->value);
        fputs(",\n", out);
    }
    fputs("};\n\n", out);
}

static void sc_emit_record_forward(ScEmitter *em, const ScStructInfo *si) {
    fprintf(em->out, "%s %s;\n", si->is_union ? "union" : "struct", sc_intern_str(em->intern, si->name));
}

static void sc_emit_slice_elem(ScEmitter *em, const ScSliceTypeReg *sr) {
    ScType element = *sr->elem;
    element.is_const = sr->is_const_elem;
    if (element.kind != SC_TY_SLICE) element.is_volatile = sr->is_volatile_elem;
    /* Qualifiers before typeof() of an array qualify its elements. */
    if (element.kind == SC_TY_ARRAY) sc_emit_quals(em, &element);
    sc_emit_base_type(em, &element);
}

/* Library units and headers of several units may share a C file, so each slice
 * type is guarded there. The guard keeps the case of the name, because tags may
 * differ in case only. Elements without a name of their own share `any`: there a
 * second definition must have the same elements. */
static void sc_emit_slice_def(ScEmitter *em, const ScSliceTypeReg *sr) {
    FILE *out = em->out;
    const char *guard = sr->name + sizeof "sc_slice_" - 1;
    if (em->library) fprintf(out, "#ifndef SC_SLICE_%s_DEFINED\n#define SC_SLICE_%s_DEFINED\n", guard, guard);
    fprintf(out, "typedef struct %s { ", sr->name);
    sc_emit_slice_elem(em, sr);
    fprintf(out, " *ptr; size_t len; } %s;\n", sr->name);
    if (!em->library) return;
    if (strcmp(guard + strlen(sc_qualifier_part(sr->is_const_elem, sr->is_volatile_elem)), "any") == 0) {
        fprintf(out, "#else\nstatic_assert(_Generic(((%s *)nullptr)->ptr, ", sr->name);
        sc_emit_slice_elem(em, sr);
        fprintf(out, " *: true, default: false), \"%s has other elements in an earlier header\");\n", sr->name);
    }
    fputs("#endif\n", out);
}

/* Includes C-ABI transparent tagged unions. */
static void sc_emit_record_def(ScEmitter *em, const ScStructInfo *si) {
    FILE *out = em->out;
    const char *tag = sc_intern_str(em->intern, si->name);
    fprintf(out, "struct %s%s {\n", si->is_packed ? "[[gnu::packed]] " : "", tag);
    bool in_union = false;
    for (size_t f = 0; f < si->field_count; ++f) {
        if (si->fields[f].is_union_variant && !in_union) {
            fputs("    union {\n", out);
            in_union = true;
        } else if (!si->fields[f].is_union_variant && in_union) {
            fputs("    };\n", out);
            in_union = false;
        }
        fputs(in_union ? "        " : "    ", out);
        const char *fname = si->fields[f].name == SC_SYM_NONE ? "" : sc_intern_str(em->intern, si->fields[f].name);
        sc_emit_type(em, si->fields[f].type, fname, false);
        if (si->fields[f].is_bitfield) {
            fprintf(out, " : %u", (unsigned)si->fields[f].bit_width);
        }
        fputs(";\n", out);
    }
    if (in_union) {
        fputs("    };\n", out);
    }
    fputs("};\n\n", out);
    if (si->is_packed) {
        fprintf(out, "static_assert(sizeof(struct %s) == %llu && alignof(struct %s) == %u, "
                     "\"packed record size or alignment mismatch\");\n",
                tag, (unsigned long long)si->byte_size, tag, (unsigned)si->byte_align);
        for (size_t f = 0; f < si->field_count; ++f) {
            fprintf(out, "static_assert(offsetof(struct %s, %s) == %llu, \"packed field offset mismatch\");\n",
                    tag, sc_intern_str(em->intern, si->fields[f].name), (unsigned long long)si->fields[f].byte_offset);
        }
        fputc('\n', out);
    }
}

/* Collects the slice types and thread spawns of the unit, so their C structs
 * and trampolines can come first. Returns whether it needs sync.h. */
static bool sc_collect_unit(ScEmitter *em, const ScTranslationUnit *tu) {
    const ScSemaContext *sema = em->sema;
    bool uses_sync = false;
    for (size_t i = 0; i < sema->struct_count; ++i) {
        const ScStructInfo *record = sema->structs[i];
        for (size_t f = 0; f < record->field_count; ++f) {
            sc_register_slice(em, record->fields[f].type);
            uses_sync |= sc_type_uses_sync(record->fields[f].type);
        }
    }
    for (size_t i = 0; i < tu->decl_count; ++i) {
        const ScDecl *d = tu->decls[i];
        if (em->split && d->tu_id != em->owner) {
            em->owner = d->tu_id;
            em->split->next_literal = em->split->next_spawn = 0;
        }
        if (d->kind == SC_DECL_FUNC) {
            sc_register_slice(em, d->func.resolved_ret_type);
            uses_sync |= sc_type_uses_sync(d->func.resolved_ret_type);
            for (size_t p = 0; p < d->func.param_count; ++p) {
                sc_register_slice(em, d->func.params[p].resolved_type);
                uses_sync |= sc_type_uses_sync(d->func.params[p].resolved_type);
            }
            sc_collect_slices_stmt(em, d->func.body);
            sc_collect_spawns_stmt(em, d->func.body);
            uses_sync |= sc_stmt_uses_sync(d->func.body);
        } else if (d->kind == SC_DECL_GLOBAL) {
            sc_register_slice(em, d->global.resolved_type);
            uses_sync |= sc_type_uses_sync(d->global.resolved_type);
            sc_collect_slices_expr(em, d->global.init);
        }
    }
    return uses_sync || em->spawn_count > 0;
}

/* The types some function signatures reach. A [filc_c] bridge header leaves
 * records opaque that its package must not see; a library header (null abi)
 * defines every record it reaches. */
typedef struct ScReachedRecord {
    const ScStructInfo *info;
    bool defined; /* False: only a forward declaration is emitted. */
} ScReachedRecord;

typedef struct ScReachedTypes {
    ScEmitter *em;
    const ScFilcBridgeAbi *abi; /* The bridge, whose sources of `package` see the types. */
    uint32_t package;
    ScReachedRecord *records;
    size_t record_count;
    size_t record_cap;
    const ScEnumInfo **enums;
    size_t enum_count;
    size_t enum_cap;
    bool uses_ssize;
} ScReachedTypes;

static bool sc_bridge_owns_tu(const ScFilcBridgeAbi *abi, uint32_t package, uint32_t tu_id) {
    return tu_id < abi->tu->tu_count && abi->tu_packages[tu_id] == package;
}

/* Tags from every package share one namespace, and merging keeps a single
 * definition. The declarations as parsed still tell which packages saw it. */
static bool sc_bridge_sees_definition(const ScReachedTypes *types, const ScStructInfo *record) {
    for (size_t i = 0; i < types->abi->parsed_decl_count; ++i) {
        const ScDecl *d = types->abi->parsed_decls[i];
        if (d->kind == SC_DECL_STRUCT && !d->record.is_forward && d->name == record->name &&
            sc_bridge_owns_tu(types->abi, types->package, d->tu_id)) return true;
    }
    return false;
}

/* Runtime records such as ScMutex are defined in sync.h, which a bridge does
 * not include, so a record holding one stays opaque. */
static bool sc_bridge_can_define(const ScStructInfo *record) {
    if (record->value_nesting_depth == 0 || record->is_runtime_builtin) return false;
    for (size_t f = 0; f < record->field_count; ++f) {
        const ScType *ty = record->fields[f].type;
        while (ty->kind == SC_TY_ARRAY) ty = ty->array.elem;
        if (ty->kind == SC_TY_STRUCT && !sc_bridge_can_define(ty->record)) return false;
    }
    return true;
}

static bool sc_reached_is_defined(const ScReachedTypes *types, const ScStructInfo *record, bool by_value) {
    if (types->abi == nullptr) return record->value_nesting_depth != 0;
    return sc_bridge_can_define(record) && (by_value || sc_bridge_sees_definition(types, record));
}

static size_t sc_reached_record_slot(ScReachedTypes *types, const ScStructInfo *record) {
    for (size_t i = 0; i < types->record_count; ++i) {
        if (types->records[i].info == record) return i;
    }
    if (types->record_count >= types->record_cap) {
        size_t nc = types->record_cap == 0 ? 8 : types->record_cap * 2;
        ScReachedRecord *nr = realloc(types->records, nc * sizeof *nr);
        if (nr == nullptr) abort();
        types->records = nr;
        types->record_cap = nc;
    }
    types->records[types->record_count] = (ScReachedRecord){ .info = record };
    return types->record_count++;
}

static void sc_reach_enum(ScReachedTypes *types, const ScEnumInfo *info) {
    for (size_t i = 0; i < types->enum_count; ++i) {
        if (types->enums[i] == info) return;
    }
    if (types->enum_count >= types->enum_cap) {
        size_t nc = types->enum_cap == 0 ? 8 : types->enum_cap * 2;
        const ScEnumInfo **ne = realloc(types->enums, nc * sizeof *ne);
        if (ne == nullptr) abort();
        types->enums = ne;
        types->enum_cap = nc;
    }
    types->enums[types->enum_count++] = info;
}

/* `by_value`: the C declaration needs the complete type, not only its tag. */
static void sc_reach_type(ScReachedTypes *types, const ScType *ty, bool by_value) {
    if (ty == nullptr) return;
    switch (ty->kind) {
        case SC_TY_PRIM:
            types->uses_ssize |= ty->prim == SC_PRIM_ISIZE;
            break;
        case SC_TY_ENUM:
            sc_reach_enum(types, ty->enum_info);
            break;
        case SC_TY_STRUCT: {
            const ScStructInfo *record = ty->record;
            size_t slot = sc_reached_record_slot(types, record);
            if (types->records[slot].defined || !sc_reached_is_defined(types, record, by_value)) break;
            types->records[slot].defined = true;
            for (size_t f = 0; f < record->field_count; ++f) sc_reach_type(types, record->fields[f].type, true);
            break;
        }
        case SC_TY_PTR:
            sc_reach_type(types, ty->ptr.inner, false);
            break;
        case SC_TY_ARRAY:
            sc_reach_type(types, ty->array.elem, true);
            break;
        case SC_TY_SLICE:
            sc_register_slice(types->em, ty);
            sc_reach_type(types, ty->slice.elem, false);
            break;
        case SC_TY_FUNC:
            sc_reach_type(types, ty->func.ret, true);
            for (size_t p = 0; p < ty->func.param_count; ++p) sc_reach_type(types, ty->func.params[p], true);
            break;
        default:
            break;
    }
}

static bool sc_reaches_enum(const ScReachedTypes *types, const ScEnumInfo *info) {
    for (size_t i = 0; i < types->enum_count; ++i) {
        if (types->enums[i] == info) return true;
    }
    return false;
}

static bool sc_reaches_record(const ScReachedTypes *types, const ScStructInfo *record) {
    for (size_t i = 0; i < types->record_count; ++i) {
        if (types->records[i].info == record) return true;
    }
    return false;
}

static bool sc_reaches_slice(const ScReachedTypes *types, const ScSliceTypeReg *slice) {
    for (size_t i = 0; i < types->em->slice_count; ++i) {
        if (strcmp(types->em->slices[i].name, slice->name) == 0) return true;
    }
    return false;
}

/* The slices that need the unit's first `records` records and no later one. */
static void sc_emit_slice_defs(ScEmitter *em, const ScReachedTypes *only, size_t records) {
    bool any_slice = false;
    for (size_t i = 0; i < em->slice_count; ++i) {
        if (em->slices[i].records_before != records) continue;
        if (only != nullptr && sc_reaches_slice(only, &em->slices[i]) == em->internal_types) continue;
        sc_emit_slice_def(em, &em->slices[i]);
        any_slice = true;
    }
    if (any_slice) fputc('\n', em->out);
}

/* Enum, slice and record definitions, in an order that respects by-value
 * nesting: all of the unit's, or only those in `only` if it is not null. */
static void sc_emit_unit_types(ScEmitter *em, const ScReachedTypes *only) {
    const ScSemaContext *sema = em->sema;
    for (size_t i = 0; i < sema->enum_count; ++i) {
        if (!only || sc_reaches_enum(only, sema->enums[i]) != em->internal_types) sc_emit_enum_def(em, sema->enums[i]);
    }

    for (size_t i = 0; i < sema->struct_count; ++i) {
        const ScStructInfo *si = sema->structs[i];
        if ((si->completion_order != 0 || (em->split && !si->is_runtime_builtin)) &&
            (!only || sc_reaches_record(only, si) != em->internal_types)) sc_emit_record_forward(em, si);
    }

    sc_emit_slice_defs(em, only, 0);
    for (size_t i = 0; i < sema->struct_count; ++i) {
        const ScStructInfo *si = sema->structs[i];
        if (si->value_nesting_depth != 0 && (!only || sc_reaches_record(only, si) != em->internal_types))
            sc_emit_record_def(em, si);
        sc_emit_slice_defs(em, only, i + 1);
    }
}

static void sc_emit_global(ScEmitter *em, const ScDecl *d, bool declaration) {
    FILE *out = em->out;
    if (d->global.is_static) fputs("[[maybe_unused]] static ", out);
    else if (em->split) fputs(sc_hidden_visibility, out);
    if (declaration) fputs("extern ", out);
    if (d->global.is_thread_local) fputs("thread_local ", out);
    if (d->global.is_atomic) fputs("_Atomic ", out);
    sc_emit_type(em, d->global.resolved_type, sc_intern_str(em->intern, sc_decl_emitted_name(d)), false);
    if (!declaration && d->global.init) {
        fputs(" = ", out);
        em->static_init = true;
        sc_emit_expr(em, d->global.init, false, d->global.resolved_type);
        em->static_init = false;
    }
    fputs(";\n\n", out);
}

bool sc_emit_c23(const ScInterner *intern,
                 const ScSemaContext *sema,
                 const ScTranslationUnit *tu,
                 const ScEmitOptions *opts,
                 FILE *out) {
    ScEmitter em = {
        .intern = intern,
        .sema = sema,
        .opts = opts,
        .out = out,
        .library = opts->library,
    };
    bool uses_sync = sc_collect_unit(&em, tu);

    fputs("/* Generated by safec23 (Backend A: Optimizing C23 Emitter) */\n", out);
    if (uses_sync) {
        fputs("#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE) && !defined(_XOPEN_SOURCE) && !defined(_GNU_SOURCE)\n"
              "#define _POSIX_C_SOURCE 200809L\n"
              "#endif\n",
              out);
    }
    fputs("#include \"safec23.h\"\n"
          "#include \"arena.h\"\n",
          out);
    if (uses_sync) {
        fputs("#include \"sync.h\"\n", out);
    }
    fputs("#include <math.h>\n", out);
    if (!em.library) fputs("#include <stdbool.h>\n", out); /* bool is a C23 keyword. */
    fputs("#include <stdckdint.h>\n"
          "#include <stddef.h>\n"
          "#include <stdint.h>\n"
          "#include <stdio.h>\n"
          "#include <stdlib.h>\n\n",
          out);

    sc_emit_unit_types(&em, nullptr);
    sc_emit_bytes_arrays(&em);

    /* Drop glue prototypes, all before any body, so glue for mutually
     * recursive types can call each other in any declaration order. */
    for (size_t i = 0; i < sema->glue_count; ++i) sc_emit_function(&em, sema->glue[i].with_frees, true);
    if (sema->glue_count > 0) fputc('\n', out);

    /* Type-safe thread spawn trampolines (MSC-019) */
    for (size_t i = 0; i < em.spawn_count; ++i) {
        sc_emit_thread_trampoline(&em, &em.spawns[i]);
    }

    /* Emit globals and functions */
    for (size_t i = 0; i < tu->decl_count; ++i) {
        const ScDecl *d = tu->decls[i];
        if (d->kind == SC_DECL_GLOBAL) {
            sc_emit_global(&em, d, false);
        } else if (d->kind == SC_DECL_FUNC) {
            sc_emit_function(&em, d, false);
        }
    }

    /* Drop glue bodies come last: they call destructors defined above. */
    for (size_t i = 0; i < sema->glue_count; ++i) sc_emit_function(&em, sema->glue[i].with_frees, false);

    free(em.spawns);
    free(em.bytes);
    free(em.slices);
    return true;
}

static bool sc_library_exports(const ScDecl *d, const bool *selected) {
    return d->kind == SC_DECL_FUNC && d->func.body != nullptr && !d->func.is_static &&
           (selected == nullptr || selected[d->name]);
}

static void sc_library_types(ScReachedTypes *types, const ScTranslationUnit *tu, const bool *selected) {
    for (size_t i = 0; i < tu->decl_count; ++i) {
        const ScDecl *d = tu->decls[i];
        if (!sc_library_exports(d, selected)) continue;
        sc_reach_type(types, d->func.resolved_ret_type, true);
        for (size_t p = 0; p < d->func.param_count; ++p) sc_reach_type(types, d->func.params[p].resolved_type, true);
    }
}

/* A function-only list authorizes layouts through its API headers. A
 * forward declaration there cannot authorize a private definition. */
static bool sc_public_tag(const ScTranslationUnit *tu, const bool *selected, ScDeclKind kind, ScSymId name) {
    for (size_t i = 0; i < tu->decl_count; ++i) {
        const ScDecl *tag = tu->decls[i];
        if (tag->kind != kind || tag->name != name || tag->span.file_id == tag->tag_input) continue;
        for (size_t j = 0; j < tu->decl_count; ++j) {
            const ScDecl *d = tu->decls[j];
            if (d->kind == SC_DECL_FUNC && selected[d->name] && !d->func.is_static &&
                d->func.body == nullptr && d->span.file_id == tag->span.file_id) return true;
        }
    }
    return false;
}

ScSymId sc_library_private_type(const ScSemaContext *sema, const ScTranslationUnit *tu, const bool *selected) {
    ScEmitter reached = { .intern = sema->intern, .sema = sema };
    ScReachedTypes types = { .em = &reached };
    sc_library_types(&types, tu, selected);
    ScSymId hidden = SC_SYM_NONE;
    for (size_t i = 0; i < types.record_count && hidden == SC_SYM_NONE; ++i) {
        const ScStructInfo *r = types.records[i].info;
        if (!r->is_runtime_builtin && !sc_public_tag(tu, selected, SC_DECL_STRUCT, r->name)) hidden = r->name;
    }
    for (size_t i = 0; i < types.enum_count && hidden == SC_SYM_NONE; ++i) {
        ScSymId name = types.enums[i]->name;
        if (!sc_public_tag(tu, selected, SC_DECL_ENUM, name)) hidden = name;
    }
    free(types.records);
    free(types.enums);
    free(reached.slices);
    return hidden;
}

bool sc_emit_library_header(const ScInterner *intern,
                            const ScSemaContext *sema,
                            const ScTranslationUnit *tu,
                            const bool *selected,
                            const char *guard,
                            FILE *out) {
    ScEmitter em = { .intern = intern, .sema = sema, .out = out, .library = true };
    (void)sc_collect_unit(&em, tu); /* Keeps the unit's order of slice types. */

    ScEmitter reached = { .intern = intern, .sema = sema };
    ScReachedTypes types = { .em = &reached };
    sc_library_types(&types, tu, selected);
    bool uses_sync = false;
    for (size_t i = 0; i < types.record_count; ++i) uses_sync |= types.records[i].info->is_runtime_builtin;

    fprintf(out, "/* Generated by safec23: C ABI of a Safe C23 library unit. */\n"
                 "#ifndef %s\n"
                 "#define %s\n\n"
                 "#include \"safec23.h\"\n",
            guard, guard);
    if (uses_sync) fputs("#include \"sync.h\"\n", out);
    fputs("#include <stddef.h>\n"
          "#include <stdint.h>\n\n",
          out);
    sc_emit_unit_types(&em, &types);
    for (size_t i = 0; i < tu->decl_count; ++i) {
        if (sc_library_exports(tu->decls[i], selected)) sc_emit_function(&em, tu->decls[i], true);
    }
    fprintf(out, "\n#endif /* %s */\n", guard);

    free(types.records);
    free(types.enums);
    free(reached.slices);
    free(em.spawns);
    free(em.bytes);
    free(em.slices);
    return ferror(out) == 0;
}

static bool sc_bridge_exports(const ScFilcBridgeAbi *abi, uint32_t package, const ScDecl *d) {
    return d->kind == SC_DECL_FUNC && d->func.body == nullptr && d->func.is_filc_extern &&
           d->func.resolved_signature != nullptr && d->func.resolved_signature->func.is_filc_extern &&
           sc_bridge_owns_tu(abi, package, d->tu_id);
}

bool sc_emit_filc_bridge_header(const ScFilcBridgeAbi *abi, uint32_t package, FILE *out) {
    const ScSemaContext *sema = abi->sema;
    ScEmitter em = { .intern = abi->intern, .sema = sema, .out = out };
    ScReachedTypes types = { .em = &em, .abi = abi, .package = package };
    for (size_t i = 0; i < abi->tu->decl_count; ++i) {
        const ScDecl *d = abi->tu->decls[i];
        if (sc_bridge_exports(abi, package, d)) sc_reach_type(&types, d->func.resolved_signature, true);
    }

    /* The header is force-included ahead of the bridge's own first line.
     * glibc fixes its feature macros at the first system header, so its guard
     * is reopened for a bridge that then defines _GNU_SOURCE or similar. */
    fputs("/* Generated by safec23: C ABI of this package's [[sc::filc_extern]] functions. */\n"
          "#ifndef SC_FILC_BRIDGE_H\n"
          "#define SC_FILC_BRIDGE_H\n\n"
          "#include <stdint.h>\n"
          "#include <stddef.h>\n"
          "#undef _FEATURES_H\n\n",
          out);
    if (types.uses_ssize) fputs("typedef ptrdiff_t ssize_t;\n\n", out);

    /* Definitions keep the program's order, which respects by-value nesting. */
    for (size_t i = 0; i < sema->enum_count; ++i) {
        for (size_t k = 0; k < types.enum_count; ++k) {
            if (types.enums[k] == sema->enums[i]) sc_emit_enum_def(&em, sema->enums[i]);
        }
    }
    for (size_t k = 0; k < types.record_count; ++k) sc_emit_record_forward(&em, types.records[k].info);
    for (size_t i = 0; i < em.slice_count; ++i) {
        if (em.slices[i].records_before == 0) sc_emit_slice_def(&em, &em.slices[i]);
    }
    if (types.record_count > 0 || em.slice_count > 0) fputc('\n', out);
    for (size_t i = 0; i < sema->struct_count; ++i) {
        if (i > 0) sc_emit_slice_defs(&em, nullptr, i);
        for (size_t k = 0; k < types.record_count; ++k) {
            if (types.records[k].info == sema->structs[i] && types.records[k].defined) {
                sc_emit_record_def(&em, sema->structs[i]);
            }
        }
    }
    if (sema->struct_count > 0) sc_emit_slice_defs(&em, nullptr, sema->struct_count);

    /* A prototype repeated by several sources of the package is emitted each
     * time, so the C compiler also rejects sources that disagree. */
    for (size_t i = 0; i < abi->tu->decl_count; ++i) {
        const ScDecl *d = abi->tu->decls[i];
        if (sc_bridge_exports(abi, package, d)) sc_emit_function(&em, d, false);
    }
    fputs("#endif /* SC_FILC_BRIDGE_H */\n", out);

    free(types.records);
    free(types.enums);
    free(em.slices);
    return ferror(out) == 0;
}

/* Split libraries retain the single checked program. Buffer bodies before
 * choosing linkage so that even a late edge in a cycle updates both the
 * prototype and the definition. No traversal of a second, approximate AST. */
typedef struct ScSplitBody {
    char *data;
    size_t size;
} ScSplitBody;

static bool sc_split_render(ScEmitter *em, ScSplitBody *body, const ScDecl *d, uint32_t owner) {
    em->owner = owner;
    em->out = open_memstream(&body->data, &body->size);
    if (!em->out) return false;
    sc_emit_function(em, d, false);
    bool ok = !ferror(em->out) && fflush(em->out) == 0;
    return fclose(em->out) == 0 && ok;
}

static bool sc_split_bodies(ScEmitter *em, ScSplitBody *bodies, ScSplitBody *glue) {
    const ScTranslationUnit *tu = em->split->tu;
    const ScSemaContext *sema = em->sema;
    ScSplitSymbol *symbols = em->split->symbols;
    for (size_t i = 0; i < sema->glue_count; ++i) {
        const ScDropGlue *g = &sema->glue[i];
        const ScDecl *d = g->with_frees;
        /* The canonical sort precedes tag merging, so the retained complete
         * record is the lexicographically first defining module. */
        bool whole = g->record->glue_name == d->name;
        symbols[d->name] = (ScSplitSymbol){ .decl = d, .generated = true,
            .owner = whole ? g->record->decl_tu_id : UINT32_MAX };
    }
    for (size_t i = 0; i < tu->decl_count; ++i) {
        const ScDecl *d = tu->decls[i];
        if (d->kind != SC_DECL_FUNC || !d->func.is_static || !d->func.body) continue;
        ScSymId id = sc_decl_emitted_name(d);
        for (size_t j = 0; j < sema->struct_count; ++j) {
            const ScStructInfo *r = sema->structs[j];
            if (r->drop_fn == id || r->drop_ptr_fn == id)
                symbols[id] = (ScSplitSymbol){ .decl = d, .owner = d->tu_id };
        }
    }
    for (size_t i = 0; i < tu->decl_count; ++i) {
        const ScDecl *d = tu->decls[i];
        if (d->kind == SC_DECL_FUNC && d->func.body && !sc_split_render(em, &bodies[i], d, d->tu_id)) return false;
    }
    for (size_t i = 0; i < sema->glue_count; ++i) {
        const ScDecl *d = sema->glue[i].with_frees;
        uint32_t owner = symbols[d->name].owner;
        if (owner >= tu->tu_count || !sc_split_render(em, &glue[i], d, owner)) return false;
    }
    return true;
}

static void sc_split_forward(ScEmitter *em, const ScSplitSymbol *sym, bool prototype) {
    /* A private drop has already passed the checked, single-pointer, void
     * destructor contract. Retain that exact parameter type at the boundary. */
    fprintf(em->out, "%svoid %s(", sc_hidden_visibility, sym->forward);
    sc_emit_type(em, sym->decl->func.params[0].resolved_type, "_sc_arg", true);
    if (prototype) fputs(");\n", em->out);
    else fprintf(em->out, ") { %s(_sc_arg); }\n", sc_intern_str(em->intern, sc_decl_emitted_name(sym->decl)));
}

static void sc_split_types(ScEmitter *em, const ScReachedTypes *public, bool sync) {
    FILE *out = em->out;
    fputs("#ifndef SC_SELFHOST_TYPES_H\n#define SC_SELFHOST_TYPES_H\n", out);
    if (sync)
        fputs("#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE) && !defined(_XOPEN_SOURCE) && !defined(_GNU_SOURCE)\n"
              "#define _POSIX_C_SOURCE 200809L\n#endif\n", out);
    fputs("#include \"safec23.h\"\n#include <stddef.h>\n#include <stdint.h>\n", out);
    for (size_t i = 0; i < public->record_count; ++i) {
        if (public->records[i].info->is_runtime_builtin) {
            fputs("#include \"sync.h\"\n", out);
            break;
        }
    }
    sc_emit_unit_types(em, public);
    for (size_t i = 0; i < public->record_count; ++i) {
        const ScStructInfo *r = public->records[i].info;
        if (!r->value_nesting_depth || r->is_runtime_builtin || r->is_packed) continue;
        const char *name = sc_intern_str(em->intern, r->name);
        fprintf(out, "static_assert(sizeof(struct %s) == %llu && alignof(struct %s) == %u);\n",
                name, (unsigned long long)r->byte_size, name, (unsigned)r->byte_align);
        for (size_t j = 0; j < r->field_count; ++j) {
            const ScStructField *f = &r->fields[j];
            if (!f->is_bitfield && f->name != SC_SYM_NONE)
                fprintf(out, "static_assert(offsetof(struct %s, %s) == %llu);\n", name,
                        sc_intern_str(em->intern, f->name), (unsigned long long)f->byte_offset);
        }
    }
    for (size_t i = 0; i < public->em->slice_count; ++i) {
        const char *name = public->em->slices[i].name;
        fprintf(out, "static_assert(sizeof(%s) == %u && alignof(%s) == %u && offsetof(%s, len) == %u);\n",
                name, 2 * em->sema->target->ptr_size, name, em->sema->target->ptr_align, name, em->sema->target->ptr_size);
    }
    fputs("#endif\n", out);
}

static void sc_split_headers(ScEmitter *em, const ScReachedTypes *public, bool sync, FILE *internal,
                             const ScLibraryPartition *modules) {
    const ScTranslationUnit *tu = em->split->tu;
    const bool *selected = em->split->selected;
    sc_split_types(em, public, sync);
    fputs("#ifndef SC_SELFHOST_INTERNAL_H\n#define SC_SELFHOST_INTERNAL_H\n", internal);
    for (uint32_t m = 0; m < tu->tu_count; ++m) {
        fprintf(internal, "#include \"%s\"\n", modules[m].header_name);
        em->out = modules[m].header;
        const char *guard = sc_split_id(em->sema->arena, "SC_SELFHOST_MODULE_", tu->module_ids[m]);
        fprintf(em->out, "#ifndef %s\n#define %s\n#include \"selfhost_types.h\"\n", guard, guard);
        for (size_t i = 0; i < tu->decl_count; ++i) {
            const ScDecl *d = tu->decls[i];
            if (d->tu_id == m && sc_library_exports(d, selected)) sc_emit_function(em, d, true);
        }
        fputs("#endif\n", em->out);
    }
    em->out = internal;
    fputs("#include \"arena.h\"\n#include <math.h>\n", internal);
    if (sync) fputs("#include \"sync.h\"\n", internal);
    em->internal_types = true;
    sc_emit_unit_types(em, public);
    em->internal_types = false;
    for (size_t i = 0; i < em->bytes_count; ++i) {
        const ScSplitLiteral *lit = &em->split->literals[em->bytes[i]];
        if (lit->shared) fprintf(internal, "%sextern const uint8_t %s[];\n", sc_hidden_visibility, lit->name);
    }
    for (size_t i = 0; i < tu->decl_count; ++i) {
        const ScDecl *d = tu->decls[i];
        if (d->kind == SC_DECL_GLOBAL && !d->global.is_static) sc_emit_global(em, d, true);
        if (d->kind != SC_DECL_FUNC) continue;
        if (d->func.is_static) {
            const ScSplitSymbol *sym = &em->split->symbols[sc_decl_emitted_name(d)];
            if (sym->forward && d == sym->decl) sc_split_forward(em, sym, true);
        } else if (!selected[d->name] && (d->func.body || !d->func.resolved_signature->func.has_body)) {
            sc_emit_function(em, d, true);
        }
    }
    for (size_t i = 0; i < em->sema->glue_count; ++i) {
        const ScDecl *d = em->sema->glue[i].with_frees;
        if (!em->split->symbols[d->name].shared) continue;
        fputs(sc_hidden_visibility, internal);
        sc_emit_function(em, d, true);
    }
    fputs("#endif\n", internal);
}

static void sc_split_source(ScEmitter *em, const ScSplitBody *bodies, const ScSplitBody *glue) {
    const ScTranslationUnit *tu = em->split->tu;
    FILE *out = em->out;
    fputs("#include \"selfhost_internal.h\"\n", out);
    for (ScDropAlias *a = em->split->aliases[em->owner]; a; a = a->next) {
        const ScDecl *d = a->symbol->decl;
        fprintf(out, "#define %s %s\n", sc_intern_str(em->intern, sc_decl_emitted_name(d)), a->symbol->forward);
    }
    sc_emit_bytes_arrays(em);
    for (size_t i = 0; i < em->sema->glue_count; ++i) {
        const ScDecl *d = em->sema->glue[i].with_frees;
        const ScSplitSymbol *sym = &em->split->symbols[d->name];
        if (sym->owner == em->owner && !sym->shared) {
            fputs("[[maybe_unused]] static ", out);
            sc_emit_function(em, d, true);
        }
    }
    for (size_t i = 0; i < em->spawn_count; ++i)
        if (em->spawns[i].owner == em->owner) sc_emit_thread_trampoline(em, &em->spawns[i]);
    for (size_t i = 0; i < tu->decl_count; ++i) {
        const ScDecl *d = tu->decls[i];
        if (d->tu_id != em->owner) continue;
        if (d->kind == SC_DECL_GLOBAL) sc_emit_global(em, d, false);
        if (d->kind != SC_DECL_FUNC) continue;
        if (d->func.body) {
            fwrite(bodies[i].data, 1, bodies[i].size, out);
            const ScSplitSymbol *sym = &em->split->symbols[sc_decl_emitted_name(d)];
            if (sym->forward) sc_split_forward(em, sym, false);
        } else if (d->func.is_static) sc_emit_function(em, d, true);
    }
    for (size_t i = 0; i < em->sema->glue_count; ++i) {
        const ScDecl *d = em->sema->glue[i].with_frees;
        const ScSplitSymbol *sym = &em->split->symbols[d->name];
        if (sym->owner != em->owner) continue;
        fputs(sym->shared ? sc_hidden_visibility : "[[maybe_unused]] static ", out);
        fwrite(glue[i].data, 1, glue[i].size, out);
    }
}

bool sc_emit_library_split(const ScSemaContext *sema, const ScTranslationUnit *tu, const ScEmitOptions *opts,
                           const bool *selected, FILE *types, FILE *internal, const ScLibraryPartition *modules) {
    size_t count = (size_t)sema->intern->count + 1;
    ScSplitPlan split = {
        .tu = tu, .selected = selected,
        .temporary_counts = sc_arena_alloc_array(sema->arena, size_t, tu->tu_count),
        .aliases = sc_arena_alloc_array(sema->arena, ScDropAlias *, tu->tu_count),
        .symbols = sc_arena_alloc_array(sema->arena, ScSplitSymbol, count),
        .literals = sc_arena_alloc_array(sema->arena, ScSplitLiteral, count),
    };
    ScEmitter em = { .intern = sema->intern, .sema = sema, .opts = opts, .library = true, .split = &split };
    bool sync = sc_collect_unit(&em, tu);
    ScEmitter reached = { .intern = sema->intern, .sema = sema };
    ScReachedTypes public = { .em = &reached };
    sc_library_types(&public, tu, selected);
    ScSplitBody *bodies = sc_arena_alloc_array(sema->arena, ScSplitBody, tu->decl_count);
    ScSplitBody *glue = sc_arena_alloc_array(sema->arena, ScSplitBody, sema->glue_count);
    bool ok = sc_split_bodies(&em, bodies, glue);
    if (ok) {
        em.out = types;
        sc_split_headers(&em, &public, sync, internal, modules);
        for (uint32_t m = 0; m < tu->tu_count; ++m) {
            em.out = modules[m].source;
            em.owner = m;
            sc_split_source(&em, bodies, glue);
        }
    }
    for (size_t i = 0; i < tu->decl_count; ++i) free(bodies[i].data);
    for (size_t i = 0; i < sema->glue_count; ++i) free(glue[i].data);
    free(public.records);
    free(public.enums);
    free(reached.slices);
    free(em.spawns);
    free(em.bytes);
    free(em.slices);
    return ok;
}
