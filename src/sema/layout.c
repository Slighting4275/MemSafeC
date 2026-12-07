#include "sema/layout.h"

static uint64_t sc_align_up_u64(uint64_t val, uint32_t align) {
    if (align <= 1) return val;
    uint64_t rem = val % align;
    return rem == 0 ? val : val + (align - rem);
}

ScLayout sc_layout_prim(const ScTargetInfo *target, ScPrimKind prim) {
    switch (prim) {
        case SC_PRIM_VOID:   return (ScLayout){ .size = 0, .align = 1, .has_padding = false };
        case SC_PRIM_BOOL:
        case SC_PRIM_CHAR:
        case SC_PRIM_I8:
        case SC_PRIM_U8:     return (ScLayout){ .size = 1, .align = 1, .has_padding = false };
        case SC_PRIM_I16:
        case SC_PRIM_U16:    return (ScLayout){ .size = 2, .align = 2, .has_padding = false };
        case SC_PRIM_I32:
        case SC_PRIM_U32:
        case SC_PRIM_F32:    return (ScLayout){ .size = 4, .align = 4, .has_padding = false };
        case SC_PRIM_LONG:
        case SC_PRIM_ULONG:  return (ScLayout){ .size = target->long_size, .align = target->long_align, .has_padding = false };
        case SC_PRIM_LLONG:
        case SC_PRIM_ULLONG: return (ScLayout){ .size = target->llong_size, .align = target->llong_align, .has_padding = false };
        case SC_PRIM_I64:
        case SC_PRIM_U64:
        case SC_PRIM_F64:    return (ScLayout){ .size = 8, .align = 8, .has_padding = false };
        case SC_PRIM_ISIZE:
        case SC_PRIM_USIZE:  return (ScLayout){ .size = target->ptr_size, .align = target->ptr_align, .has_padding = false };
    }
    return (ScLayout){ .size = 0, .align = 1, .has_padding = false };
}

void sc_layout_compute_struct(const ScTargetInfo *target, ScStructInfo *si) {
    if (si == nullptr || si->layout_computed) {
        return;
    }

    uint64_t offset = 0;
    uint32_t max_align = si->explicit_align > 0 ? si->explicit_align : 1;
    bool has_padding = false;

    for (size_t i = 0; i < si->field_count; ++i) {
        ScLayout fl = sc_layout_of(target, si->fields[i].type);
        uint32_t field_align = si->is_packed ? 1 : (fl.align > 0 ? fl.align : 1);
        uint64_t aligned_off = sc_align_up_u64(offset, field_align);

        /* Check interior alignment gap */
        if (aligned_off > offset) {
            has_padding = true;
        }
        /* Check recursive field padding */
        if (fl.has_padding) {
            has_padding = true;
        }

        si->fields[i].byte_offset = aligned_off;
        offset = aligned_off + fl.size;
        if (field_align > max_align) {
            max_align = field_align;
        }
    }

    uint64_t total_size = sc_align_up_u64(offset, max_align);
    /* Check trailing tail padding */
    if (total_size > offset) {
        has_padding = true;
    }

    si->byte_size = total_size;
    si->byte_align = max_align;
    si->has_padding = has_padding;
    si->layout_computed = true;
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
        case SC_TY_BITINT: {
            uint32_t bytes = (ty->bitint.bits + 7U) / 8U;
            uint32_t align = 1;
            if (bytes <= 1)      { bytes = 1; align = 1; }
            else if (bytes <= 2) { bytes = 2; align = 2; }
            else if (bytes <= 4) { bytes = 4; align = 4; }
            else if (bytes <= 8) { bytes = 8; align = 8; }
            else                 { bytes = (bytes + 7U) & ~7U; align = 8; }
            return (ScLayout){ .size = bytes, .align = align, .has_padding = false };
        }
        case SC_TY_PTR:
        case SC_TY_NULLPTR:
            return (ScLayout){ .size = target->ptr_size, .align = target->ptr_align, .has_padding = false };
        case SC_TY_SLICE:
            /* { T *ptr; size_t len; } — two pointer-sized fields, no gap */
            return (ScLayout){ .size = (uint64_t)target->ptr_size * 2, .align = target->ptr_align, .has_padding = false };
        case SC_TY_ARRAY: {
            ScLayout el = sc_layout_of(target, ty->array.elem);
            return (ScLayout){
                .size = el.size * ty->array.len,
                .align = el.align,
                .has_padding = el.has_padding && ty->array.len > 0,
            };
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
        switch (ty->prim) {
            case SC_PRIM_CHAR:
            case SC_PRIM_I8:    case SC_PRIM_U8:
            case SC_PRIM_I16:   case SC_PRIM_U16:
            case SC_PRIM_I32:   case SC_PRIM_U32:
            case SC_PRIM_LONG:  case SC_PRIM_ULONG:
            case SC_PRIM_LLONG: case SC_PRIM_ULLONG:
            case SC_PRIM_I64:   case SC_PRIM_U64:
            case SC_PRIM_ISIZE: case SC_PRIM_USIZE:
            case SC_PRIM_F32:   case SC_PRIM_F64:
                return true;
            default:
                return false; /* No bool, void */
        }
    }
    if (ty->kind == SC_TY_ARRAY) {
        return sc_type_is_bit_cast_valid(target, ty->array.elem);
    }
    if (ty->kind == SC_TY_STRUCT) {
        if (ty->record->is_union) return false;
        sc_layout_compute_struct(target, ty->record);
        if (ty->record->has_padding) return false;
        for (size_t i = 0; i < ty->record->field_count; ++i) {
            if (!sc_type_is_bit_cast_valid(target, ty->record->fields[i].type)) {
                return false;
            }
        }
        return true;
    }
    return false; /* No pointers, handles, slices, functions */
}
