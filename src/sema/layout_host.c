/*
 * The C API of sema/layout.h over the Safe C23 layout engine in layout.sc.
 * This host owns recursive ScType/ScStructInfo traversal, layout_computed
 * caching, and stack/heap field marshaling while delegating all ABI layout
 * and bit-cast validity decisions to layout.sc.
 *
 * build/safec23 links this file with selfhost/layout_sc.o. Stage 0 links layout.c.
 */

#include "sema/layout.h"
#include "layout_sc.h" /* Generated from layout.sc by the bootstrap. */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static_assert((int)LAY_ARCH_X86_64 == SC_ARCH_X86_64 &&
              (int)LAY_ARCH_AARCH64 == SC_ARCH_AARCH64);
static_assert((int)LAY_OS_LINUX == SC_OS_LINUX &&
              (int)LAY_OS_WINDOWS == SC_OS_WINDOWS &&
              (int)LAY_OS_MACOS == SC_OS_MACOS);

static_assert((int)LAY_PRIM_VOID == SC_PRIM_VOID);
static_assert((int)LAY_PRIM_BOOL == SC_PRIM_BOOL);
static_assert((int)LAY_PRIM_CHAR == SC_PRIM_CHAR);
static_assert((int)LAY_PRIM_I8 == SC_PRIM_I8);
static_assert((int)LAY_PRIM_U8 == SC_PRIM_U8);
static_assert((int)LAY_PRIM_I16 == SC_PRIM_I16);
static_assert((int)LAY_PRIM_U16 == SC_PRIM_U16);
static_assert((int)LAY_PRIM_I32 == SC_PRIM_I32);
static_assert((int)LAY_PRIM_U32 == SC_PRIM_U32);
static_assert((int)LAY_PRIM_LONG == SC_PRIM_LONG);
static_assert((int)LAY_PRIM_ULONG == SC_PRIM_ULONG);
static_assert((int)LAY_PRIM_LLONG == SC_PRIM_LLONG);
static_assert((int)LAY_PRIM_ULLONG == SC_PRIM_ULLONG);
static_assert((int)LAY_PRIM_I64 == SC_PRIM_I64);
static_assert((int)LAY_PRIM_U64 == SC_PRIM_U64);
static_assert((int)LAY_PRIM_ISIZE == SC_PRIM_ISIZE);
static_assert((int)LAY_PRIM_USIZE == SC_PRIM_USIZE);
static_assert((int)LAY_PRIM_F32 == SC_PRIM_F32);
static_assert((int)LAY_PRIM_F64 == SC_PRIM_F64);

static_assert(sizeof(ScLayout) == sizeof(struct LayResult));
static_assert(offsetof(ScLayout, size) == offsetof(struct LayResult, size));
static_assert(offsetof(ScLayout, align) == offsetof(struct LayResult, align));
static_assert(offsetof(ScLayout, has_padding) == offsetof(struct LayResult, has_padding));

static constexpr size_t LAY_STACK_FIELDS = 64;

[[noreturn]] static void sc_layout_oom(void) {
    fputs("safec23: fatal: out of memory in layout engine\n", stderr);
    abort();
}

static struct LayTarget lay_from_target(const ScTargetInfo *target) {
    return (struct LayTarget){
        .arch = (enum LayArch)target->arch,
        .os = (enum LayOs)target->os,
        .ptr_size = target->ptr_size,
        .ptr_align = target->ptr_align,
        .long_size = target->long_size,
        .long_align = target->long_align,
        .llong_size = target->llong_size,
        .llong_align = target->llong_align,
    };
}

static struct LayRecordFlags lay_from_record_flags(const ScStructInfo *si) {
    return (struct LayRecordFlags){
        .explicit_align = si->explicit_align,
        .is_packed = si->is_packed,
        .is_union = si->is_union,
        .is_tagged_union = si->is_tagged_union,
    };
}

static ScLayout sc_layout_from_lay(struct LayResult r) {
    return (ScLayout){
        .size = r.size,
        .align = r.align,
        .has_padding = r.has_padding,
    };
}

ScLayout sc_layout_prim(const ScTargetInfo *target, ScPrimKind prim) {
    return sc_layout_from_lay(lay_prim(lay_from_target(target), (enum LayPrimKind)prim));
}

