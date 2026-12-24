#include "backend/enc.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * M5a: foreign relocatable object input (`--link-obj`) and final call
 * resolution for native Backend B.
 *
 * A foreign object (ELF64 ET_REL for x86-64 / AArch64, or COFF AMD64) is merged
 * into the native .text image: its code and read-only data sections are
 * appended to the code buffer, its global code symbols become callable,
 * and its undefined symbols resolve against native Safe C23 functions. Because
 * every merged section lives inside .text, all supported relocations are
 * text-relative and need no linker-specific address. The text base is page
 * aligned on every target, so AArch64 ADRP page arithmetic on text offsets is
 * exact.
 *
 * Scope (deliberately narrow, used for C-ABI differential verification and
 * small freestanding C helpers): position-independent, freestanding objects
 * with no writable data (.data / .bss), no TLS and no GOT-dependent
 * references. Anything else is rejected with a diagnostic, never mislinked.
 * Recommended flags: clang -c -O1 -ffreestanding -fno-builtin -fPIE
 *   -fvisibility=hidden -fno-stack-protector -fno-asynchronous-unwind-tables
 *   -fno-jump-tables (Windows: also -mno-stack-arg-probe).
 */

static void lo_err(char *err, size_t errlen, const char *fmt, ...) {
    if (err == nullptr || errlen == 0) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
}

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t rd64(const uint8_t *p) { return (uint64_t)rd32(p) | ((uint64_t)rd32(p + 4) << 32); }
static void wr32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static void wr64(uint8_t *p, uint64_t v) { wr32(p, (uint32_t)v); wr32(p + 4, (uint32_t)(v >> 32)); }

static const ScFuncSpan *lo_find_symbol(const ScCodeObj *obj, ScSymId name) {
    if (name == SC_SYM_NONE) return nullptr;
    for (size_t f = 0; f < obj->func_count; ++f) {
        if (obj->funcs[f].name == name) return &obj->funcs[f];
    }
    return nullptr;
}

static void lo_append(ScCodeObj *obj, const uint8_t *src, uint64_t len, uint64_t align, uint8_t pad) {
    if (align < 1) align = 1;
    while ((obj->code_len % align) != 0) sc_codeobj_emit_u8(obj, pad);
    for (uint64_t i = 0; i < len; ++i) sc_codeobj_emit_u8(obj, src != nullptr ? src[i] : 0);
}

static bool lo_fits_i32(int64_t v) { return v >= INT32_MIN && v <= INT32_MAX; }

/* ---------------------------------------------------------------------------
 * Relocation application (offsets are code-buffer offsets)
 * ------------------------------------------------------------------------- */

static bool lo_apply_x64(ScCodeObj *obj, uint32_t type, uint64_t P, int64_t S, int64_t A,
                         char *err, size_t errlen) {
    uint8_t *p = obj->code + P;
    int64_t v = S + A - (int64_t)P;
    switch (type) {
        case 2:  /* R_X86_64_PC32 */
        case 4:  /* R_X86_64_PLT32 */
            if (!lo_fits_i32(v)) { lo_err(err, errlen, "R_X86_64_PC32 out of range"); return false; }
            wr32(p, (uint32_t)(int32_t)v);
            return true;
        case 24: /* R_X86_64_PC64 */
            wr64(p, (uint64_t)v);
            return true;
        case 9:  /* R_X86_64_GOTPCREL */
        case 41: /* R_X86_64_GOTPCRELX */
        case 42: /* R_X86_64_REX_GOTPCRELX: relax `mov reg, [rip+GOT]` to `lea reg, [rip+sym]` */
            if (P >= 2 && p[-2] == 0x8B) {
                p[-2] = 0x8D;
            } else if (P >= 2 && p[-2] == 0xFF && p[-1] == 0x15) {
                p[-2] = 0x67; p[-1] = 0xE8; /* call [rip+GOT] -> addr32 call sym */
            } else {
                lo_err(err, errlen, "unsupported GOT-relative x86-64 relocation (compile with -fvisibility=hidden)");
                return false;
            }
            if (!lo_fits_i32(v)) { lo_err(err, errlen, "GOTPCREL relaxation out of range"); return false; }
            wr32(p, (uint32_t)(int32_t)v);
            return true;
        default:
            lo_err(err, errlen, "unsupported x86-64 ELF relocation type %u (absolute or TLS; compile with -fPIE)", type);
            return false;
    }
}

