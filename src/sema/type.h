#ifndef SC_SEMA_TYPE_H
#define SC_SEMA_TYPE_H

#include "common/intern.h"
#include "front/ast.h"

#include <stddef.h>
#include <stdint.h>

typedef enum ScTypeKind : uint8_t {
    SC_TY_ERROR = 0,
    SC_TY_PRIM,
    SC_TY_STRUCT,
    SC_TY_ENUM,
    SC_TY_PTR,
    SC_TY_ARRAY,
    SC_TY_SLICE,
    SC_TY_BITINT,
    SC_TY_NULLPTR,
    SC_TY_FUNC,
} ScTypeKind;

typedef struct ScEnumInfo {
    ScSymId name;
    ScPrimKind underlying;
    ScEnumVariant *variants;
    size_t variant_count;
} ScEnumInfo;

typedef struct ScStructField {
    ScSymId name;
    ScType *type;
    uint32_t index;
    uint64_t byte_offset;
    bool is_union_variant;
    ScSymId when_variant;
    int64_t when_val;
    bool is_count_locked; /* Q10: symmetric lock on counted_by/sized_by ptr & len */
    bool is_bitfield;     /* M5b: C23 bitfield member */
    uint8_t bit_width;    /* bitfield width in bits (0 = zero-width separator) */
    uint64_t bit_offset;  /* bitfield position in bits from the start of the struct */
} ScStructField;

typedef struct ScStructInfo {
    ScSymId name;
    ScStructField *fields;
    size_t field_count;
    uint64_t byte_size;
    uint32_t byte_align;
    uint32_t explicit_align;
    uint32_t value_nesting_depth;
    size_t completion_order; /* for an explicitly forwarded tag, SIZE_MAX if opaque */
    bool is_packed;
    bool has_padding;
    bool layout_computed;
    bool is_union;
    bool is_tagged_union;
    ScSymId tagged_by;
    uint32_t tag_field_idx;
    bool has_owned_fields;
    bool has_owning_array;
    bool has_reference_fields;
    bool has_const_member; /* such a record cannot be assigned as a whole (C 6.3.2.1p1) */
    bool is_cell;
    bool is_interior_mutable;
    bool is_mutex;
    bool holds_mutex; /* a mutex is in a value of this type: the value stays where it was initialized (ADR 0010) */
    bool is_lock_guard;
    bool is_join_handle;
    bool is_thread_scope;
    bool is_runtime_builtin;
    ScSymId drop_fn;
    ScSymId drop_ptr_fn;
    /* Drop glue (ADR 0001). reaches_destructor: dropping a value of this type
     * calls some custom destructor. needs_glue: a drop in this program runs the
     * type's glue function, glue_name. */
    bool reaches_destructor;
    bool needs_glue;
    ScSymId glue_name;
    ScSpan decl_span; /* the struct declaration, for the glue function's line info */
    uint32_t decl_tu_id;
} ScStructInfo;

/* A struct whose drop is compiler-generated: it owns something and names no
 * custom destructor (SPEC Q5 item 2). */
static inline bool sc_struct_has_glue(const ScStructInfo *r) {
    return r->has_owned_fields && r->drop_fn == SC_SYM_NONE && r->drop_ptr_fn == SC_SYM_NONE;
}

struct ScType {
    ScTypeKind kind;
    bool is_const;
    bool is_volatile;
    bool is_restrict;
    uint32_t nesting_depth;

    union {
        ScPrimKind prim;
        ScStructInfo *record;
        ScEnumInfo *enum_info;
        struct {
            ScType *inner;
            bool is_owned;
            bool is_nullable;
            bool is_noescape;
            bool is_static_lt;
            ScSymId lifetime;
        } ptr;
        struct {
            ScType *elem;
            uint64_t len;
        } array;
        struct {
            ScType *elem;
            bool is_const_elem;
            bool is_owned;
        } slice;
        struct {
            uint32_t bits;
            bool is_unsigned;
        } bitint;
        struct {
            ScType *ret;
            ScType **params;
            size_t param_count;
            bool is_unsafe;
            bool is_foreign; /* No checked definition in the program. */
            bool is_filc_extern; /* Allowlisted [[sc::filc_extern]] Fil-C bridge symbol. */
            bool has_body; /* A definition in the checked program, including through a prototype. */
            bool needs_direct_call; /* A built-in contract checked at the call site. */
            bool is_variadic;
            bool address_taken;
            const struct ScBuiltin *builtin; /* The row of a built-in, or nullptr. */
            ScSymId requires_locks[SC_MAX_FUNC_LOCKS];
            uint8_t requires_lock_count;
        } func;
    };
};

