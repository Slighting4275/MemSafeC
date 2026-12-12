#include "backend/cfi.h"
#include "backend/dwarf.h"
#include "backend/sha256.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/*
 * Built-in Mach-O 64-Bit Cross-Linker (`aarch64-macos` & `x86_64-macos`)
 *
 * Emits a modern macOS 12+ PIE Mach-O 64-bit executable with:
 *   - __PAGEZERO (4 GB)
 *   - __TEXT (16 KB page-aligned on arm64, 4 KB on x86_64)
 *   - __LINKEDIT containing:
 *       - LC_DYLD_CHAINED_FIXUPS
 *       - LC_DYLD_EXPORTS_TRIE
 *       - LC_CODE_SIGNATURE (built-in SHA-256 ad-hoc CS_SuperBlob + CodeDirectory,
 *         CS_ADHOC | CS_LINKER_SIGNED so Apple Silicon executes without Xcode!)
 *   - LC_LOAD_DYLINKER (/usr/lib/dyld)
 *   - LC_LOAD_DYLIB (/usr/lib/libSystem.B.dylib)
 *   - LC_BUILD_VERSION (macOS 12.0)
 *   - LC_MAIN
 *   - LC_UUID and a separate MH_DSYM companion when debugging is enabled
 */

static void mo_u16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void mo_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF);
    p[3] = (uint8_t)((v >> 24) & 0xFF);
}

static void mo_u64(uint8_t *p, uint64_t v) {
    mo_u32(p, (uint32_t)(v & 0xFFFFFFFFULL));
    mo_u32(p + 4, (uint32_t)(v >> 32));
}

/* Big-endian writer for Mach-O CS_SuperBlob / CS_CodeDirectory */
static void mo_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)((v >> 16) & 0xFF);
    p[2] = (uint8_t)((v >> 8) & 0xFF);
    p[3] = (uint8_t)(v & 0xFF);
}

static void mo_be64(uint8_t *p, uint64_t v) {
    mo_be32(p, (uint32_t)(v >> 32));
    mo_be32(p + 4, (uint32_t)(v & 0xFFFFFFFFULL));
}

