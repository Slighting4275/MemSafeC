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

/*
 * M5b: records containing C23 bitfields. Offsets are tracked in bits.
 *
 * SysV AMD64 / AAPCS64 / Apple (Itanium-style, as GCC and Clang lay them out):
 *   a bitfield of type T goes at the next free bit unless it would straddle a
 *   T-aligned storage unit, in which case it starts at the next T-aligned bit.
 *   A zero-width bitfield aligns the next field to T. Adjacent bitfields of
 *   different types share storage. On x86-64, unnamed bitfields (including
 *   zero-width ones) do not raise the record alignment; on AArch64 Linux
 *   (AAPCS64) they do; Apple arm64 follows the x86-64 rule.
 *
 * Microsoft x64:
 *   a bitfield extends the current storage unit only when the previous field was
 *   a non-zero-width bitfield whose declared type had the same size and enough
 *   bits remain; otherwise a new unit of sizeof(T) bytes is allocated at the next
 *   T-aligned byte. A zero-width bitfield is ignored unless it follows a
 *   non-zero-width bitfield; then it aligns the next field to T and raises the
 *   record alignment. Bitfields never share bytes with non-bitfield members.
 */
static void sc_layout_compute_bitfield_record(const ScTargetInfo *target, ScStructInfo *si) {
    uint64_t bitpos = 0; /* next free bit (Itanium) / end of allocated bytes * 8 (MS) */
    uint32_t max_align = si->explicit_align > 0 ? si->explicit_align : 1;
    bool has_padding = false;
    uint64_t bits_used = 0; /* bits occupied by named/unnamed data, for padding detection */

    const bool ms = (target->os == SC_OS_WINDOWS);
    const bool unnamed_affects_align = (target->arch == SC_ARCH_AARCH64 && target->os != SC_OS_MACOS);

    /* Microsoft state */
    bool last_nonzero_bf = false;
    uint64_t ms_unit_size = 0;   /* bytes */
    uint64_t ms_remaining = 0;   /* bits left in the current unit */

    for (size_t i = 0; i < si->field_count; ++i) {
        ScStructField *f = &si->fields[i];
        ScLayout fl = sc_layout_of(target, f->type);
        uint32_t fa = fl.align > 0 ? fl.align : 1;

        if (!f->is_bitfield) {
            uint64_t byte = (bitpos + 7) / 8;
            uint64_t off = sc_align_up_u64(byte, fa);
            f->byte_offset = off;
            bitpos = (off + fl.size) * 8;
            bits_used += fl.size * 8;
            if (fl.has_padding) has_padding = true;
            if (fa > max_align) max_align = fa;
            last_nonzero_bf = false;
            continue;
        }

        uint64_t w = f->bit_width;
        uint64_t unit_bits = fl.size * 8;
        uint64_t align_bits = (uint64_t)fa * 8;

        if (ms) {
            if (w == 0) {
                if (last_nonzero_bf) {
                    uint64_t off = sc_align_up_u64(bitpos / 8, fa);
                    bitpos = off * 8;
                    if (fa > max_align) max_align = fa;
                }
                last_nonzero_bf = false;
                f->bit_offset = (uint32_t)bitpos;
                f->byte_offset = bitpos / 8;
                continue;
            }
            if (last_nonzero_bf && ms_unit_size == fl.size && w <= ms_remaining) {
                f->bit_offset = (uint32_t)(bitpos - ms_remaining);
                ms_remaining -= w;
            } else {
                uint64_t off = sc_align_up_u64(bitpos / 8, fa);
                f->bit_offset = (uint32_t)(off * 8);
                bitpos = (off + fl.size) * 8;
                ms_unit_size = fl.size;
                ms_remaining = unit_bits - w;
                if (fa > max_align) max_align = fa;
            }
            last_nonzero_bf = true;
            f->byte_offset = f->bit_offset / 8;
            if (f->name != SC_SYM_NONE) bits_used += w;
            continue;
        }

        /* Itanium / SysV / AAPCS64 */
        uint64_t pos = bitpos;
        if (w == 0 || (pos % align_bits) + w > unit_bits) {
            pos = (pos + align_bits - 1) / align_bits * align_bits;
        }
        f->bit_offset = (uint32_t)pos;
        f->byte_offset = pos / 8;
        bitpos = pos + w;
        if (f->name != SC_SYM_NONE) bits_used += w;
        if (f->name != SC_SYM_NONE || unnamed_affects_align) {
            if (fa > max_align) max_align = fa;
        }
    }

    uint64_t data_bytes = (bitpos + 7) / 8;
    uint64_t total_size = sc_align_up_u64(data_bytes, max_align);
    if (bits_used < total_size * 8) has_padding = true;

    si->byte_size = total_size;
    si->byte_align = max_align;
    si->has_padding = has_padding;
    si->layout_computed = true;
}

void sc_layout_compute_struct(const ScTargetInfo *target, ScStructInfo *si) {
    if (si == nullptr || si->layout_computed) {
        return;
    }
    for (size_t i = 0; i < si->field_count; ++i) {
        if (si->fields[i].is_bitfield) {
            sc_layout_compute_bitfield_record(target, si);
            return;
        }
    }

    uint64_t offset = 0;
    uint32_t max_align = si->explicit_align > 0 ? si->explicit_align : 1;
    bool has_padding = false;

    /* Precompute max align & size of anonymous union payload if tagged union */
    uint32_t union_align = 1;
    uint64_t union_size = 0;
    if (si->is_tagged_union) {
        for (size_t i = 0; i < si->field_count; ++i) {
            if (!si->fields[i].is_union_variant) continue;
            ScLayout fl = sc_layout_of(target, si->fields[i].type);
            uint32_t fa = si->is_packed ? 1 : (fl.align > 0 ? fl.align : 1);
            if (fa > union_align) union_align = fa;
            if (fl.size > union_size) union_size = fl.size;
            if (fl.has_padding) has_padding = true;
        }
    }

    bool union_placed = false;
    uint64_t union_off = 0;
    for (size_t i = 0; i < si->field_count; ++i) {
        if (si->is_tagged_union && si->fields[i].is_union_variant) {
            if (!union_placed) {
                union_off = sc_align_up_u64(offset, union_align);
                if (union_off > offset) has_padding = true;
                offset = union_off + union_size;
                if (union_align > max_align) max_align = union_align;
                union_placed = true;
            }
            si->fields[i].byte_offset = union_off;
            continue;
        }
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
            uint64_t bytes = ((uint64_t)ty->bitint.bits + 7U) / 8U;
            uint32_t align = 1;
            if (bytes <= 1)      { bytes = 1; align = 1; }
            else if (bytes <= 2) { bytes = 2; align = 2; }
            else if (bytes <= 4) { bytes = 4; align = 4; }
            else if (bytes <= 8) { bytes = 8; align = 8; }
            else                 { bytes = (bytes + 7U) & ~UINT64_C(7); align = 8; }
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
            if (ty->record->fields[i].is_bitfield) return false; /* M5b: no bit-casting bitfield records */
            if (!sc_type_is_bit_cast_valid(target, ty->record->fields[i].type)) {
                return false;
            }
        }
        return true;
    }
    return false; /* No pointers, handles, slices, functions */
}
