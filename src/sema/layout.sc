/*
 * Pure target-aware type layout, record/bitfield ABI packing, and bit-cast
 * validity predicates.
 *
 * The bootstrap emits this unit with `emit-c --lib`; layout_host.c owns
 * recursive ScType/ScStructInfo traversal, layout_computed caching, and the
 * C API in layout.h.
 *
 * Stage 0 links layout.c instead, which build/safec23 does not link.
 */

#include <stddef.h>
#include <stdint.h>

/* Same values as ScArch in common/target.h; layout_host.c checks that. */
enum LayArch : uint8_t {
    LAY_ARCH_X86_64 = 0,
    LAY_ARCH_AARCH64 = 1,
};

/* Same values as ScOs in common/target.h; layout_host.c checks that. */
enum LayOs : uint8_t {
    LAY_OS_LINUX = 0,
    LAY_OS_WINDOWS = 1,
    LAY_OS_MACOS = 2,
};

/* Same values as ScPrimKind in front/ast.h; layout_host.c checks that. */
enum LayPrimKind : uint8_t {
    LAY_PRIM_VOID = 0,
    LAY_PRIM_BOOL = 1,
    LAY_PRIM_CHAR = 2,
    LAY_PRIM_I8 = 3,
    LAY_PRIM_U8 = 4,
    LAY_PRIM_I16 = 5,
    LAY_PRIM_U16 = 6,
    LAY_PRIM_I32 = 7,
    LAY_PRIM_U32 = 8,
    LAY_PRIM_LONG = 9,
    LAY_PRIM_ULONG = 10,
    LAY_PRIM_LLONG = 11,
    LAY_PRIM_ULLONG = 12,
    LAY_PRIM_I64 = 13,
    LAY_PRIM_U64 = 14,
    LAY_PRIM_ISIZE = 15,
    LAY_PRIM_USIZE = 16,
    LAY_PRIM_F32 = 17,
    LAY_PRIM_F64 = 18,
};

struct LayTarget {
    enum LayArch arch;
    enum LayOs os;
    uint32_t ptr_size;
    uint32_t ptr_align;
    uint32_t long_size;
    uint32_t long_align;
    uint32_t llong_size;
    uint32_t llong_align;
};

struct LayResult {
    uint64_t size;
    uint32_t align;
    bool has_padding;
};

struct LayFieldIn {
    uint64_t size;
    uint32_t align;
    uint8_t bit_width;
    bool has_padding;
    bool is_bitfield;
    bool is_union_variant;
    bool has_name;
    bool bit_cast_ok;
};

struct LayFieldOut {
    uint64_t byte_offset;
    uint64_t bit_offset;
};

struct LayRecordFlags {
    uint32_t explicit_align;
    bool is_packed;
    bool is_union;
    bool is_tagged_union;
};

static uint64_t lay_align_up_u64(uint64_t val, uint32_t align) {
    if (align <= 1U) return val;
    uint64_t a = (uint64_t)align;
    uint64_t rem = val % a;
    return rem == 0ULL ? val : val + (a - rem);
}

struct LayResult lay_prim(struct LayTarget target, enum LayPrimKind prim) {
    switch (prim) {
        case LAY_PRIM_VOID:
            return (struct LayResult){ .size = 0ULL, .align = 1U, .has_padding = false };
        case LAY_PRIM_BOOL:
        case LAY_PRIM_CHAR:
        case LAY_PRIM_I8:
        case LAY_PRIM_U8:
            return (struct LayResult){ .size = 1ULL, .align = 1U, .has_padding = false };
        case LAY_PRIM_I16:
        case LAY_PRIM_U16:
            return (struct LayResult){ .size = 2ULL, .align = 2U, .has_padding = false };
        case LAY_PRIM_I32:
        case LAY_PRIM_U32:
        case LAY_PRIM_F32:
            return (struct LayResult){ .size = 4ULL, .align = 4U, .has_padding = false };
        case LAY_PRIM_LONG:
        case LAY_PRIM_ULONG:
            return (struct LayResult){ .size = (uint64_t)target.long_size, .align = target.long_align, .has_padding = false };
        case LAY_PRIM_LLONG:
        case LAY_PRIM_ULLONG:
            return (struct LayResult){ .size = (uint64_t)target.llong_size, .align = target.llong_align, .has_padding = false };
        case LAY_PRIM_I64:
        case LAY_PRIM_U64:
        case LAY_PRIM_F64:
            return (struct LayResult){ .size = 8ULL, .align = 8U, .has_padding = false };
        case LAY_PRIM_ISIZE:
        case LAY_PRIM_USIZE:
            return (struct LayResult){ .size = (uint64_t)target.ptr_size, .align = target.ptr_align, .has_padding = false };
        default:
            break;
    }
    return (struct LayResult){ .size = 0ULL, .align = 1U, .has_padding = false };
}

