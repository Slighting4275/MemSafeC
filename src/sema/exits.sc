/*
 * Scope-exit planning, drop-plan classification, drop-flag formatting, and
 * exit-stack growth in pure Safe C23 (Stage 17c).
 *
 * Emitted as a standalone library unit (`exits_sc.{c,h}`) by Stage 0 and
 * wrapped by `src/sema/exits_host.c` to preserve the exact `src/sema/exits.h`
 * ABI. Zero `__unsafe`, zero heap allocation, `<stddef.h>` and `<stdint.h>`
 * only, and explicit unsigned numeric constants for byte-identical emission
 * across glibc, musl, and all five compiler targets.
 */

#include <stddef.h>
#include <stdint.h>

enum ExKind : uint8_t {
    EX_DEFER = 0U,
    EX_DROP = 1U,
    EX_ARENA = 2U,
};

enum ExOwns : uint8_t {
    EX_OWNS_UNKNOWN = 0U,
    EX_OWNS_YES = 1U,
    EX_OWNS_NO = 2U,
    EX_OWNS_MAYBE = 3U,
};

enum ExDropGuard : uint8_t {
    EX_GUARD_SKIP = 0U,
    EX_GUARD_ALWAYS = 1U,
    EX_GUARD_SCOPE_FLAG = 2U,
    EX_GUARD_SAVED_FLAG = 3U,
};

enum ExShortDrop : uint8_t {
    EX_SHORT_NONE = 0U,
    EX_SHORT_HANDLE = 1U,
    EX_SHORT_PTR_VALUE = 2U,
    EX_SHORT_PTR_FREE = 3U,
    EX_SHORT_PTR_SIZED = 4U,
    EX_SHORT_SLICE = 5U,
    EX_SHORT_RECORD_VALUE = 6U,
};

enum ExTypeKind : uint8_t {
    EX_TY_OTHER = 0U,
    EX_TY_PTR = 1U,
    EX_TY_SLICE = 2U,
    EX_TY_STRUCT = 3U,
    EX_TY_PRIM_VOID = 4U,
};

struct ExEntry {
    enum ExKind kind;
    uint32_t depth;
};

struct ExLenPlan {
    bool ok;
    size_t len;
};

struct ExDropIn {
    bool returned;
    enum ExOwns owns;
    bool overwrite;
    bool has_full_body;
    bool has_native_call;
    enum ExTypeKind ty_kind;
    bool ty_owned;
    bool has_drop_fn;
    enum ExTypeKind inner_kind;
    bool inner_has_drop_ptr_fn;
    bool inner_has_drop_fn;
};

struct ExDropOut {
    enum ExDropGuard guard;
    bool use_overwrite_guard;
    bool want_native_nonnull;
    enum ExShortDrop short_drop;
    bool use_inner_drop_ptr;
    bool use_inner_drop;
    bool use_record_drop;
};

struct ExGrowPlan {
    bool ok;
    size_t new_cap;
    size_t bytes;
};

struct ExLenPlan ex_drop_flag_len(size_t base_len) {
    if (base_len > (size_t)18446744073709551615ULL - 9U) {
        return (struct ExLenPlan){ .ok = false, .len = 0U };
    }
    return (struct ExLenPlan){ .ok = true, .len = base_len + 9U };
}

size_t ex_format_drop_flag(const uint8_t[_Slice] base, uint8_t[_Slice] dst) {
    dst[0U] = (uint8_t)95U;
    dst[1U] = (uint8_t)115U;
    dst[2U] = (uint8_t)99U;
    dst[3U] = (uint8_t)95U;
    dst[4U] = (uint8_t)108U;
    dst[5U] = (uint8_t)105U;
    dst[6U] = (uint8_t)118U;
    dst[7U] = (uint8_t)101U;
    dst[8U] = (uint8_t)95U;
    for (size_t i = 0U; i < base.len; ++i) {
        dst[9U + i] = base[i];
    }
    return 9U + base.len;
}

