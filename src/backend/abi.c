#include "backend/abi.h"
#include "backend/native_storage.h"

#include "sema/layout.h"

#include <string.h>

/* Hardware register numbers (x86-64 ModRM encoding / AArch64 Xn). */
static const uint8_t SYSV_GPR[6] = { 7 /*rdi*/, 6 /*rsi*/, 2 /*rdx*/, 1 /*rcx*/, 8 /*r8*/, 9 /*r9*/ };
static const uint8_t WIN64_GPR[4] = { 1 /*rcx*/, 2 /*rdx*/, 8 /*r8*/, 9 /*r9*/ };
static const uint8_t SYSV_GPR_RET[2] = { 0 /*rax*/, 2 /*rdx*/ };

typedef enum ScEbClass : uint8_t { EB_NONE = 0, EB_SSE, EB_INT, EB_MEM } ScEbClass;

static ScLayout abi_layout(const ScTargetInfo *t, const ScType *ty) {
    return sc_layout_of(t, (ScType *)ty);
}

static bool abi_is_fp(const ScType *ty) {
    return ty != nullptr && ty->kind == SC_TY_PRIM && (ty->prim == SC_PRIM_F32 || ty->prim == SC_PRIM_F64);
}

static bool abi_is_aggregate(const ScType *ty) {
    return ty != nullptr && (ty->kind == SC_TY_STRUCT || ty->kind == SC_TY_SLICE);
}

/* ---- Leaf walk: visit every scalar leaf of an aggregate with its byte offset. ---- */

typedef struct ScLeafWalk {
    const ScTargetInfo *t;
    ScEbClass eb[8];      /* SysV classes per eightbyte (aggregates of 64 bytes or less) */
    bool unaligned;
    /* HFA detection */
    int hfa_kind;         /* 0 = none yet, 4 = float, 8 = double, -1 = not homogeneous */
    uint32_t leaf_count;
} ScLeafWalk;

static void abi_merge_eb(ScLeafWalk *w, uint64_t off, uint64_t size, ScEbClass c) {
    if (size == 0) return;
    uint64_t first = off / 8;
    uint64_t last = (off + size - 1) / 8;
    for (uint64_t i = first; i <= last && i < 8; ++i) {
        if (w->eb[i] == EB_INT || c == EB_INT) {
            w->eb[i] = EB_INT;
        } else if (c == EB_SSE) {
            w->eb[i] = EB_SSE;
        }
    }
}

static void abi_walk(ScLeafWalk *w, const ScType *ty, uint64_t off) {
    if (ty == nullptr) return;
    switch (ty->kind) {
        case SC_TY_STRUCT: {
            const ScStructInfo *si = ty->record;
            for (size_t f = 0; f < si->field_count; ++f) {
                const ScStructField *sf = &si->fields[f];
                if (sf->is_bitfield) {
                    /* M5b: a non-zero bitfield is INTEGER data over the bytes it covers and
                     * disqualifies an HFA; unnamed bitfields carry no data (Clang/GCC skip
                     * them when classifying eightbytes). Zero-width ones are ignored. */
                    if (sf->bit_width == 0) continue;
                    w->hfa_kind = -1;
                    if (sf->name == SC_SYM_NONE) continue;
                    uint64_t lo = sf->bit_offset / 8;
                    uint64_t hi = (sf->bit_offset + sf->bit_width - 1) / 8;
                    abi_merge_eb(w, off + lo, hi - lo + 1, EB_INT);
                    w->leaf_count++;
                    continue;
                }
                abi_walk(w, sf->type, off + sf->byte_offset);
            }
            return;
        }
        case SC_TY_ARRAY: {
            uint64_t esz = abi_layout(w->t, ty->array.elem).size;
            for (uint64_t i = 0; i < ty->array.len; ++i) {
                abi_walk(w, ty->array.elem, off + i * esz);
            }
            return;
        }
        case SC_TY_SLICE: {
            uint32_t ps = w->t->ptr_size;
            abi_merge_eb(w, off, ps, EB_INT);
            abi_merge_eb(w, off + ps, ps, EB_INT);
            w->hfa_kind = -1;
            w->leaf_count += 2;
            return;
        }
        default: {
            ScLayout l = abi_layout(w->t, ty);
            if (l.align > 0 && (off % l.align) != 0) w->unaligned = true;
            if (abi_is_fp(ty)) {
                abi_merge_eb(w, off, l.size, EB_SSE);
                int k = (int)l.size;
                if (w->hfa_kind == 0) w->hfa_kind = k;
                else if (w->hfa_kind != k) w->hfa_kind = -1;
            } else {
                abi_merge_eb(w, off, l.size, EB_INT);
                w->hfa_kind = -1;
            }
            w->leaf_count++;
            return;
        }
    }
}