static bool lo_apply_a64(ScCodeObj *obj, uint32_t type, uint64_t P, int64_t S, int64_t A,
                         char *err, size_t errlen) {
    uint8_t *p = obj->code + P;
    uint32_t insn = rd32(p);
    int64_t X = S + A;
    switch (type) {
        case 260: /* R_AARCH64_PREL64 */
            wr64(p, (uint64_t)(X - (int64_t)P));
            return true;
        case 261: /* R_AARCH64_PREL32 */
            wr32(p, (uint32_t)(int32_t)(X - (int64_t)P));
            return true;
        case 274: { /* R_AARCH64_ADR_PREL_LO21 */
            int64_t d = X - (int64_t)P;
            insn = (insn & 0x9F00001FU) | (((uint32_t)d & 3U) << 29) | ((((uint32_t)d >> 2) & 0x7FFFFU) << 5);
            wr32(p, insn);
            return true;
        }
        case 275: /* R_AARCH64_ADR_PREL_PG_HI21 */
        case 276: { /* R_AARCH64_ADR_PREL_PG_HI21_NC */
            int64_t d = ((X & ~0xFFFLL) - ((int64_t)P & ~0xFFFLL)) >> 12;
            insn = (insn & 0x9F00001FU) | (((uint32_t)d & 3U) << 29) | ((((uint32_t)d >> 2) & 0x7FFFFU) << 5);
            wr32(p, insn);
            return true;
        }
        case 277: /* R_AARCH64_ADD_ABS_LO12_NC */
            insn = (insn & ~(0xFFFU << 10)) | (((uint32_t)X & 0xFFFU) << 10);
            wr32(p, insn);
            return true;
        case 278: case 284: case 285: case 286: case 299: { /* LDST{8,16,32,64,128}_ABS_LO12_NC */
            uint32_t sh = type == 278 ? 0 : type == 284 ? 1 : type == 285 ? 2 : type == 286 ? 3 : 4;
            insn = (insn & ~(0xFFFU << 10)) | ((((uint32_t)X & 0xFFFU) >> sh) << 10);
            wr32(p, insn);
            return true;
        }
        case 282: /* R_AARCH64_JUMP26 */
        case 283: { /* R_AARCH64_CALL26 */
            int64_t d = (X - (int64_t)P) >> 2;
            insn = (insn & 0xFC000000U) | ((uint32_t)d & 0x3FFFFFFU);
            wr32(p, insn);
            return true;
        }
        case 280: { /* R_AARCH64_CONDBR19 */
            int64_t d = (X - (int64_t)P) >> 2;
            insn = (insn & ~(0x7FFFFU << 5)) | (((uint32_t)d & 0x7FFFFU) << 5);
            wr32(p, insn);
            return true;
        }
        case 279: { /* R_AARCH64_TSTBR14 */
            int64_t d = (X - (int64_t)P) >> 2;
            insn = (insn & ~(0x3FFFU << 5)) | (((uint32_t)d & 0x3FFFU) << 5);
            wr32(p, insn);
            return true;
        }
        default:
            lo_err(err, errlen, "unsupported AArch64 ELF relocation type %u (absolute, GOT or TLS; compile with -fPIE -fvisibility=hidden)", type);
            return false;
    }
}

/* ---------------------------------------------------------------------------
 * ELF64 ET_REL
 * ------------------------------------------------------------------------- */