struct ExDropOut ex_drop_plan(struct ExDropIn in) {
    struct ExDropOut out = {
        .guard = EX_GUARD_SKIP,
        .use_overwrite_guard = false,
        .want_native_nonnull = false,
        .short_drop = EX_SHORT_NONE,
        .use_inner_drop_ptr = false,
        .use_inner_drop = false,
        .use_record_drop = false,
    };
    if (in.returned || in.owns == EX_OWNS_NO) {
        return out;
    }
    out.guard = EX_GUARD_ALWAYS;
    if (in.owns == EX_OWNS_MAYBE) {
        out.guard = in.overwrite ? EX_GUARD_SAVED_FLAG : EX_GUARD_SCOPE_FLAG;
        out.use_overwrite_guard = in.overwrite;
    }
    if (in.has_native_call && in.ty_kind == EX_TY_PTR) {
        out.want_native_nonnull = true;
    }
    if (in.has_full_body) {
        return out;
    }
    if (in.ty_kind == EX_TY_PTR && in.ty_owned) {
        if (in.inner_kind == EX_TY_STRUCT && in.inner_has_drop_ptr_fn) {
            out.short_drop = EX_SHORT_HANDLE;
            out.use_inner_drop_ptr = true;
        } else if (in.inner_kind == EX_TY_STRUCT && in.inner_has_drop_fn) {
            out.short_drop = EX_SHORT_PTR_VALUE;
            out.use_inner_drop = true;
        } else if (in.inner_kind == EX_TY_PRIM_VOID) {
            out.short_drop = EX_SHORT_PTR_FREE;
        } else {
            out.short_drop = EX_SHORT_PTR_SIZED;
        }
    } else if (in.ty_kind == EX_TY_SLICE && in.ty_owned) {
        out.short_drop = EX_SHORT_SLICE;
    } else if (in.ty_kind == EX_TY_STRUCT && in.has_drop_fn) {
        out.short_drop = EX_SHORT_RECORD_VALUE;
        out.use_record_drop = true;
    }
    return out;
}

struct ExGrowPlan ex_plan_grow(size_t count, size_t cap, size_t elem_size) {
    if (count < cap) {
        return (struct ExGrowPlan){ .ok = true, .new_cap = cap, .bytes = 0U };
    }
    if (elem_size == 0U) {
        return (struct ExGrowPlan){ .ok = false, .new_cap = 0U, .bytes = 0U };
    }
    size_t max_size = (size_t)18446744073709551615ULL;
    size_t nc = 16U;
    if (cap != 0U) {
        if (cap > max_size / 2U) {
            return (struct ExGrowPlan){ .ok = false, .new_cap = 0U, .bytes = 0U };
        }
        nc = cap * 2U;
    }
    if (nc > max_size / elem_size) {
        return (struct ExGrowPlan){ .ok = false, .new_cap = 0U, .bytes = 0U };
    }
    return (struct ExGrowPlan){ .ok = true, .new_cap = nc, .bytes = nc * elem_size };
}

size_t ex_pop_count(const struct ExEntry[_Slice] entries, uint32_t depth) {
    size_t n = entries.len;
    while (n > 0U && entries[n - 1U].depth >= depth) {
        --n;
    }
    return n;
}

size_t ex_plan_first(const struct ExEntry[_Slice] entries, uint32_t target_depth) {
    size_t first = entries.len;
    while (first > 0U && entries[first - 1U].depth > target_depth) {
        --first;
    }
    return first;
}

uint32_t ex_plan_order(const struct ExEntry[_Slice] entries, size_t first, bool with_arenas,
                       uint32_t[_Slice] out_indices) {
    uint32_t out_count = 0U;
    size_t end = entries.len;
    while (end > first) {
        size_t begin = end;
        uint32_t depth = entries[end - 1U].depth;
        while (begin > first && entries[begin - 1U].depth == depth) {
            --begin;
        }
        for (size_t i = end; i > begin; --i) {
            if (entries[i - 1U].kind == EX_DEFER) {
                out_indices[out_count] = (uint32_t)(i - 1U);
                ++out_count;
            }
        }
        for (size_t i = end; i > begin; --i) {
            if (entries[i - 1U].kind == EX_DROP) {
                out_indices[out_count] = (uint32_t)(i - 1U);
                ++out_count;
            }
        }
        if (with_arenas) {
            for (size_t i = end; i > begin; --i) {
                if (entries[i - 1U].kind == EX_ARENA) {
                    out_indices[out_count] = (uint32_t)(i - 1U);
                    ++out_count;
                }
            }
        }
        end = begin;
    }
    return out_count;
}