static ScAbiClass abi_classify_scalar(const ScTargetInfo *t, const ScType *ty) {
    ScAbiClass c = { .pass = SC_PASS_DIRECT, .part_count = 1 };
    ScLayout l;
    if (ty->kind == SC_TY_ARRAY || ty->kind == SC_TY_FUNC) {
        /* Arrays and functions decay to pointers at a call boundary. */
        l = (ScLayout){ .size = t->ptr_size, .align = t->ptr_align };
    } else {
        l = abi_layout(t, ty);
    }
    c.size = l.size;
    c.align = l.align;
    c.scalar_size = (uint8_t)(l.size > 8 ? 8 : l.size);
    if (abi_is_fp(ty)) {
        c.is_f32 = (ty->prim == SC_PRIM_F32);
        c.parts[0] = (ScAbiPart){ .file = SC_ABI_FPR, .width = c.is_f32 ? 4 : 8, .offset = 0 };
    } else {
        c.parts[0] = (ScAbiPart){ .file = SC_ABI_GPR, .width = 8, .offset = 0 };
    }
    return c;
}

ScAbiClass sc_abi_classify(const ScTargetInfo *t, const ScType *ty, bool is_return) {
    ScAbiClass c = {};
    if (ty == nullptr || (ty->kind == SC_TY_PRIM && ty->prim == SC_PRIM_VOID)) {
        c.pass = SC_PASS_VOID;
        return c;
    }
    if (!abi_is_aggregate(ty)) {
        return abi_classify_scalar(t, ty);
    }

    ScLayout l = abi_layout(t, ty);
    c.is_aggregate = true;
    c.size = l.size;
    c.align = l.align > 0 ? l.align : 1;

    ScLeafWalk w = { .t = t };
    abi_walk(&w, ty, 0);

    switch (t->call_conv) {
        case SC_CC_SYSV_AMD64: {
            if (c.size == 0) {
                c.pass = SC_PASS_DIRECT;
                return c;
            }
            if (c.size > 16 || w.unaligned) {
                c.pass = is_return ? SC_PASS_INDIRECT : SC_PASS_STACK_COPY;
                return c;
            }
            c.pass = SC_PASS_DIRECT;
            uint64_t n = (c.size + 7) / 8;
            for (uint64_t i = 0; i < n; ++i) {
                ScEbClass ec = w.eb[i] == EB_NONE ? EB_SSE : w.eb[i];
                c.parts[c.part_count++] = (ScAbiPart){
                    .file = ec == EB_INT ? SC_ABI_GPR : SC_ABI_FPR,
                    .width = 8,
                    .offset = (uint32_t)(i * 8),
                };
            }
            return c;
        }
        case SC_CC_WIN64: {
            if (c.size == 1 || c.size == 2 || c.size == 4 || c.size == 8) {
                c.pass = SC_PASS_DIRECT;
                c.part_count = 1;
                c.parts[0] = (ScAbiPart){ .file = SC_ABI_GPR, .width = 8, .offset = 0 };
            } else {
                c.pass = SC_PASS_INDIRECT;
            }
            return c;
        }
        case SC_CC_AAPCS64:
        case SC_CC_APPLE_AAPCS64: {
            if (w.hfa_kind == 4 || w.hfa_kind == 8) {
                uint64_t base = (uint64_t)w.hfa_kind;
                uint64_t count = c.size / base;
                if (count >= 1 && count <= 4 && count * base == c.size) {
                    c.pass = SC_PASS_DIRECT;
                    for (uint64_t i = 0; i < count; ++i) {
                        c.parts[c.part_count++] = (ScAbiPart){
                            .file = SC_ABI_FPR, .width = (uint8_t)base, .offset = (uint32_t)(i * base),
                        };
                    }
                    return c;
                }
            }
            if (c.size > 16) {
                c.pass = SC_PASS_INDIRECT;
                return c;
            }
            c.pass = SC_PASS_DIRECT;
            uint64_t n = (c.size + 7) / 8;
            for (uint64_t i = 0; i < n; ++i) {
                c.parts[c.part_count++] = (ScAbiPart){
                    .file = SC_ABI_GPR, .width = 8, .offset = (uint32_t)(i * 8),
                };
            }
            return c;
        }
    }
    return c;
}