typedef struct ScQuals {
    bool is_const, is_volatile, is_restrict;
} ScQuals;

/* The qualifiers of an object of this type. An array is as qualified as its
 * elements, whether `const` was written on the row or on the element. A slice
 * keeps the `const` and `volatile` of its elements in sc_slice_elem_quals:
 * `const T[_Slice]` can be re-sliced. Only `const` on the slice itself, from a
 * typedef or a `const` record that holds it, is its own. */
static inline ScQuals sc_type_quals(const ScType *t) {
    ScQuals q = {};
    for (;; t = t->array.elem) {
        q.is_const |= t->is_const;
        q.is_volatile |= t->is_volatile && t->kind != SC_TY_SLICE;
        q.is_restrict |= t->is_restrict;
        if (t->kind != SC_TY_ARRAY || t->array.elem == nullptr) return q;
    }
}

static inline ScQuals sc_slice_elem_quals(const ScType *slice) {
    ScQuals q = sc_type_quals(slice->slice.elem);
    q.is_const |= slice->slice.is_const_elem;
    q.is_volatile |= slice->is_volatile;
    return q;
}

static inline bool sc_quals_equal(ScQuals a, ScQuals b) {
    return a.is_const == b.is_const && a.is_volatile == b.is_volatile && a.is_restrict == b.is_restrict;
}

/* Whether viewing a `src` object as `dst` would forget one of its qualifiers. */
static inline bool sc_quals_dropped(ScQuals dst, ScQuals src) {
    return (src.is_const && !dst.is_const) || (src.is_volatile && !dst.is_volatile) ||
           (src.is_restrict && !dst.is_restrict);
}

static inline bool sc_type_is_integer(const ScType *t) {
    if (t == nullptr) return false;
    if (t->kind == SC_TY_BITINT) return true;
    if (t->kind != SC_TY_PRIM) return false;
    switch (t->prim) {
        case SC_PRIM_CHAR:
        case SC_PRIM_I8:    case SC_PRIM_U8:
        case SC_PRIM_I16:   case SC_PRIM_U16:
        case SC_PRIM_I32:   case SC_PRIM_U32:
        case SC_PRIM_LONG:  case SC_PRIM_ULONG:
        case SC_PRIM_LLONG: case SC_PRIM_ULLONG:
        case SC_PRIM_I64:   case SC_PRIM_U64:
        case SC_PRIM_ISIZE: case SC_PRIM_USIZE:
            return true;
        default:
            return false;
    }
}

static inline bool sc_type_is_unsigned_int(const ScType *t) {
    if (t == nullptr || t->kind != SC_TY_PRIM) return false;
    switch (t->prim) {
        case SC_PRIM_U8:
        case SC_PRIM_U16:
        case SC_PRIM_U32:
        case SC_PRIM_ULONG:
        case SC_PRIM_ULLONG:
        case SC_PRIM_U64:
        case SC_PRIM_USIZE:
            return true;
        default:
            return false;
    }
}

static inline bool sc_type_is_numeric(const ScType *t) {
    if (t == nullptr) return false;
    if (t->kind == SC_TY_BITINT) return true;
    if (t->kind != SC_TY_PRIM) return false;
    return sc_type_is_integer(t) || t->prim == SC_PRIM_F32 || t->prim == SC_PRIM_F64;
}

/* Whether a value held by value needs cleanup. A handle destructor only
 * runs through an owned pointer, so it does not give an array a drop. */
static inline bool sc_type_needs_drop(const ScType *t) {
    while (t != nullptr && t->kind == SC_TY_ARRAY) t = t->array.elem;
    if (t == nullptr) return false;
    if (t->kind == SC_TY_PTR) return t->ptr.is_owned;
    if (t->kind == SC_TY_SLICE) return t->slice.is_owned;
    return t->kind == SC_TY_STRUCT &&
           (t->record->drop_fn != SC_SYM_NONE || sc_struct_has_glue(t->record));
}