static bool lo_link_elf(ScCodeObj *obj, ScInterner *intern, const ScTargetInfo *t,
                        const uint8_t *buf, size_t len, const char *path, char *err, size_t errlen) {
    if (len < 64 || buf[4] != 2 || buf[5] != 1 || rd16(buf + 16) != 1) {
        lo_err(err, errlen, "%s: not a little-endian ELF64 relocatable object", path);
        return false;
    }
    uint16_t mach = rd16(buf + 18);
    bool is_x64 = (mach == 62);
    if ((t->arch == SC_ARCH_X86_64 && mach != 62) || (t->arch == SC_ARCH_AARCH64 && mach != 183)) {
        lo_err(err, errlen, "%s: ELF machine %u does not match target %s", path, mach, t->triple);
        return false;
    }
    uint64_t shoff = rd64(buf + 0x28);
    uint16_t shnum = rd16(buf + 0x3C);
    uint16_t shstrndx = rd16(buf + 0x3E);
    if (shoff + (uint64_t)shnum * 64 > len || shstrndx >= shnum) {
        lo_err(err, errlen, "%s: truncated ELF section table", path);
        return false;
    }
#define SH(i) (buf + shoff + (uint64_t)(i) * 64)
    const uint8_t *shstr = buf + rd64(SH(shstrndx) + 24);
    int64_t *sec_base = calloc(shnum, sizeof(int64_t));
    if (sec_base == nullptr) abort();
    for (uint16_t i = 0; i < shnum; ++i) sec_base[i] = -1;

    bool ok = true;
    uint16_t symtab = 0;
    /* 1. Place allocatable sections inside .text */
    for (uint16_t i = 1; i < shnum && ok; ++i) {
        const uint8_t *sh = SH(i);
        uint32_t type = rd32(sh + 4);
        uint64_t flags = rd64(sh + 8);
        uint64_t size = rd64(sh + 32);
        const char *name = (const char *)(shstr + rd32(sh));
        if (type == 2) symtab = i;
        if (type == 9) { lo_err(err, errlen, "%s: REL (non-RELA) relocations unsupported", path); ok = false; break; }
        if (!(flags & 2U) || size == 0) continue;            /* not SHF_ALLOC or empty */
        if (strcmp(name, ".eh_frame") == 0) continue;
        if (flags & 0x400U) { lo_err(err, errlen, "%s: TLS section '%s' unsupported", path, name); ok = false; break; }
        if (flags & 1U) {
            lo_err(err, errlen, "%s: writable section '%s' (%llu bytes) unsupported by --link-obj",
                   path, name, (unsigned long long)size);
            ok = false;
            break;
        }
        if (type != 1 && type != 8) continue;                 /* PROGBITS / NOBITS only */
        uint64_t align = rd64(sh + 48);
        if (flags & 4U && align < 16) align = 16;
        uint8_t pad = (flags & 4U) ? (is_x64 ? 0xCC : 0x00) : 0x00;
        while ((obj->code_len % (align ? align : 1)) != 0) sc_codeobj_emit_u8(obj, pad);
        sec_base[i] = (int64_t)obj->code_len;
        lo_append(obj, type == 8 ? nullptr : buf + rd64(sh + 24), size, 1, 0);
    }
    if (ok && symtab == 0) { lo_err(err, errlen, "%s: no symbol table", path); ok = false; }

    const uint8_t *syms = nullptr, *strtab = nullptr;
    size_t nsyms = 0;
    if (ok) {
        syms = buf + rd64(SH(symtab) + 24);
        nsyms = (size_t)(rd64(SH(symtab) + 32) / 24);
        strtab = buf + rd64(SH(rd32(SH(symtab) + 40)) + 24);
        /* 2. Export defined global symbols and record which are callable */
        for (size_t s = 1; s < nsyms && ok; ++s) {
            const uint8_t *sy = syms + s * 24;
            uint8_t bind = sy[4] >> 4;
            uint16_t shndx = rd16(sy + 6);
            if ((bind != 1 && bind != 2) || shndx == 0 || shndx >= shnum || sec_base[shndx] < 0) continue;
            const char *nm = (const char *)(strtab + rd32(sy));
            ScSymId id = sc_intern(intern, nm);
            if (lo_find_symbol(obj, id) != nullptr) {
                lo_err(err, errlen, "%s: symbol '%s' is defined both natively and in the object", path, nm);
                ok = false;
                break;
            }
            uint32_t start = (uint32_t)(sec_base[shndx] + (int64_t)rd64(sy + 8));
            sc_codeobj_add_func(obj, id, start, start + (uint32_t)rd64(sy + 16), 0);
            obj->funcs[obj->func_count - 1].is_foreign = true;
            obj->funcs[obj->func_count - 1].is_foreign_data = (rd64(SH(shndx) + 8) & 4U) == 0;
        }
    }
    /* 3. Apply relocations for placed sections */
    for (uint16_t i = 1; i < shnum && ok; ++i) {
        const uint8_t *sh = SH(i);
        if (rd32(sh + 4) != 4) continue;                      /* SHT_RELA */
        uint32_t target_sec = rd32(sh + 44);
        if (target_sec >= shnum || sec_base[target_sec] < 0) continue;
        const uint8_t *rel = buf + rd64(sh + 24);
        size_t nrel = (size_t)(rd64(sh + 32) / 24);
        for (size_t r = 0; r < nrel && ok; ++r) {
            const uint8_t *re = rel + r * 24;
            uint64_t P = (uint64_t)sec_base[target_sec] + rd64(re);
            uint64_t info = rd64(re + 8);
            uint32_t rtype = (uint32_t)(info & 0xFFFFFFFFU);
            uint32_t sidx = (uint32_t)(info >> 32);
            int64_t A = (int64_t)rd64(re + 16);
            if (sidx >= nsyms) { lo_err(err, errlen, "%s: bad relocation symbol", path); ok = false; break; }
            const uint8_t *sy = syms + (size_t)sidx * 24;
            uint16_t shndx = rd16(sy + 6);
            int64_t S = 0;
            if (shndx == 0) {
                const char *nm = (const char *)(strtab + rd32(sy));
                const ScFuncSpan *sym = lo_find_symbol(obj, sc_intern(intern, nm));
                if (sym == nullptr) {
                    lo_err(err, errlen, "%s: undefined symbol '%s' (not a native Safe C23 function)", path, nm);
                    ok = false;
                    break;
                }
                S = sym->start_off;
            } else if (shndx < shnum && sec_base[shndx] >= 0) {
                S = sec_base[shndx] + (int64_t)rd64(sy + 8);
            } else {
                lo_err(err, errlen, "%s: relocation against unsupported section index %u", path, shndx);
                ok = false;
                break;
            }
            ok = is_x64 ? lo_apply_x64(obj, rtype, P, S, A, err, errlen)
                        : lo_apply_a64(obj, rtype, P, S, A, err, errlen);
        }
    }
#undef SH
    free(sec_base);
    return ok;
}