static uint32_t abi_align_up(uint32_t v, uint32_t a) {
    return (v + a - 1) & ~(a - 1);
}

static ScLirAbiLoc *abi_locs(ScArena *arena, uint32_t n) {
    ScLirAbiLoc *p = sc_arena_alloc_array(arena, ScLirAbiLoc, n > 0 ? n : 1);
    memset(p, 0, sizeof(ScLirAbiLoc) * (n > 0 ? n : 1));
    return p;
}

/* Stack-copy an aggregate: one 8-byte STACK loc per word. */
static bool abi_stack_copy(ScArena *arena, ScAbiArgLocs *a, uint32_t *nsaa, uint32_t limit) {
    uint64_t start, size, end;
    uint32_t align = a->cls.align >= 16 ? 16 : 8;
    if (!sc_native_aligned_extent(0, *nsaa, align, limit, &start) ||
        !sc_native_aligned_extent(0, a->cls.size, 8, limit, &size) ||
        !sc_native_aligned_extent(start, size, 8, limit, &end)) return false;
    uint32_t words = (uint32_t)(size / 8);
    a->cls.pass = SC_PASS_STACK_COPY;
    a->locs = abi_locs(arena, words);
    a->loc_count = words;
    for (uint32_t k = 0; k < words; ++k) {
        a->locs[k] = (ScLirAbiLoc){
            .file = SC_ABI_STACK, .width = 8, .from_mem = true,
            .mem_off = k * 8, .stack_off = (uint32_t)start + k * 8,
        };
    }
    *nsaa = (uint32_t)end;
    return true;
}

/* Darwin's named HFA fallback uses consecutive element-width slots at
 * the aggregate's natural alignment. Generic AAPCS64 pads to eight bytes. */
static bool abi_apple_hfa_stack(ScArena *arena, ScAbiArgLocs *a, uint32_t *nsaa, uint32_t limit) {
    uint64_t start, end;
    if (!sc_native_aligned_extent(0, *nsaa, a->cls.align, limit, &start) ||
        !sc_native_aligned_extent(start, a->cls.size, a->cls.align, limit, &end)) return false;
    a->cls.pass = SC_PASS_STACK_COPY;
    a->loc_count = a->cls.part_count;
    a->locs = abi_locs(arena, a->loc_count);
    for (uint32_t k = 0; k < a->loc_count; ++k) {
        const ScAbiPart *part = &a->cls.parts[k];
        a->locs[k] = (ScLirAbiLoc){
            .file = SC_ABI_STACK, .width = part->width, .from_mem = true,
            .mem_off = part->offset, .stack_off = (uint32_t)start + part->offset,
        };
    }
    *nsaa = (uint32_t)end;
    return true;
}

static bool abi_stack_scalar(uint32_t *nsaa, uint32_t size, bool apple, uint32_t limit, ScLirAbiLoc *loc) {
    uint32_t slot = 8;
    if (apple && size > 0 && size < 8) slot = size;
    uint64_t end;
    if (!sc_native_aligned_extent(*nsaa, slot, slot, limit, &end)) return false;
    *loc = (ScLirAbiLoc){ .file = SC_ABI_STACK, .width = (uint8_t)slot, .stack_off = (uint32_t)end - slot };
    *nsaa = (uint32_t)end;
    return true;
}

