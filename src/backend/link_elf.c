#include "backend/enc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/*
 * Built-in ELF64 Cross-Linker (`x86_64-linux-gnu` & `aarch64-linux-gnu`)
 *
 * Emits a self-contained, readelf-clean ELF64 executable with PT_LOAD RX
 * segment + section headers (.text, .shstrtab) and sets mode 0755.
 */

static void wr_u16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)(v >> 8);
}

static void wr_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF);
    p[3] = (uint8_t)((v >> 24) & 0xFF);
}

static void wr_u64(uint8_t *p, uint64_t v) {
    wr_u32(p, (uint32_t)(v & 0xFFFFFFFFULL));
    wr_u32(p + 4, (uint32_t)(v >> 32));
}

bool sc_link_elf64(const ScTargetInfo *target,
                   const ScCodeObj *obj,
                   const char *out_path) {
    static constexpr uint64_t BASE_VADDR = 0x400000ULL;
    static constexpr uint64_t TEXT_OFF = 0x1000ULL;
    static const char SHSTRTAB[] = "\0.text\0.rodata\0.shstrtab\0";
    static constexpr size_t SHSTRTAB_LEN = sizeof(SHSTRTAB);

    uint64_t text_size = obj->code_len;
    uint64_t rodata_off = TEXT_OFF + ((text_size + 15ULL) & ~15ULL);
    uint64_t rodata_size = obj->rodata_len;
    uint64_t seg_end = rodata_off + rodata_size;
    uint64_t shstr_off = (seg_end + 15ULL) & ~15ULL;
    uint64_t shdr_off = (shstr_off + SHSTRTAB_LEN + 7ULL) & ~7ULL;
    uint64_t total_size = shdr_off + 4ULL * 64ULL; /* 4 Elf64_Shdr entries */

    uint8_t *img = calloc(1, total_size);
    if (img == nullptr) return false;

    /* ELF64 Header (64 bytes) */
    img[0] = 0x7F; img[1] = 'E'; img[2] = 'L'; img[3] = 'F';
    img[4] = 2;    /* ELFCLASS64 */
    img[5] = 1;    /* ELFDATA2LSB */
    img[6] = 1;    /* EV_CURRENT */
    img[7] = 0;    /* ELFOSABI_NONE */
    wr_u16(img + 16, 2); /* e_type = ET_EXEC */
    wr_u16(img + 18, target->arch == SC_ARCH_AARCH64 ? 183 : 62); /* EM_AARCH64 / EM_X86_64 */
    wr_u32(img + 20, 1); /* e_version */
    wr_u64(img + 24, BASE_VADDR + TEXT_OFF + obj->entry_offset); /* e_entry */
    wr_u64(img + 32, 64);       /* e_phoff */
    wr_u64(img + 40, shdr_off); /* e_shoff */
    wr_u32(img + 48, 0);        /* e_flags */
    wr_u16(img + 52, 64);       /* e_ehsize */
    wr_u16(img + 54, 56);       /* e_phentsize */
    wr_u16(img + 56, 1);        /* e_phnum */
    wr_u16(img + 58, 64);       /* e_shentsize */
    wr_u16(img + 60, 4);        /* e_shnum */
    wr_u16(img + 62, 3);        /* e_shstrndx = .shstrtab */

    /* Program Header 0: PT_LOAD (RX, covers headers + .text + .rodata) */
    uint8_t *ph = img + 64;
    wr_u32(ph + 0, 1); /* PT_LOAD */
    wr_u32(ph + 4, 5); /* PF_R | PF_X */
    wr_u64(ph + 8, 0); /* p_offset */
    wr_u64(ph + 16, BASE_VADDR); /* p_vaddr */
    wr_u64(ph + 24, BASE_VADDR); /* p_paddr */
    wr_u64(ph + 32, seg_end);    /* p_filesz */
    wr_u64(ph + 40, seg_end);    /* p_memsz */
    wr_u64(ph + 48, target->page_size); /* p_align */

    /* Copy .text & .rodata */
    if (obj->code_len > 0) {
        memcpy(img + TEXT_OFF, obj->code, obj->code_len);
    }
    if (obj->rodata_len > 0 && obj->rodata != nullptr) {
        memcpy(img + rodata_off, obj->rodata, obj->rodata_len);
    }

    /* Patch PC-relative .rodata relocations */
    for (size_t r = 0; r < obj->reloc_count; ++r) {
        if (obj->relocs[r].kind == SC_RELOC_X64_RODATA_RIP32) {
            int64_t target_off = (int64_t)(rodata_off + obj->relocs[r].addend);
            int64_t rip_off = (int64_t)(TEXT_OFF + obj->relocs[r].offset + 4);
            wr_u32(img + TEXT_OFF + obj->relocs[r].offset, (uint32_t)(int32_t)(target_off - rip_off));
        } else if (obj->relocs[r].kind == SC_RELOC_ARM64_RODATA_ADR) {
            int64_t target_off = (int64_t)(rodata_off + obj->relocs[r].addend);
            int64_t pc_off = (int64_t)(TEXT_OFF + obj->relocs[r].offset);
            int32_t delta = (int32_t)(target_off - pc_off);
            uint32_t immlo = ((uint32_t)delta & 0x3U) << 29;
            uint32_t immhi = (((uint32_t)delta >> 2) & 0x7FFFFU) << 5;
            wr_u32(img + TEXT_OFF + obj->relocs[r].offset, 0x10000009U | immlo | immhi);
        }
    }

    /* Copy .shstrtab */
    memcpy(img + shstr_off, SHSTRTAB, SHSTRTAB_LEN);

    /* Section Header 1: .text */
    uint8_t *sh1 = img + shdr_off + 64;
    wr_u32(sh1 + 0, 1);                  /* sh_name = ".text" */
    wr_u32(sh1 + 4, 1);                  /* SHT_PROGBITS */
    wr_u64(sh1 + 8, 6);                  /* SHF_ALLOC | SHF_EXECINSTR */
    wr_u64(sh1 + 16, BASE_VADDR + TEXT_OFF);
    wr_u64(sh1 + 24, TEXT_OFF);
    wr_u64(sh1 + 32, text_size);
    wr_u64(sh1 + 48, 16);

    /* Section Header 2: .rodata */
    uint8_t *sh2 = img + shdr_off + 128;
    wr_u32(sh2 + 0, 7);                  /* sh_name = ".rodata" */
    wr_u32(sh2 + 4, 1);                  /* SHT_PROGBITS */
    wr_u64(sh2 + 8, 2);                  /* SHF_ALLOC */
    wr_u64(sh2 + 16, BASE_VADDR + rodata_off);
    wr_u64(sh2 + 24, rodata_off);
    wr_u64(sh2 + 32, rodata_size);
    wr_u64(sh2 + 48, 16);

    /* Section Header 3: .shstrtab */
    uint8_t *sh3 = img + shdr_off + 192;
    wr_u32(sh3 + 0, 15);                 /* sh_name = ".shstrtab" */
    wr_u32(sh3 + 4, 3);                  /* SHT_STRTAB */
    wr_u64(sh3 + 24, shstr_off);
    wr_u64(sh3 + 32, SHSTRTAB_LEN);
    wr_u64(sh3 + 48, 1);

    FILE *fp = fopen(out_path, "wb");
    if (fp == nullptr) {
        free(img);
        return false;
    }
    bool ok = (fwrite(img, 1, total_size, fp) == total_size);
    fclose(fp);
    free(img);

    if (ok) {
        (void)chmod(out_path, 0755);
    }
    return ok;
}