/* ---------------------------------------------------------------------------
 * COFF AMD64
 * ------------------------------------------------------------------------- */

static void lo_coff_name(const uint8_t *nm8, const uint8_t *strtab, char out[256]) {
    if (rd32(nm8) == 0 && strtab != nullptr) {
        snprintf(out, 256, "%s", (const char *)(strtab + rd32(nm8 + 4)));
    } else {
        memcpy(out, nm8, 8);
        out[8] = '\0';
    }
}

static bool lo_link_coff(ScCodeObj *obj, ScInterner *intern, const ScTargetInfo *t,
                         const uint8_t *buf, size_t len, const char *path, char *err, size_t errlen) {
    (void)t;
    uint16_t nsec = rd16(buf + 2);
    uint32_t symoff = rd32(buf + 8);
    uint32_t nsym = rd32(buf + 12);
    uint16_t optsz = rd16(buf + 16);
    size_t sec_tab = 20U + optsz;
    if (sec_tab + (size_t)nsec * 40 > len || symoff + (size_t)nsym * 18 + 4 > len) {
        lo_err(err, errlen, "%s: truncated COFF object", path);
        return false;
    }
    const uint8_t *strtab = buf + symoff + (size_t)nsym * 18;
    int64_t *sec_base = calloc((size_t)nsec + 1, sizeof(int64_t));
    if (sec_base == nullptr) abort();
    for (size_t i = 0; i <= nsec; ++i) sec_base[i] = -1;
    bool ok = true;

    /* 1. Place code and read-only data inside .text (sections are 1-based) */
    for (uint16_t i = 0; i < nsec && ok; ++i) {
        const uint8_t *sh = buf + sec_tab + (size_t)i * 40;
        char name[256];
        if (sh[0] == '/') snprintf(name, sizeof name, "%s", (const char *)(strtab + atoi((const char *)sh + 1)));
        else { memcpy(name, sh, 8); name[8] = '\0'; }
        uint32_t ch = rd32(sh + 36);
        uint32_t size = rd32(sh + 16);
        if (size == 0) continue;
        if (ch & (0x200U | 0x800U | 0x02000000U)) continue;  /* LNK_INFO, LNK_REMOVE, DISCARDABLE */
        if (strcmp(name, ".pdata") == 0 || strcmp(name, ".xdata") == 0 || strncmp(name, ".debug", 6) == 0 ||
            strcmp(name, ".llvm_addrsig") == 0) continue;
        if (ch & 0x80000000U) {
            lo_err(err, errlen, "%s: writable section '%s' (%u bytes) unsupported by --link-obj", path, name, size);
            ok = false;
            break;
        }
        if (ch & 0x80U) {
            lo_err(err, errlen, "%s: uninitialized section '%s' unsupported by --link-obj", path, name);
            ok = false;
            break;
        }
        uint32_t al_code = (ch >> 20) & 0xFU;
        uint64_t align = al_code ? (1ULL << (al_code - 1)) : 16;
        bool is_code = (ch & 0x20U) != 0;
        if (is_code && align < 16) align = 16;
        while ((obj->code_len % align) != 0) sc_codeobj_emit_u8(obj, is_code ? 0xCC : 0x00);
        sec_base[i + 1] = (int64_t)obj->code_len;
        lo_append(obj, buf + rd32(sh + 20), size, 1, 0);
    }
    /* 2. Export external definitions */
    for (uint32_t s = 0; s < nsym && ok; s += 1U + buf[symoff + (size_t)s * 18 + 17]) {
        const uint8_t *sy = buf + symoff + (size_t)s * 18;
        int16_t secn = (int16_t)rd16(sy + 12);
        uint8_t sclass = sy[16];
        if (sclass != 2 || secn <= 0 || secn > nsec || sec_base[secn] < 0) continue;
        char nm[256];
        lo_coff_name(sy, strtab, nm);
        ScSymId id = sc_intern(intern, nm);
        if (lo_find_symbol(obj, id) != nullptr) {
            lo_err(err, errlen, "%s: symbol '%s' is defined both natively and in the object", path, nm);
            ok = false;
            break;
        }
        uint32_t start = (uint32_t)(sec_base[secn] + rd32(sy + 8));
        sc_codeobj_add_func(obj, id, start, start, 0);
        obj->funcs[obj->func_count - 1].is_foreign = true;
        const uint8_t *sh = buf + sec_tab + 40U * (uint32_t)(secn - 1);
        obj->funcs[obj->func_count - 1].is_foreign_data = (rd32(sh + 36) & 0x20000000U) == 0;
    }
    /* 3. Relocations */
    for (uint16_t i = 0; i < nsec && ok; ++i) {
        if (sec_base[i + 1] < 0) continue;
        const uint8_t *sh = buf + sec_tab + (size_t)i * 40;
        uint32_t reloff = rd32(sh + 24);
        uint16_t nrel = rd16(sh + 32);
        for (uint16_t r = 0; r < nrel && ok; ++r) {
            const uint8_t *re = buf + reloff + (size_t)r * 10;
            uint64_t P = (uint64_t)sec_base[i + 1] + rd32(re);
            uint32_t sidx = rd32(re + 4);
            uint16_t type = rd16(re + 8);
            if (sidx >= nsym) { lo_err(err, errlen, "%s: bad COFF relocation symbol", path); ok = false; break; }
            const uint8_t *sy = buf + symoff + (size_t)sidx * 18;
            int16_t secn = (int16_t)rd16(sy + 12);
            int64_t S = 0;
            char nm[256];
            lo_coff_name(sy, strtab, nm);
            if (secn == 0) {
                const ScFuncSpan *sym = lo_find_symbol(obj, sc_intern(intern, nm));
                if (sym == nullptr) {
                    lo_err(err, errlen, "%s: undefined symbol '%s' (not a native Safe C23 function)", path, nm);
                    ok = false;
                    break;
                }
                S = sym->start_off;
            } else if (secn > 0 && secn <= nsec && sec_base[secn] >= 0) {
                S = sec_base[secn] + rd32(sy + 8);
            } else {
                lo_err(err, errlen, "%s: relocation against unsupported symbol '%s'", path, nm);
                ok = false;
                break;
            }
            if (type >= 4 && type <= 9) { /* IMAGE_REL_AMD64_REL32 .. REL32_5 */
                uint8_t *p = obj->code + P;
                int64_t A = (int32_t)rd32(p);
                int64_t v = S + A - (int64_t)(P + 4 + (uint64_t)(type - 4));
                if (!lo_fits_i32(v)) { lo_err(err, errlen, "%s: REL32 out of range", path); ok = false; break; }
                wr32(p, (uint32_t)(int32_t)v);
            } else {
                lo_err(err, errlen, "%s: unsupported COFF relocation type %u against '%s' (absolute address)",
                       path, type, nm);
                ok = false;
            }
        }
    }
    free(sec_base);
    return ok;
}