bool sc_abi_compute_sig(ScArena *arena, const ScTargetInfo *t,
                        const ScType *ret_ty, ScType *const *param_tys, size_t param_count,
                        ScAbiSig *out) {
    /* Leave space for the saved FP/return address and the Win64 home area
     * in signed displacements. Leave the outgoing reservation 16-aligned. */
    uint32_t stack_limit = ((uint32_t)INT32_MAX - 16 - t->shadow_space) & ~UINT32_C(15);
    memset(out, 0, sizeof(*out));
    out->ret = sc_abi_classify(t, ret_ty, true);

    bool is_x86 = (t->arch == SC_ARCH_X86_64);
    bool apple = (t->call_conv == SC_CC_APPLE_AAPCS64);
    uint32_t ngrn = 0, nsrn = 0, nsaa = 0;

    /* ---- Return value ---- */
    out->sret_ret_loc = (ScLirAbiLoc){ .file = SC_ABI_GPR, .width = 8, .reg = 0 };
    if (out->ret.pass == SC_PASS_INDIRECT) {
        out->has_sret = true;
        if (t->call_conv == SC_CC_SYSV_AMD64) {
            out->sret_loc = (ScLirAbiLoc){ .file = SC_ABI_GPR, .width = 8, .reg = SYSV_GPR[0] };
            ngrn = 1;
        } else if (t->call_conv == SC_CC_WIN64) {
            out->sret_loc = (ScLirAbiLoc){ .file = SC_ABI_GPR, .width = 8, .reg = WIN64_GPR[0] };
            ngrn = 1; /* positional slot 0 */
        } else {
            out->sret_loc = (ScLirAbiLoc){ .file = SC_ABI_GPR, .width = 8, .reg = 8 /*x8*/ };
        }
    } else if (out->ret.pass == SC_PASS_DIRECT) {
        uint32_t gi = 0, fi = 0;
        for (uint8_t p = 0; p < out->ret.part_count; ++p) {
            const ScAbiPart *pt = &out->ret.parts[p];
            ScLirAbiLoc l = { .file = pt->file, .width = pt->width, .from_mem = out->ret.is_aggregate,
                              .mem_off = pt->offset };
            if (pt->file == SC_ABI_GPR) {
                l.reg = is_x86 ? SYSV_GPR_RET[gi < 2 ? gi : 1] : (uint8_t)gi;
                gi++;
            } else {
                l.reg = (uint8_t)fi++;
            }
            out->ret_locs[out->ret_loc_count++] = l;
        }
    }

    /* ---- Parameters ---- */
    if (t->call_conv == SC_CC_WIN64 && param_count > stack_limit / 8 + (4 - ngrn)) return false;
    out->arg_count = param_count;
    out->args = sc_arena_alloc_array(arena, ScAbiArgLocs, param_count > 0 ? param_count : 1);
    memset(out->args, 0, sizeof(ScAbiArgLocs) * (param_count > 0 ? param_count : 1));
    for (size_t i = 0; i < param_count; ++i) {
        ScAbiArgLocs *a = &out->args[i];
        a->cls = sc_abi_classify(t, param_tys[i], false);

        if (t->call_conv == SC_CC_WIN64) {
            /* Positional: argument i (after sret) owns slot ngrn in both files. */
            uint32_t slot = ngrn++;
            a->locs = abi_locs(arena, 1);
            a->loc_count = 1;
            if (slot < 4) {
                if (a->cls.pass == SC_PASS_DIRECT && !a->cls.is_aggregate && a->cls.parts[0].file == SC_ABI_FPR) {
                    a->locs[0] = (ScLirAbiLoc){ .file = SC_ABI_FPR, .width = a->cls.parts[0].width, .reg = (uint8_t)slot };
                    nsrn++;
                } else {
                    a->locs[0] = (ScLirAbiLoc){ .file = SC_ABI_GPR, .width = 8, .reg = WIN64_GPR[slot],
                                                .from_mem = a->cls.pass == SC_PASS_DIRECT && a->cls.is_aggregate };
                }
            } else {
                a->locs[0] = (ScLirAbiLoc){ .file = SC_ABI_STACK, .width = 8, .stack_off = (slot - 4) * 8,
                                            .from_mem = a->cls.pass == SC_PASS_DIRECT && a->cls.is_aggregate };
                if (a->cls.pass == SC_PASS_DIRECT && !a->cls.is_aggregate && a->cls.is_f32) {
                    a->locs[0].width = 4;
                }
                nsaa = (slot - 3) * 8;
            }
            continue;
        }

        uint32_t max_gpr = is_x86 ? 6 : 8;
        const uint32_t max_fpr = 8;

        if (a->cls.pass == SC_PASS_STACK_COPY) {
            if (!abi_stack_copy(arena, a, &nsaa, stack_limit)) return false;
            continue;
        }
        if (a->cls.pass == SC_PASS_INDIRECT) {
            /* Pointer to a caller-owned copy: travels like a pointer scalar. */
            a->locs = abi_locs(arena, 1);
            a->loc_count = 1;
            if (ngrn < max_gpr) {
                a->locs[0] = (ScLirAbiLoc){ .file = SC_ABI_GPR, .width = 8,
                                            .reg = is_x86 ? SYSV_GPR[ngrn] : (uint8_t)ngrn };
                ngrn++;
            } else {
                if (!abi_stack_scalar(&nsaa, 8, false, stack_limit, &a->locs[0])) return false;
                if (!is_x86) ngrn = max_gpr;
            }
            continue;
        }

        /* DIRECT: count registers needed in each file. */
        uint32_t need_g = 0, need_f = 0;
        for (uint8_t p = 0; p < a->cls.part_count; ++p) {
            if (a->cls.parts[p].file == SC_ABI_GPR) need_g++; else need_f++;
        }
        uint32_t g0 = ngrn;
        if (!is_x86 && !apple && a->cls.is_aggregate && a->cls.align >= 16 && need_g == 2) {
            g0 = abi_align_up(ngrn, 2); /* Generic AAPCS64 C.10 */
        }
        bool fits = (g0 + need_g <= max_gpr) && (nsrn + need_f <= max_fpr);
        if (!fits) {
            if (!is_x86) {
                if (need_f > 0) nsrn = max_fpr; /* AAPCS64 C.3 */
                if (need_g > 0) ngrn = max_gpr; /* AAPCS64 C.13 */
            }
            if (a->cls.is_aggregate) {
                if (apple && need_f != 0) {
                    if (!abi_apple_hfa_stack(arena, a, &nsaa, stack_limit)) return false;
                } else if (!abi_stack_copy(arena, a, &nsaa, stack_limit)) return false;
            } else {
                a->locs = abi_locs(arena, 1);
                a->loc_count = 1;
                if (!abi_stack_scalar(&nsaa, a->cls.scalar_size, apple, stack_limit, &a->locs[0])) return false;
                if (a->cls.is_f32 && !apple) a->locs[0].width = 8;
            }
            continue;
        }
        ngrn = g0;
        a->locs = abi_locs(arena, a->cls.part_count);
        a->loc_count = a->cls.part_count;
        for (uint8_t p = 0; p < a->cls.part_count; ++p) {
            const ScAbiPart *pt = &a->cls.parts[p];
            ScLirAbiLoc l = { .file = pt->file, .width = pt->width,
                              .from_mem = a->cls.is_aggregate, .mem_off = pt->offset };
            if (pt->file == SC_ABI_GPR) {
                l.reg = is_x86 ? SYSV_GPR[ngrn] : (uint8_t)ngrn;
                ngrn++;
            } else {
                l.reg = (uint8_t)nsrn++;
            }
            a->locs[p] = l;
        }
    }

    out->stack_bytes = abi_align_up(nsaa, 8);
    out->fpr_used = (uint8_t)(nsrn > 8 ? 8 : nsrn);
    return true;
}