struct LayResult lay_bitint(uint32_t bits) {
    uint64_t bytes = ((uint64_t)bits + 7ULL) / 8ULL;
    uint32_t align = 1U;
    if (bytes <= 1ULL) {
        bytes = 1ULL;
        align = 1U;
    } else if (bytes <= 2ULL) {
        bytes = 2ULL;
        align = 2U;
    } else if (bytes <= 4ULL) {
        bytes = 4ULL;
        align = 4U;
    } else if (bytes <= 8ULL) {
        bytes = 8ULL;
        align = 8U;
    } else {
        bytes = (bytes + 7ULL) & 0xfffffffffffffff8ULL;
        align = 8U;
    }
    return (struct LayResult){ .size = bytes, .align = align, .has_padding = false };
}

struct LayResult lay_ptr(struct LayTarget target) {
    return (struct LayResult){
        .size = (uint64_t)target.ptr_size,
        .align = target.ptr_align,
        .has_padding = false,
    };
}

struct LayResult lay_slice(struct LayTarget target) {
    return (struct LayResult){
        .size = (uint64_t)target.ptr_size * 2ULL,
        .align = target.ptr_align,
        .has_padding = false,
    };
}

struct LayResult lay_array(struct LayResult elem_layout, uint64_t len) {
    return (struct LayResult){
        .size = elem_layout.size * len,
        .align = elem_layout.align,
        .has_padding = elem_layout.has_padding && len > 0ULL,
    };
}

/*
 * Records containing C23 bitfields (SysV AMD64 / Apple / AAPCS64 / Microsoft x64).
 */
static struct LayResult lay_record_bitfield(struct LayTarget target, struct LayRecordFlags flags,
                                            const struct LayFieldIn[_Slice] fields_in,
                                            struct LayFieldOut[_Slice] fields_out) {
    uint64_t bitpos = 0ULL;
    uint32_t max_align = flags.explicit_align > 0U ? flags.explicit_align : 1U;
    bool has_padding = false;
    uint64_t bits_used = 0ULL;

    const bool ms = (target.os == LAY_OS_WINDOWS);
    const bool unnamed_affects_align = (target.arch == LAY_ARCH_AARCH64 && target.os != LAY_OS_MACOS);

    bool last_nonzero_bf = false;
    uint64_t ms_unit_size = 0ULL;
    uint64_t ms_remaining = 0ULL;

    for (size_t i = 0; i < fields_in.len; ++i) {
        struct LayFieldIn f = fields_in[i];
        uint32_t fa = f.align > 0U ? f.align : 1U;

        if (!f.is_bitfield) {
            uint64_t byte = (bitpos + 7ULL) / 8ULL;
            uint64_t off = lay_align_up_u64(byte, fa);
            fields_out[i] = (struct LayFieldOut){ .byte_offset = off, .bit_offset = 0ULL };
            bitpos = (off + f.size) * 8ULL;
            bits_used += f.size * 8ULL;
            if (f.has_padding) has_padding = true;
            if (fa > max_align) max_align = fa;
            last_nonzero_bf = false;
            continue;
        }

        uint64_t w = (uint64_t)f.bit_width;
        uint64_t unit_bits = f.size * 8ULL;
        uint64_t align_bits = (uint64_t)fa * 8ULL;

        if (ms) {
            if (w == 0ULL) {
                if (last_nonzero_bf) {
                    uint64_t off = lay_align_up_u64(bitpos / 8ULL, fa);
                    bitpos = off * 8ULL;
                    if (fa > max_align) max_align = fa;
                }
                last_nonzero_bf = false;
                fields_out[i] = (struct LayFieldOut){
                    .byte_offset = bitpos / 8ULL,
                    .bit_offset = bitpos,
                };
                continue;
            }
            uint64_t bit_off = 0ULL;
            if (last_nonzero_bf && ms_unit_size == f.size && w <= ms_remaining) {
                bit_off = bitpos - ms_remaining;
                ms_remaining -= w;
            } else {
                uint64_t off = lay_align_up_u64(bitpos / 8ULL, fa);
                bit_off = off * 8ULL;
                bitpos = (off + f.size) * 8ULL;
                ms_unit_size = f.size;
                ms_remaining = unit_bits - w;
                if (fa > max_align) max_align = fa;
            }
            last_nonzero_bf = true;
            fields_out[i] = (struct LayFieldOut){
                .byte_offset = bit_off / 8ULL,
                .bit_offset = bit_off,
            };
            if (f.has_name) bits_used += w;
            continue;
        }

        /* Itanium / SysV / Apple / AAPCS64 */
        uint64_t pos = bitpos;
        if (w == 0ULL || (pos % align_bits) + w > unit_bits) {
            pos = (pos + align_bits - 1ULL) / align_bits * align_bits;
        }
        fields_out[i] = (struct LayFieldOut){
            .byte_offset = pos / 8ULL,
            .bit_offset = pos,
        };
        bitpos = pos + w;
        if (f.has_name) bits_used += w;
        if (f.has_name || unnamed_affects_align) {
            if (fa > max_align) max_align = fa;
        }
    }

    uint64_t data_bytes = (bitpos + 7ULL) / 8ULL;
    uint64_t total_size = lay_align_up_u64(data_bytes, max_align);
    if (bits_used < total_size * 8ULL) has_padding = true;

    return (struct LayResult){
        .size = total_size,
        .align = max_align,
        .has_padding = has_padding,
    };
}