bool sc_link_foreign_object(ScCodeObj *obj, ScInterner *intern, const ScTargetInfo *target,
                            const char *path, char *err, size_t errlen) {
    if (target->obj_fmt == SC_OBJ_MACHO64) {
        lo_err(err, errlen, "--link-obj is not supported for Mach-O targets yet");
        return false;
    }
    FILE *f = fopen(path, "rb");
    if (f == nullptr) { lo_err(err, errlen, "cannot open '%s'", path); return false; }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0) { fclose(f); lo_err(err, errlen, "'%s' is empty", path); return false; }
    uint8_t *buf = malloc((size_t)sz);
    if (buf == nullptr) abort();
    size_t got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    bool ok = false;
    if (got != (size_t)sz) {
        lo_err(err, errlen, "short read on '%s'", path);
    } else if (sz >= 4 && memcmp(buf, "\x7f" "ELF", 4) == 0) {
        if (target->obj_fmt != SC_OBJ_ELF64) lo_err(err, errlen, "%s: ELF object for a non-ELF target", path);
        else ok = lo_link_elf(obj, intern, target, buf, (size_t)sz, path, err, errlen);
    } else if (sz >= 20 && rd16(buf) == 0x8664) {
        if (target->obj_fmt != SC_OBJ_PE32PLUS) lo_err(err, errlen, "%s: COFF object for a non-PE target", path);
        else ok = lo_link_coff(obj, intern, target, buf, (size_t)sz, path, err, errlen);
    } else {
        lo_err(err, errlen, "%s: unrecognized object format (expected ELF64 or COFF AMD64)", path);
    }
    free(buf);
    return ok;
}