static inline bool sc_type_contains_owning_array(const ScType *t) {
    if (t == nullptr) return false;
    if (t->kind == SC_TY_ARRAY) return sc_type_needs_drop(t);
    return t->kind == SC_TY_STRUCT && t->record->has_owning_array;
}

static inline bool sc_type_is_owned(const ScType *t) {
    if (t == nullptr) return false;
    if (t->kind == SC_TY_ARRAY) return sc_type_needs_drop(t);
    if (t->kind == SC_TY_PTR) return t->ptr.is_owned;
    if (t->kind == SC_TY_SLICE) return t->slice.is_owned;
    if (t->kind == SC_TY_STRUCT) {
        return t->record->has_owned_fields ||
               t->record->drop_fn != SC_SYM_NONE ||
               t->record->drop_ptr_fn != SC_SYM_NONE;
    }
    return false;
}

static inline bool sc_type_is_copy(const ScType *t) {
    return !sc_type_is_owned(t);
}

static inline bool sc_type_is_reference(const ScType *t) {
    return t != nullptr && (t->kind == SC_TY_PTR || t->kind == SC_TY_SLICE) &&
           !sc_type_is_owned(t);
}

static inline bool sc_type_contains_reference(const ScType *t) {
    if (t == nullptr) return false;
    if (t->kind == SC_TY_ARRAY) return sc_type_contains_reference(t->array.elem);
    if (t->kind == SC_TY_STRUCT) return t->record->has_reference_fields;
    return sc_type_is_reference(t);
}

/* A mutex is part of the value itself, not reached through a pointer. */
static inline bool sc_type_holds_mutex(const ScType *t) {
    while (t != nullptr && t->kind == SC_TY_ARRAY) t = t->array.elem;
    return t != nullptr && t->kind == SC_TY_STRUCT && t->record->holds_mutex;
}

/* The address of a mutex is a shared borrow even without const: a mutex is
 * never written in place, and the lock functions keep threads apart. */
static inline bool sc_type_is_mutex(const ScType *t) {
    return t != nullptr && t->kind == SC_TY_STRUCT && t->record->is_mutex;
}

static inline bool sc_type_is_mut_borrow(const ScType *t) {
    if (t == nullptr) return false;
    if (t->kind == SC_TY_PTR) {
        return !t->ptr.is_owned && !t->ptr.inner->is_const && !sc_type_is_mutex(t->ptr.inner);
    }
    if (t->kind == SC_TY_SLICE) {
        return !t->slice.is_owned && !t->slice.is_const_elem;
    }
    /* Only a parameter: it holds the address of the caller's array. */
    if (t->kind == SC_TY_ARRAY) return !sc_type_quals(t).is_const;
    return false;
}

static inline bool sc_type_is_shared_borrow(const ScType *t) {
    if (t == nullptr) return false;
    if (t->kind == SC_TY_ARRAY) return sc_type_quals(t).is_const;
    if (t->kind == SC_TY_PTR) {
        return !t->ptr.is_owned && (t->ptr.inner->is_const || sc_type_is_mutex(t->ptr.inner));
    }
    if (t->kind == SC_TY_SLICE) {
        return !t->slice.is_owned && t->slice.is_const_elem;
    }
    return false;
}

static inline bool sc_type_is_interior_mutable(const ScType *t) {
    if (t == nullptr) return false;
    if (t->kind == SC_TY_STRUCT) return t->record->is_interior_mutable;
    if (t->kind == SC_TY_PTR) return sc_type_is_interior_mutable(t->ptr.inner);
    if (t->kind == SC_TY_SLICE) return sc_type_is_interior_mutable(t->slice.elem);
    if (t->kind == SC_TY_ARRAY) return sc_type_is_interior_mutable(t->array.elem);
    return false;
}

/* What a reference points to. nullptr: not known. */
static inline const ScType *sc_type_pointee(const ScType *t) {
    if (t == nullptr) return nullptr;
    if (t->kind == SC_TY_PTR) return t->ptr.inner;
    if (t->kind == SC_TY_SLICE) return t->slice.elem;
    return t->kind == SC_TY_ARRAY ? t->array.elem : nullptr;
}

#endif /* SC_SEMA_TYPE_H */