struct LayResult lay_record(struct LayTarget target, struct LayRecordFlags flags,
                            const struct LayFieldIn[_Slice] fields_in,
                            struct LayFieldOut[_Slice] fields_out) {
    for (size_t i = 0; i < fields_in.len; ++i) {
        if (fields_in[i].is_bitfield) {
            return lay_record_bitfield(target, flags, fields_in, fields_out);
        }
    }

    uint64_t offset = 0ULL;
    uint32_t max_align = flags.explicit_align > 0U ? flags.explicit_align : 1U;
    bool has_padding = false;

    uint32_t union_align = 1U;
    uint64_t union_size = 0ULL;
    if (flags.is_tagged_union) {
        for (size_t i = 0; i < fields_in.len; ++i) {
            if (!fields_in[i].is_union_variant) continue;
            uint32_t fa = flags.is_packed ? 1U : (fields_in[i].align > 0U ? fields_in[i].align : 1U);
            if (fa > union_align) union_align = fa;
            if (fields_in[i].size > union_size) union_size = fields_in[i].size;
            if (fields_in[i].has_padding) has_padding = true;
        }
    }

    bool union_placed = false;
    uint64_t union_off = 0ULL;
    for (size_t i = 0; i < fields_in.len; ++i) {
        if (flags.is_tagged_union && fields_in[i].is_union_variant) {
            if (!union_placed) {
                union_off = lay_align_up_u64(offset, union_align);
                if (union_off > offset) has_padding = true;
                offset = union_off + union_size;
                if (union_align > max_align) max_align = union_align;
                union_placed = true;
            }
            fields_out[i] = (struct LayFieldOut){ .byte_offset = union_off, .bit_offset = 0ULL };
            continue;
        }
        uint32_t field_align = flags.is_packed ? 1U : (fields_in[i].align > 0U ? fields_in[i].align : 1U);
        uint64_t aligned_off = lay_align_up_u64(offset, field_align);

        if (aligned_off > offset) {
            has_padding = true;
        }
        if (fields_in[i].has_padding) {
            has_padding = true;
        }

        fields_out[i] = (struct LayFieldOut){ .byte_offset = aligned_off, .bit_offset = 0ULL };
        offset = aligned_off + fields_in[i].size;
        if (field_align > max_align) {
            max_align = field_align;
        }
    }

    uint64_t total_size = lay_align_up_u64(offset, max_align);
    if (total_size > offset) {
        has_padding = true;
    }

    return (struct LayResult){
        .size = total_size,
        .align = max_align,
        .has_padding = has_padding,
    };
}

bool lay_prim_bit_cast_valid(enum LayPrimKind prim) {
    switch (prim) {
        case LAY_PRIM_CHAR:
        case LAY_PRIM_I8:
        case LAY_PRIM_U8:
        case LAY_PRIM_I16:
        case LAY_PRIM_U16:
        case LAY_PRIM_I32:
        case LAY_PRIM_U32:
        case LAY_PRIM_LONG:
        case LAY_PRIM_ULONG:
        case LAY_PRIM_LLONG:
        case LAY_PRIM_ULLONG:
        case LAY_PRIM_I64:
        case LAY_PRIM_U64:
        case LAY_PRIM_ISIZE:
        case LAY_PRIM_USIZE:
        case LAY_PRIM_F32:
        case LAY_PRIM_F64:
            return true;
        default:
            return false;
    }
}

bool lay_record_bit_cast_valid(struct LayRecordFlags flags, struct LayResult layout,
                               const struct LayFieldIn[_Slice] fields_in) {
    if (flags.is_union) return false;
    if (layout.has_padding) return false;
    for (size_t i = 0; i < fields_in.len; ++i) {
        if (fields_in[i].is_bitfield) return false;
        if (!fields_in[i].bit_cast_ok) return false;
    }
    return true;
}