/* Final pass after all code (native + foreign) is placed: patch every native
 * call / function-address relocation, rejecting unresolved symbols. */
bool sc_codeobj_resolve_calls(ScCodeObj *obj, const ScInterner *intern, char *err, size_t errlen) {
    /* Fail closed if duplicate symbol names ever reach final native linking. */
    for (size_t i = 0; i < obj->func_count; ++i) {
        ScSymId nm = obj->funcs[i].name;
        if (nm == SC_SYM_NONE) continue;
        for (size_t j = i + 1; j < obj->func_count; ++j) {
            if (obj->funcs[j].name == nm) {
                lo_err(err, errlen, "duplicate symbol '%s' in native link image", sc_intern_str(intern, nm));
                return false;
            }
        }
    }

    if (obj->entry_sym != SC_SYM_NONE) {
        const char *name = sc_intern_str(intern, obj->entry_sym);
        const ScFuncSpan *entry = lo_find_symbol(obj, obj->entry_sym);
        if (entry == nullptr) {
            lo_err(err, errlen, "missing executable entry function '%s' (define it in source or a supported linked object)", name);
            return false;
        }
        if (entry->is_foreign_data) {
            lo_err(err, errlen, "executable entry '%s' is defined in a non-executable section", name);
            return false;
        }
        if (obj->direct_entry) obj->entry_offset = entry->start_off;
    }

    for (size_t r = 0; r < obj->reloc_count; ++r) {
        ScRelocKind rk = obj->relocs[r].kind;
        if (rk != SC_RELOC_X64_CALL_REL32 && rk != SC_RELOC_ARM64_BL26 && rk != SC_RELOC_ARM64_FUNC_ADR) continue;
        ScSymId name = obj->relocs[r].target_sym;
        const ScFuncSpan *sym = lo_find_symbol(obj, name);
        if (sym == nullptr) {
            lo_err(err, errlen, "undefined function '%s' (declare it in a linked object with --link-obj)",
                   name != SC_SYM_NONE ? sc_intern_str(intern, name) : "?");
            return false;
        }
        if (sym->is_foreign_data) {
            lo_err(err, errlen, "function '%s' is defined in a non-executable section", sc_intern_str(intern, name));
            return false;
        }
        uint32_t target = sym->start_off;
        uint32_t off = obj->relocs[r].offset;
        uint8_t *p = obj->code + off;
        if (rk == SC_RELOC_X64_CALL_REL32) {
            wr32(p, (uint32_t)((int32_t)target - (int32_t)(off + 4)));
        } else if (rk == SC_RELOC_ARM64_BL26) {
            int32_t d = ((int32_t)target - (int32_t)off) / 4;
            wr32(p, 0x94000000U | ((uint32_t)d & 0x3FFFFFFU));
        } else {
            int32_t d = (int32_t)target - (int32_t)off;
            uint32_t insn = rd32(p);
            wr32(p, (insn & 0x9F00001FU) | (((uint32_t)d & 3U) << 29) | ((((uint32_t)d >> 2) & 0x7FFFFU) << 5));
        }
    }
    return true;
}