static bool mo_directory(const char *path) {
    if (mkdir(path, 0755) == 0) return true;
    struct stat st;
    return errno == EEXIST && stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static bool mo_write(const char *path, const uint8_t *image, size_t size) {
    FILE *fp = fopen(path, "wb");
    if (fp == nullptr) return false;
    bool ok = fwrite(image, 1, size, fp) == size;
    return fclose(fp) == 0 && ok;
}

static bool mo_write_dsym_file(const char *out_path, const uint8_t *image, size_t size) {
    const char *base = strrchr(out_path, '/');
    base = base != nullptr ? base + 1 : out_path;
    const char *const dirs[] = { ".dSYM", ".dSYM/Contents", ".dSYM/Contents/Resources",
                                 ".dSYM/Contents/Resources/DWARF" };
    size_t path_size = strlen(out_path) + strlen(dirs[3]) + 1 + strlen(base) + 1;
    char *path = malloc(path_size);
    if (path == nullptr) return false;
    bool ok = true;
    for (size_t i = 0; i < sizeof dirs / sizeof *dirs && ok; ++i) {
        snprintf(path, path_size, "%s%s", out_path, dirs[i]);
        ok = mo_directory(path);
    }
    if (ok) {
        snprintf(path, path_size, "%s%s/%s", out_path, dirs[3], base);
        ok = mo_write(path, image, size);
    }
    free(path);
    return ok;
}

/* Preserve section virtual addresses in the companion for the debugger's
 * address translation. The executable remains the source of their bytes. */
static void mo_dsym_mirror(uint8_t *out, const uint8_t *segment, uint32_t nsects) {
    memcpy(out, segment, 72 + 80 * nsects);
    mo_u64(out + 40, 0);
    mo_u64(out + 48, 0);
    for (uint32_t i = 0; i < nsects; ++i) mo_u32(out + 72 + 80 * i + 48, 0);
}

static bool mo_write_dsym(const char *path, const uint8_t *exe, const uint8_t *text,
                          const uint8_t *data, uint64_t dwarf_address, uint32_t page_size,
                          const uint8_t *uuid, const ScDwarfBuffer sections[SC_DEBUG_COUNT + 1]) {
    static const char names[][16] = {
        [SC_DEBUG_INFO] = "__debug_info", [SC_DEBUG_ABBREV] = "__debug_abbrev",
        [SC_DEBUG_LINE] = "__debug_line", [SC_DEBUG_STR] = "__debug_str",
        [SC_DEBUG_RNGLISTS] = "__debug_rnglists", [SC_DEBUG_LOCLISTS] = "__debug_loclists",
        [SC_DEBUG_COUNT] = "__debug_frame",
    };
    uint32_t nsects = 0;
    size_t file_size = 0;
    size_t offsets[SC_DEBUG_COUNT + 1];
    for (size_t i = 0; i <= SC_DEBUG_COUNT; ++i) {
        if (sections[i].size == 0) continue;
        if (i == SC_DEBUG_COUNT) file_size = (file_size + 7) & ~(size_t)7;
        offsets[i] = file_size;
        file_size += sections[i].size;
        ++nsects;
    }
    uint32_t commands = 24 + 232 + (data != nullptr ? 152 : 0) + 72 + 80 * nsects;
    size_t file_off = (32 + commands + 7) & ~(size_t)7;
    if (file_size > UINT32_MAX - file_off) return false;
    uint8_t *image = calloc(1, file_off + file_size);
    if (image == nullptr) return false;

    memcpy(image, exe, 12); /* Magic and CPU identity. */
    mo_u32(image + 12, 0xA); /* MH_DSYM */
    mo_u32(image + 16, data != nullptr ? 4 : 3);
    mo_u32(image + 20, commands);
    uint8_t *lc = image + 32;
    mo_u32(lc, 0x1B); /* LC_UUID */
    mo_u32(lc + 4, 24);
    memcpy(lc + 8, uuid, 16);
    lc += 24;
    mo_dsym_mirror(lc, text, 2);
    lc += 232;
    if (data != nullptr) {
        mo_dsym_mirror(lc, data, 1);
        lc += 152;
    }

    mo_u32(lc, 0x19); /* LC_SEGMENT_64 */
    mo_u32(lc + 4, 72 + 80 * nsects);
    strcpy((char *)(lc + 8), "__DWARF");
    mo_u64(lc + 24, dwarf_address);
    mo_u64(lc + 32, (file_size + page_size - 1) & ~(uint64_t)(page_size - 1));
    mo_u64(lc + 40, file_off);
    mo_u64(lc + 48, file_size);
    mo_u32(lc + 56, 1); /* Read-only companion data. */
    mo_u32(lc + 60, 1);
    mo_u32(lc + 64, nsects);
    uint8_t *sec = lc + 72;
    for (size_t i = 0; i <= SC_DEBUG_COUNT; ++i) {
        if (sections[i].size == 0) continue;
        memcpy(sec, names[i], sizeof names[i]); /* The DWARF 5 list names occupy all 16 bytes. */
        strcpy((char *)(sec + 16), "__DWARF");
        mo_u64(sec + 32, dwarf_address + offsets[i]);
        mo_u64(sec + 40, sections[i].size);
        mo_u32(sec + 48, (uint32_t)(file_off + offsets[i]));
        mo_u32(sec + 52, i == SC_DEBUG_COUNT ? 3 : 0);
        mo_u32(sec + 64, 0x02000000U); /* S_ATTR_DEBUG | S_REGULAR */
        memcpy(image + file_off + offsets[i], sections[i].data, sections[i].size);
        sec += 80;
    }
    bool ok = mo_write_dsym_file(path, image, file_off + file_size);
    free(image);
    return ok;
}

static const char *const MACHO_IMPORT_NAMES[] = {
    [SC_MACHO_OPEN] = "_open", [SC_MACHO_READ] = "_read", [SC_MACHO_WRITE] = "_write",
    [SC_MACHO_CLOSE] = "_close", [SC_MACHO_MMAP] = "_mmap", [SC_MACHO_MUNMAP] = "_munmap",
};

typedef struct ScMachoBinds {
    bool used[SC_MACHO_IMPORT_COUNT];
    uint32_t index[SC_MACHO_IMPORT_COUNT];
    uint32_t count;
    uint32_t slots, pages, segment_starts_size;
    uint32_t imports, symbols, size;
} ScMachoBinds;

static ScMachoBinds mo_bind_layout(const ScCodeObj *obj, uint32_t page_size) {
    ScMachoBinds binds = { .size = 32 };
    for (size_t i = 0; i < obj->reloc_count; ++i) {
        const ScReloc *rel = &obj->relocs[i];
        if (rel->kind == SC_RELOC_X64_MACHO_IMPORT_RIP32 || rel->kind == SC_RELOC_ARM64_MACHO_IMPORT_PAGE)
            binds.used[rel->addend] = true;
    }
    uint32_t symbols_size = 0;
    for (ScMachoImport import = 0; import < SC_MACHO_IMPORT_COUNT; ++import) {
        if (!binds.used[import]) continue;
        binds.index[import] = binds.count++;
        symbols_size += (uint32_t)strlen(MACHO_IMPORT_NAMES[import]) + 1;
    }
    if (binds.count == 0) return binds;

    /* Six consecutive pointers fit within a 64-byte boundary, so the chain
     * fits within one page even when the preceding globals cross pages. */
    binds.slots = ((uint32_t)obj->data_len + 63U) & ~63U;
    binds.pages = (binds.slots + binds.count * 8 + page_size - 1) / page_size;
    binds.segment_starts_size = 22 + 2 * binds.pages;
    uint32_t starts_end = 28 + 20 + binds.segment_starts_size;
    binds.imports = (starts_end + 3) & ~3U;
    binds.symbols = binds.imports + binds.count * 4;
    binds.size = binds.symbols + symbols_size;
    return binds;
}

static void mo_write_binds(uint8_t *fx, uint8_t *data, const ScMachoBinds *binds,
                           uint32_t data_offset, uint32_t page_size) {
    mo_u32(fx + 4, 28); /* starts_offset */
    mo_u32(fx + 8, binds->count ? binds->imports : 32);
    mo_u32(fx + 12, binds->count ? binds->symbols : 32);
    mo_u32(fx + 16, binds->count);
    mo_u32(fx + 20, 1); /* DYLD_CHAINED_IMPORT, uncompressed symbol strings */
    if (binds->count == 0) return;

    uint8_t *starts = fx + 28;
    mo_u32(starts, 4); /* __PAGEZERO, __TEXT, __DATA, __LINKEDIT */
    mo_u32(starts + 12, 20); /* Only __DATA has a chain. */
    uint8_t *segment = starts + 20;
    mo_u32(segment, binds->segment_starts_size);
    mo_u16(segment + 4, (uint16_t)page_size);
    mo_u16(segment + 6, 6); /* DYLD_CHAINED_PTR_64_OFFSET */
    mo_u64(segment + 8, data_offset); /* Image-relative VM offset. */
    mo_u16(segment + 20, (uint16_t)binds->pages);
    uint32_t chain_page = binds->slots / page_size;
    for (uint32_t p = 0; p < binds->pages; ++p)
        mo_u16(segment + 22 + p * 2, p == chain_page ? (uint16_t)(binds->slots % page_size) : 0xFFFF);

    uint32_t name_offset = 0;
    for (ScMachoImport import = 0; import < SC_MACHO_IMPORT_COUNT; ++import) {
        if (!binds->used[import]) continue;
        uint32_t index = binds->index[import];
        const char *name = MACHO_IMPORT_NAMES[import];
        uint32_t length = (uint32_t)strlen(name) + 1;
        mo_u32(fx + binds->imports + 4 * index, (name_offset << 9) | 1); /* Strong, libSystem ordinal 1. */
        memcpy(fx + binds->symbols + name_offset, name, length);
        name_offset += length;
        uint64_t next = index + 1 < binds->count ? 2 : 0; /* Eight bytes, in four-byte units. */
        mo_u64(data + binds->slots + 8 * index, (1ULL << 63) | (next << 51) | index);
    }
}

bool sc_link_macho64(const ScTargetInfo *target,
                     const ScCodeObj *obj,
                     const ScDwarfInput *debug,
                     const char *out_path) {
    uint32_t page_sz = target->page_size; /* 0x4000 on arm64, 0x1000 on x86_64 */
    uint8_t page_shift = (page_sz == 16384U) ? 14 : 12;

    static constexpr uint64_t PAGEZERO_SZ = 0x100000000ULL;
    static constexpr uint32_t TEXT_CODE_OFF = 0x400U; /* After mach_header_64 + load commands */
    uint32_t rodata_off = TEXT_CODE_OFF + (((uint32_t)obj->code_len + 15U) & ~15U);

    uint32_t text_seg_sz = page_sz;
    while (rodata_off + obj->rodata_len > text_seg_sz) {
        text_seg_sz += page_sz;
    }

    ScMachoBinds binds = mo_bind_layout(obj, page_sz);
    if (binds.pages > UINT16_MAX) return false;
    uint32_t data_size = binds.count ? binds.slots + 8 * binds.count : (uint32_t)obj->data_len;
    bool has_data = data_size > 0;
    uint32_t data_seg_off = text_seg_sz;
    uint32_t data_seg_sz = 0;
    if (has_data) {
        data_seg_sz = page_sz;
        while (data_size > data_seg_sz) {
            data_seg_sz += page_sz;
        }
    }

    uint32_t linkedit_off = text_seg_sz + data_seg_sz;

    uint32_t fixups_off = linkedit_off;
    uint32_t fixups_sz = binds.size;
    uint32_t exports_off = (fixups_off + fixups_sz + 7) & ~7U;
    uint32_t exports_sz = 8;
    uint32_t sig_off = (exports_off + exports_sz + 15) & ~15U;

    /* Calculate CodeDirectory size */
    static const char IDENT[] = "safec23.out";
    uint32_t ident_len = (uint32_t)sizeof(IDENT); /* includes NUL */
    uint32_t n_code_slots = (sig_off + page_sz - 1) / page_sz;
    uint32_t cd_hdr_sz = 88; /* CS_CodeDirectory up to execSegFlags (version 0x20400) */
    uint32_t hash_off_in_cd = cd_hdr_sz + ident_len;
    uint32_t cd_len = hash_off_in_cd + n_code_slots * 32;
    uint32_t superblob_hdr_sz = 12 + 8; /* magic(4)+len(4)+count(4) + 1 BlobIndex(8) */
    uint32_t sig_sz = superblob_hdr_sz + cd_len;

    uint32_t linkedit_file_sz = sig_off - linkedit_off + sig_sz;
    uint32_t linkedit_vm_sz = ((linkedit_file_sz + page_sz - 1) / page_sz) * page_sz;
    uint32_t total_file_sz = linkedit_off + linkedit_file_sz;

    uint8_t *img = calloc(1, total_file_sz);
    if (img == nullptr) return false;

    /* 1. mach_header_64 (32 bytes) */
    mo_u32(img + 0, 0xFEEDFACFU); /* MH_MAGIC_64 */
    mo_u32(img + 4, target->arch == SC_ARCH_AARCH64 ? 0x0100000CU : 0x01000007U); /* ARM64 / X86_64 */
    mo_u32(img + 8, target->arch == SC_ARCH_AARCH64 ? 0U : 3U); /* ALL / X86_64_ALL */
    mo_u32(img + 12, 2); /* MH_EXECUTE */
    mo_u32(img + 16, 10U + has_data + (debug != nullptr)); /* ncmds */
    mo_u32(img + 24, 0x00200085U); /* MH_NOUNDEFS | MH_DYLDLINK | MH_TWOLEVEL | MH_PIE */

    uint32_t lc_pos = 32;

    /* LC 1: LC_SEGMENT_64 __PAGEZERO (72 bytes) */
    {
        uint8_t *lc = img + lc_pos;
        mo_u32(lc + 0, 0x19); mo_u32(lc + 4, 72);
        strcpy((char *)(lc + 8), "__PAGEZERO");
        mo_u64(lc + 24, 0);
        mo_u64(lc + 32, PAGEZERO_SZ);
        lc_pos += 72;
    }

    const uint8_t *text_command = img + lc_pos;
    /* LC 2: LC_SEGMENT_64 __TEXT + 2 sections (__text, __cstring) (72 + 160 = 232 bytes) */
    {
        uint8_t *lc = img + lc_pos;
        mo_u32(lc + 0, 0x19); mo_u32(lc + 4, 232);
        strcpy((char *)(lc + 8), "__TEXT");
        mo_u64(lc + 24, PAGEZERO_SZ);
        mo_u64(lc + 32, text_seg_sz);
        mo_u64(lc + 40, 0);
        mo_u64(lc + 48, text_seg_sz);
        mo_u32(lc + 56, 5); /* maxprot = RX */
        mo_u32(lc + 60, 5); /* initprot = RX */
        mo_u32(lc + 64, 2); /* nsects */

        uint8_t *sec = lc + 72;
        strcpy((char *)(sec + 0), "__text");
        strcpy((char *)(sec + 16), "__TEXT");
        mo_u64(sec + 32, PAGEZERO_SZ + TEXT_CODE_OFF);
        mo_u64(sec + 40, obj->code_len);
        mo_u32(sec + 48, TEXT_CODE_OFF);
        mo_u32(sec + 52, 4); /* align = 2^4 = 16 */
        mo_u32(sec + 64, 0x80000400U); /* S_ATTR_PURE_INSTRUCTIONS | S_ATTR_SOME_INSTRUCTIONS */

        uint8_t *sec2 = lc + 152;
        strcpy((char *)(sec2 + 0), "__cstring");
        strcpy((char *)(sec2 + 16), "__TEXT");
        mo_u64(sec2 + 32, PAGEZERO_SZ + rodata_off);
        mo_u64(sec2 + 40, obj->rodata_len);
        mo_u32(sec2 + 48, rodata_off);
        mo_u32(sec2 + 52, 4); /* align = 2^4 = 16 */
        mo_u32(sec2 + 64, 0x2U); /* S_CSTRING_LITERALS */
        lc_pos += 232;
    }

    const uint8_t *data_command = has_data ? img + lc_pos : nullptr;
    /* Optional LC: LC_SEGMENT_64 __DATA + __data section (72 + 80 = 152 bytes) */
    if (has_data) {
        uint8_t *lc = img + lc_pos;
        mo_u32(lc + 0, 0x19); mo_u32(lc + 4, 152);
        strcpy((char *)(lc + 8), "__DATA");
        mo_u64(lc + 24, PAGEZERO_SZ + data_seg_off);
        mo_u64(lc + 32, data_seg_sz);
        mo_u64(lc + 40, data_seg_off);
        mo_u64(lc + 48, data_seg_sz);
        mo_u32(lc + 56, 3); /* maxprot = RW */
        mo_u32(lc + 60, 3); /* initprot = RW */
        mo_u32(lc + 64, 1); /* nsects */

        uint8_t *sec = lc + 72;
        strcpy((char *)(sec + 0), "__data");
        strcpy((char *)(sec + 16), "__DATA");
        mo_u64(sec + 32, PAGEZERO_SZ + data_seg_off);
        mo_u64(sec + 40, data_size);
        mo_u32(sec + 48, data_seg_off);
        mo_u32(sec + 52, 4); /* align = 2^4 = 16 */
        mo_u32(sec + 64, 0); /* S_REGULAR */
        lc_pos += 152;
    }

    /* LC 3: LC_SEGMENT_64 __LINKEDIT (72 bytes) */
    {
        uint8_t *lc = img + lc_pos;
        mo_u32(lc + 0, 0x19); mo_u32(lc + 4, 72);
        strcpy((char *)(lc + 8), "__LINKEDIT");
        mo_u64(lc + 24, PAGEZERO_SZ + linkedit_off);
        mo_u64(lc + 32, linkedit_vm_sz);
        mo_u64(lc + 40, linkedit_off);
        mo_u64(lc + 48, linkedit_file_sz);
        mo_u32(lc + 56, 1); /* maxprot = R */
        mo_u32(lc + 60, 1); /* initprot = R */
        lc_pos += 72;
    }

    /* LC 4: LC_DYLD_CHAINED_FIXUPS (0x80000034, 16 bytes) */
    {
        uint8_t *lc = img + lc_pos;
        mo_u32(lc + 0, 0x80000034U); mo_u32(lc + 4, 16);
        mo_u32(lc + 8, fixups_off); mo_u32(lc + 12, fixups_sz);
        lc_pos += 16;
    }

    /* LC 5: LC_DYLD_EXPORTS_TRIE (0x80000033, 16 bytes) */
    {
        uint8_t *lc = img + lc_pos;
        mo_u32(lc + 0, 0x80000033U); mo_u32(lc + 4, 16);
        mo_u32(lc + 8, exports_off); mo_u32(lc + 12, exports_sz);
        lc_pos += 16;
    }

    /* LC 6: LC_LOAD_DYLINKER (0x0E, "/usr/lib/dyld" -> 32 bytes) */
    {
        uint8_t *lc = img + lc_pos;
        mo_u32(lc + 0, 0x0E); mo_u32(lc + 4, 32);
        mo_u32(lc + 8, 12);
        strcpy((char *)(lc + 12), "/usr/lib/dyld");
        lc_pos += 32;
    }

    /* LC 7: LC_LOAD_DYLIB (0x0C, "/usr/lib/libSystem.B.dylib" -> 56 bytes) */
    {
        uint8_t *lc = img + lc_pos;
        mo_u32(lc + 0, 0x0C); mo_u32(lc + 4, 56);
        mo_u32(lc + 8, 24);
        mo_u32(lc + 12, 2);
        mo_u32(lc + 16, 0x05270000U); /* current_version */
        mo_u32(lc + 20, 0x00010000U); /* compat_version 1.0.0 */
        strcpy((char *)(lc + 24), "/usr/lib/libSystem.B.dylib");
        lc_pos += 56;
    }

    /* LC 8: LC_BUILD_VERSION (0x32, 24 bytes: macOS 12.0.0) */
    {
        uint8_t *lc = img + lc_pos;
        mo_u32(lc + 0, 0x32); mo_u32(lc + 4, 24);
        mo_u32(lc + 8, 1);           /* PLATFORM_MACOS */
        mo_u32(lc + 12, 0x000C0000U);/* minos 12.0.0 */
        mo_u32(lc + 16, 0x000C0000U);/* sdk 12.0.0 */
        mo_u32(lc + 20, 0);          /* ntools */
        lc_pos += 24;
    }

    /* LC 9: LC_MAIN (0x80000028, 24 bytes) */
    {
        uint8_t *lc = img + lc_pos;
        mo_u32(lc + 0, 0x80000028U); mo_u32(lc + 4, 24);
        mo_u64(lc + 8, TEXT_CODE_OFF + obj->entry_offset);
        mo_u64(lc + 16, 0);
        lc_pos += 24;
    }

    /* LC 10: LC_CODE_SIGNATURE (0x1D, 16 bytes) */
    {
        uint8_t *lc = img + lc_pos;
        mo_u32(lc + 0, 0x1D); mo_u32(lc + 4, 16);
        mo_u32(lc + 8, sig_off); mo_u32(lc + 12, sig_sz);
        lc_pos += 16;
    }

    uint8_t *uuid = nullptr;
    if (debug != nullptr) {
        mo_u32(img + lc_pos, 0x1B); /* LC_UUID */
        mo_u32(img + lc_pos + 4, 24);
        uuid = img + lc_pos + 8;
        lc_pos += 24;
    }
    mo_u32(img + 20, lc_pos - 32); /* sizeofcmds */

    /* 2. Copy machine code into __TEXT,__text and string literals into __TEXT,__cstring */
    if (obj->code_len > 0) {
        memcpy(img + TEXT_CODE_OFF, obj->code, obj->code_len);
    }
    if (obj->rodata_len > 0 && obj->rodata != nullptr) {
        memcpy(img + rodata_off, obj->rodata, obj->rodata_len);
    }
    if (obj->data_len != 0) {
        memcpy(img + data_seg_off, obj->data, obj->data_len);
    }
    mo_write_binds(img + fixups_off, img + data_seg_off, &binds, data_seg_off, page_sz);
    for (size_t r = 0; r < obj->reloc_count; ++r) {
        ScRelocKind rk = obj->relocs[r].kind;
        if (rk == SC_RELOC_X64_RODATA_RIP32 || (rk == SC_RELOC_X64_DATA_RIP32 && has_data)) {
            uint32_t base = (rk == SC_RELOC_X64_DATA_RIP32) ? data_seg_off : rodata_off;
            int64_t target_off = (int64_t)(base + obj->relocs[r].addend);
            int64_t rip_off = (int64_t)(TEXT_CODE_OFF + obj->relocs[r].offset + 4);
            mo_u32(img + TEXT_CODE_OFF + obj->relocs[r].offset, (uint32_t)(int32_t)(target_off - rip_off));
        } else if (rk == SC_RELOC_ARM64_RODATA_ADR || (rk == SC_RELOC_ARM64_DATA_ADR && has_data)) {
            uint32_t base = (rk == SC_RELOC_ARM64_DATA_ADR) ? data_seg_off : rodata_off;
            int64_t target_off = (int64_t)(base + obj->relocs[r].addend);
            int64_t pc_off = (int64_t)(TEXT_CODE_OFF + obj->relocs[r].offset);
            int32_t delta = (int32_t)(target_off - pc_off);
            uint32_t immlo = ((uint32_t)delta & 0x3U) << 29;
            uint32_t immhi = (((uint32_t)delta >> 2) & 0x7FFFFU) << 5;
            mo_u32(img + TEXT_CODE_OFF + obj->relocs[r].offset, 0x10000009U | immlo | immhi);
        } else if (rk == SC_RELOC_X64_MACHO_IMPORT_RIP32 || rk == SC_RELOC_ARM64_MACHO_IMPORT_PAGE) {
            const ScReloc *rel = &obj->relocs[r];
            uint32_t slot = data_seg_off + binds.slots + 8 * binds.index[rel->addend];
            uint32_t pc = TEXT_CODE_OFF + rel->offset;
            if (rk == SC_RELOC_X64_MACHO_IMPORT_RIP32) {
                int64_t delta = (int64_t)slot - (pc + 4);
                if (delta < INT32_MIN || delta > INT32_MAX) { free(img); return false; }
                mo_u32(img + pc, (uint32_t)delta);
            } else {
                /* ADRP always addresses 4 KiB pages, including on Apple Silicon. */
                int64_t pages = (int64_t)(slot >> 12) - (pc >> 12);
                if (pages < -(1 << 20) || pages >= (1 << 20)) { free(img); return false; }
                uint32_t imm = (uint32_t)pages & 0x1FFFFF;
                mo_u32(img + pc, 0x90000010U | ((imm & 3) << 29) | ((imm >> 2) << 5));
                mo_u32(img + pc + 4, 0xF9400210U | (((slot & 0xFFF) / 8) << 10));
            }
        }
    }

    if (debug != nullptr) {
        ScDwarfBuffer sections[SC_DEBUG_COUNT + 1] = {};
        uint64_t text_address = PAGEZERO_SZ + TEXT_CODE_OFF;
        sc_dwarf_build(debug, obj, target, text_address, PAGEZERO_SZ + data_seg_off, sections);
        if (obj->eh_frame.len != 0) {
            ScDwarfBuffer *frame = &sections[SC_DEBUG_COUNT];
            frame->size = obj->eh_frame.len;
            frame->data = malloc(frame->size);
            if (frame->data == nullptr) abort();
            sc_cfi_write_debug_frame(&obj->eh_frame, text_address, frame->data);
        }

        /* Derive a reproducible identity from the linked image and all its
         * debug data. The UUID is in place before computing code page hashes. */
        uint8_t hashes[SC_DEBUG_COUNT + 2][32] = {}, digest[32];
        sc_sha256(img, sig_off, hashes[0]);
        for (size_t i = 0; i <= SC_DEBUG_COUNT; ++i) {
            if (sections[i].size != 0) sc_sha256(sections[i].data, sections[i].size, hashes[i + 1]);
        }
        sc_sha256((const uint8_t *)hashes, sizeof hashes, digest);
        digest[6] = (digest[6] & 0x0F) | 0x80; /* Custom UUID, RFC variant. */
        digest[8] = (digest[8] & 0x3F) | 0x80;
        memcpy(uuid, digest, 16);
        bool ok = mo_write_dsym(out_path, img, text_command, data_command,
                                PAGEZERO_SZ + linkedit_off + linkedit_vm_sz, page_sz, uuid, sections);
        for (size_t i = 0; i <= SC_DEBUG_COUNT; ++i) free(sections[i].data);
        if (!ok) {
            free(img);
            return false;
        }
    }

    /* Compute & write ad-hoc SHA-256 LC_CODE_SIGNATURE (big-endian) */
    uint8_t *sb = img + sig_off;
    mo_be32(sb + 0, 0xFADE0CC0U); /* CSMAGIC_EMBEDDED_SIGNATURE */
    mo_be32(sb + 4, sig_sz);
    mo_be32(sb + 8, 1);           /* count = 1 (CodeDirectory) */
    mo_be32(sb + 12, 0);          /* CSSLOT_CODEDIRECTORY */
    mo_be32(sb + 16, superblob_hdr_sz);

    uint8_t *cd = sb + superblob_hdr_sz;
    mo_be32(cd + 0, 0xFADE0C02U); /* CSMAGIC_CODEDIRECTORY */
    mo_be32(cd + 4, cd_len);
    mo_be32(cd + 8, 0x00020400U); /* version 0x20400 (supports execSeg) */
    mo_be32(cd + 12, 0x00020002U);/* CS_ADHOC (0x2) | CS_LINKER_SIGNED (0x20000) */
    mo_be32(cd + 16, hash_off_in_cd);
    mo_be32(cd + 20, cd_hdr_sz);  /* identOffset */
    mo_be32(cd + 24, 0);          /* nSpecialSlots */
    mo_be32(cd + 28, n_code_slots);
    mo_be32(cd + 32, sig_off);    /* codeLimit */
    cd[36] = 32;                  /* hashSize = SHA-256 (32 bytes) */
    cd[37] = 2;                   /* hashType = CS_HASHTYPE_SHA256 */
    cd[38] = 0;                   /* platform */
    cd[39] = page_shift;          /* log2(page_size) */
    mo_be32(cd + 40, 0);          /* spare2 */
    mo_be32(cd + 44, 0);          /* scatterOffset */
    mo_be32(cd + 48, 0);          /* teamOffset */
    mo_be32(cd + 52, 0);          /* spare3 */
    mo_be64(cd + 56, 0);          /* codeLimit64 */
    mo_be64(cd + 64, 0);          /* execSegBase */
    mo_be64(cd + 72, text_seg_sz);/* execSegLimit */
    mo_be64(cd + 80, 1);          /* CS_EXECSEG_MAIN_BINARY */

    memcpy(cd + cd_hdr_sz, IDENT, ident_len);

    /* Hash every page of the binary in [0 .. sig_off) */
    for (uint32_t slot = 0; slot < n_code_slots; ++slot) {
        uint32_t off = slot * page_sz;
        uint32_t chunk = (off + page_sz <= sig_off) ? page_sz : (sig_off - off);
        sc_sha256(img + off, chunk, cd + hash_off_in_cd + slot * 32);
    }

    bool ok = mo_write(out_path, img, total_file_sz);
    free(img);

    if (ok) {
        (void)chmod(out_path, 0755);
    }
    return ok;
}