void sc_layout_compute_struct(const ScTargetInfo *target, ScStructInfo *si) {
    if (si == nullptr || si->layout_computed) {
        return;
    }

    const size_t n = si->field_count;
    struct LayFieldIn stack_in[LAY_STACK_FIELDS];
    struct LayFieldOut stack_out[LAY_STACK_FIELDS];
    struct LayFieldIn *fields_in = stack_in;
    struct LayFieldOut *fields_out = stack_out;

    if (n > LAY_STACK_FIELDS) {
        if (n > SIZE_MAX / sizeof(*fields_in) || n > SIZE_MAX / sizeof(*fields_out)) {
            sc_layout_oom();
        }
        fields_in = malloc(n * sizeof(*fields_in));
        fields_out = malloc(n * sizeof(*fields_out));
        if (fields_in == nullptr || fields_out == nullptr) {
            free(fields_in);
            free(fields_out);
            sc_layout_oom();
        }
    }

    for (size_t i = 0; i < n; ++i) {
        const ScStructField *f = &si->fields[i];
        ScLayout fl = sc_layout_of(target, f->type);
        fields_in[i] = (struct LayFieldIn){
            .size = fl.size,
            .align = fl.align,
            .bit_width = f->bit_width,
            .has_padding = fl.has_padding,
            .is_bitfield = f->is_bitfield,
            .is_union_variant = f->is_union_variant,
            .has_name = (f->name != SC_SYM_NONE),
            .bit_cast_ok = false,
        };
    }

    const struct LayResult res = lay_record(
        lay_from_target(target),
        lay_from_record_flags(si),
        (sc_slice_c_struct_LayFieldIn){ .ptr = fields_in, .len = n },
        (sc_slice_struct_LayFieldOut){ .ptr = fields_out, .len = n }
    );

    for (size_t i = 0; i < n; ++i) {
        si->fields[i].byte_offset = fields_out[i].byte_offset;
        if (si->fields[i].is_bitfield) {
            si->fields[i].bit_offset = fields_out[i].bit_offset;
        }
    }
    si->byte_size = res.size;
    si->byte_align = res.align;
    si->has_padding = res.has_padding;
    si->layout_computed = true;

    if (n > LAY_STACK_FIELDS) {
        free(fields_in);
        free(fields_out);
    }
}

ScLayout sc_layout_of(const ScTargetInfo *target, ScType *ty) {
    if (ty == nullptr) {
        return (ScLayout){ .size = 0, .align = 1, .has_padding = false };
    }
    switch (ty->kind) {
        case SC_TY_PRIM:
            return sc_layout_prim(target, ty->prim);
        case SC_TY_ENUM:
            return sc_layout_prim(target, ty->enum_info->underlying);
        case SC_TY_BITINT:
            return sc_layout_from_lay(lay_bitint(ty->bitint.bits));
        case SC_TY_PTR:
        case SC_TY_NULLPTR:
            return sc_layout_from_lay(lay_ptr(lay_from_target(target)));
        case SC_TY_SLICE:
            return sc_layout_from_lay(lay_slice(lay_from_target(target)));
        case SC_TY_ARRAY: {
            ScLayout el = sc_layout_of(target, ty->array.elem);
            return sc_layout_from_lay(lay_array(
                (struct LayResult){ .size = el.size, .align = el.align, .has_padding = el.has_padding },
                ty->array.len
            ));
        }
        case SC_TY_STRUCT:
            sc_layout_compute_struct(target, ty->record);
            return (ScLayout){
                .size = ty->record->byte_size,
                .align = ty->record->byte_align,
                .has_padding = ty->record->has_padding,
            };
        default:
            return (ScLayout){ .size = 0, .align = 1, .has_padding = false };
    }
}

bool sc_type_is_bit_cast_valid(const ScTargetInfo *target, ScType *ty) {
    if (ty == nullptr) return false;
    if (ty->kind == SC_TY_PRIM) {
        return lay_prim_bit_cast_valid((enum LayPrimKind)ty->prim);
    }
    if (ty->kind == SC_TY_ARRAY) {
        return sc_type_is_bit_cast_valid(target, ty->array.elem);
    }
    if (ty->kind == SC_TY_STRUCT) {
        ScStructInfo *si = ty->record;
        const struct LayRecordFlags flags = lay_from_record_flags(si);
        if (si->is_union) {
            return lay_record_bit_cast_valid(
                flags,
                (struct LayResult){ .size = 0, .align = 1, .has_padding = false },
                (sc_slice_c_struct_LayFieldIn){ .ptr = nullptr, .len = 0 }
            );
        }
        sc_layout_compute_struct(target, si);
        const struct LayResult lay = {
            .size = si->byte_size,
            .align = si->byte_align,
            .has_padding = si->has_padding,
        };
        if (lay.has_padding) {
            return lay_record_bit_cast_valid(
                flags,
                lay,
                (sc_slice_c_struct_LayFieldIn){ .ptr = nullptr, .len = 0 }
            );
        }

        const size_t n = si->field_count;
        struct LayFieldIn stack_in[LAY_STACK_FIELDS];
        struct LayFieldIn *fields_in = stack_in;
        if (n > LAY_STACK_FIELDS) {
            if (n > SIZE_MAX / sizeof(*fields_in)) {
                sc_layout_oom();
            }
            fields_in = malloc(n * sizeof(*fields_in));
            if (fields_in == nullptr) {
                sc_layout_oom();
            }
        }

        for (size_t i = 0; i < n; ++i) {
            const ScStructField *f = &si->fields[i];
            fields_in[i] = (struct LayFieldIn){
                .size = 0,
                .align = 1,
                .bit_width = f->bit_width,
                .has_padding = false,
                .is_bitfield = f->is_bitfield,
                .is_union_variant = f->is_union_variant,
                .has_name = (f->name != SC_SYM_NONE),
                .bit_cast_ok = f->is_bitfield ? false : sc_type_is_bit_cast_valid(target, f->type),
            };
        }

        const bool ok = lay_record_bit_cast_valid(
            flags,
            lay,
            (sc_slice_c_struct_LayFieldIn){ .ptr = fields_in, .len = n }
        );
        if (n > LAY_STACK_FIELDS) {
            free(fields_in);
        }
        return ok;
    }
    return false;
}
