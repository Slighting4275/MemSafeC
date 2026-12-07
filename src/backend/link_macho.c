#include "backend/enc.h"
#include "backend/sha256.h"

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
 */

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

bool sc_link_macho64(const ScTargetInfo *target,
                     const ScCodeObj *obj,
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

    bool has_data = (obj->data_len > 0 && obj->data != nullptr);
    uint32_t data_seg_off = text_seg_sz;
    uint32_t data_seg_sz = 0;
    if (has_data) {
        data_seg_sz = page_sz;
        while (obj->data_len > data_seg_sz) {
            data_seg_sz += page_sz;
        }
    }

    uint32_t linkedit_off = text_seg_sz + data_seg_sz;

    /* Layout inside __LINKEDIT:
     *   +0x00: dyld_chained_fixups_header (32 bytes)
     *   +0x20: dyld_exports_trie (8 bytes, empty root node)
     *   +0x30: LC_CODE_SIGNATURE (16-byte aligned!)
     */
    uint32_t fixups_off = linkedit_off + 0x00;
    uint32_t fixups_sz = 32;
    uint32_t exports_off = linkedit_off + 0x20;
    uint32_t exports_sz = 8;
    uint32_t sig_off = linkedit_off + 0x30;

    /* Calculate CodeDirectory size */
    static const char IDENT[] = "safec23.out";
    uint32_t ident_len = (uint32_t)sizeof(IDENT); /* includes NUL */
    uint32_t n_code_slots = (sig_off + page_sz - 1) / page_sz;
    uint32_t cd_hdr_sz = 88; /* CS_CodeDirectory up to execSegFlags (version 0x20400) */
    uint32_t hash_off_in_cd = cd_hdr_sz + ident_len;
    uint32_t cd_len = hash_off_in_cd + n_code_slots * 32;
    uint32_t superblob_hdr_sz = 12 + 8; /* magic(4)+len(4)+count(4) + 1 BlobIndex(8) */
    uint32_t sig_sz = superblob_hdr_sz + cd_len;

    uint32_t linkedit_file_sz = 0x30 + sig_sz;
    uint32_t linkedit_vm_sz = ((linkedit_file_sz + page_sz - 1) / page_sz) * page_sz;
    uint32_t total_file_sz = linkedit_off + linkedit_file_sz;

    uint8_t *img = calloc(1, total_file_sz);
    if (img == nullptr) return false;

    /* 1. mach_header_64 (32 bytes) */
    mo_u32(img + 0, 0xFEEDFACFU); /* MH_MAGIC_64 */
    mo_u32(img + 4, target->arch == SC_ARCH_AARCH64 ? 0x0100000CU : 0x01000007U); /* ARM64 / X86_64 */
    mo_u32(img + 8, target->arch == SC_ARCH_AARCH64 ? 0U : 3U); /* ALL / X86_64_ALL */
    mo_u32(img + 12, 2); /* MH_EXECUTE */
    mo_u32(img + 16, has_data ? 11 : 10); /* ncmds */
    /* sizeofcmds written after emitting all 10 load commands */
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
        mo_u64(sec + 40, obj->data_len);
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

    mo_u32(img + 20, lc_pos - 32); /* sizeofcmds */

    /* 2. Copy machine code into __TEXT,__text and string literals into __TEXT,__cstring */
    if (obj->code_len > 0) {
        memcpy(img + TEXT_CODE_OFF, obj->code, obj->code_len);
    }
    if (obj->rodata_len > 0 && obj->rodata != nullptr) {
        memcpy(img + rodata_off, obj->rodata, obj->rodata_len);
    }
    if (has_data) {
        memcpy(img + data_seg_off, obj->data, obj->data_len);
    }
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
        }
    }

    /* 3. Write minimal dyld_chained_fixups_header in __LINKEDIT */
    uint8_t *fx = img + fixups_off;
    mo_u32(fx + 0, 0);  /* fixups_version = 0 */
    mo_u32(fx + 4, 28); /* starts_offset */
    mo_u32(fx + 8, 32); /* imports_offset */
    mo_u32(fx + 12, 32);/* symbols_offset */
    mo_u32(fx + 16, 0); /* imports_count */
    mo_u32(fx + 20, 1); /* DYLD_CHAINED_IMPORT */
    mo_u32(fx + 24, 0); /* symbols_format */
    mo_u32(fx + 28, 0); /* seg_count = 0 */

    /* 4. Compute & write ad-hoc SHA-256 LC_CODE_SIGNATURE (big-endian) */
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

    FILE *fp = fopen(out_path, "wb");
    if (fp == nullptr) {
        free(img);
        return false;
    }
    bool ok = (fwrite(img, 1, total_file_sz, fp) == total_file_sz);
    fclose(fp);
    free(img);

    if (ok) {
        (void)chmod(out_path, 0755);
    }
    return ok;
}
