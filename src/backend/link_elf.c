#include "backend/cfi.h"
#include "backend/dwarf.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/*
 * Built-in ELF64 Cross-Linker (`x86_64-linux-gnu` & `aarch64-linux-gnu`)
 *
 * Emits a self-contained ELF64 executable with a read-only unwind segment.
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
                   const ScDwarfInput *debug,
                   const char *out_path) {
    static constexpr uint64_t BASE_VADDR = 0x400000ULL;
    static constexpr uint64_t TEXT_OFF = 0x1000ULL;
    static const char SHSTRTAB[] = "\0.text\0.rodata\0.data\0.shstrtab\0.eh_frame\0"
        ".debug_info\0.debug_abbrev\0.debug_line\0.debug_str\0.debug_rnglists\0.debug_loclists\0";
    static constexpr size_t debug_names = sizeof "\0.text\0.rodata\0.data\0.shstrtab\0.eh_frame";

    uint64_t text_size = obj->code_len;
    uint64_t rodata_off = TEXT_OFF + ((text_size + 15ULL) & ~15ULL);
    uint64_t rodata_size = obj->rodata_len;
    uint64_t seg_end = rodata_off + rodata_size;
    bool has_data = (obj->data_len > 0 && obj->data != nullptr);
    uint64_t page_sz = target->page_size > 0 ? target->page_size : 4096ULL;
    uint64_t data_off = has_data ? ((seg_end + page_sz - 1ULL) & ~(page_sz - 1ULL)) : seg_end;
    uint64_t data_size = has_data ? obj->data_len : 0ULL;
    uint64_t after_data = data_off + data_size;
    /* Keep existing section addresses so .text relocations are unchanged. */
    uint64_t eh_off = (after_data + page_sz - 1ULL) & ~(page_sz - 1ULL);
    uint64_t eh_addr = BASE_VADDR + eh_off;
    uint64_t eh_align = page_sz;
    if (target->arch == SC_ARCH_AARCH64) {
        /* AArch64 Linux can map 64 KiB pages. Give the R segment a separate
         * virtual page without padding the file to that page size. */
        eh_align = 0x10000ULL;
        if (eh_addr % eh_align != 0) eh_addr += eh_align;
    }
    uint64_t eh_size = obj->eh_frame.len + 4ULL;
    /* Debug sections follow the last mapped byte and never change load segments. */
    ScDwarfBuffer sections[SC_DEBUG_COUNT] = {};
    uint64_t debug_end = eh_off + eh_size;
    if (debug != nullptr) {
        sc_dwarf_build(debug, obj, target, BASE_VADDR + TEXT_OFF, BASE_VADDR + data_off, sections);
        for (size_t i = 0; i < SC_DEBUG_COUNT; ++i) debug_end += sections[i].size;
    }
    uint64_t shstr_len = debug != nullptr ? sizeof(SHSTRTAB) : debug_names + 1;
    uint64_t shstr_off = (debug_end + 15ULL) & ~15ULL;
    uint64_t shdr_off = (shstr_off + shstr_len + 7ULL) & ~7ULL;
    uint16_t shnum = debug != nullptr ? 6 + SC_DEBUG_COUNT : 6;
    uint64_t total_size = shdr_off + shnum * 64ULL;

    uint8_t *img = calloc(1, total_size);
    if (img == nullptr) {
        for (size_t i = 0; i < SC_DEBUG_COUNT; ++i) free(sections[i].data);
        return false;
    }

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
    wr_u16(img + 56, has_data ? 3 : 2); /* e_phnum */
    wr_u16(img + 58, 64);       /* e_shentsize */
    wr_u16(img + 60, shnum);    /* e_shnum */
    wr_u16(img + 62, 4);        /* e_shstrndx = .shstrtab */

    /* Program Header 0: PT_LOAD (RX, covers headers + .text + .rodata) */
    uint8_t *ph = img + 64;
    wr_u32(ph + 0, 1); /* PT_LOAD */
    wr_u32(ph + 4, 5); /* PF_R | PF_X */
    wr_u64(ph + 8, 0); /* p_offset */
    wr_u64(ph + 16, BASE_VADDR); /* p_vaddr */
    wr_u64(ph + 24, BASE_VADDR); /* p_paddr */
    wr_u64(ph + 32, seg_end);    /* p_filesz */
    wr_u64(ph + 40, seg_end);    /* p_memsz */
    wr_u64(ph + 48, page_sz);    /* p_align */

    if (has_data) {
        /* Program Header 1: PT_LOAD (RW W^X, covers .data) */
        uint8_t *ph1 = img + 64 + 56;
        wr_u32(ph1 + 0, 1);                  /* PT_LOAD */
        wr_u32(ph1 + 4, 6);                  /* PF_R | PF_W */
        wr_u64(ph1 + 8, data_off);           /* p_offset */
        wr_u64(ph1 + 16, BASE_VADDR + data_off);
        wr_u64(ph1 + 24, BASE_VADDR + data_off);
        wr_u64(ph1 + 32, data_size);         /* p_filesz */
        wr_u64(ph1 + 40, data_size);         /* p_memsz */
        wr_u64(ph1 + 48, page_sz);           /* p_align */
    }

    /* The unwind section follows the original load segments and has its own R mapping. */
    uint8_t *eh_ph = ph + (has_data ? 2 : 1) * 56;
    wr_u32(eh_ph + 0, 1); /* PT_LOAD */
    wr_u32(eh_ph + 4, 4); /* PF_R */
    wr_u64(eh_ph + 8, eh_off);
    wr_u64(eh_ph + 16, eh_addr);
    wr_u64(eh_ph + 24, eh_addr);
    wr_u64(eh_ph + 32, eh_size);
    wr_u64(eh_ph + 40, eh_size);
    wr_u64(eh_ph + 48, eh_align);
    sc_cfi_write(&obj->eh_frame, BASE_VADDR + TEXT_OFF, img + eh_off);

    /* Copy .text, .rodata, and .data */
    if (obj->code_len > 0) {
        memcpy(img + TEXT_OFF, obj->code, obj->code_len);
    }
    if (obj->rodata_len > 0 && obj->rodata != nullptr) {
        memcpy(img + rodata_off, obj->rodata, obj->rodata_len);
    }
    if (has_data) {
        memcpy(img + data_off, obj->data, data_size);
    }

    /* Patch PC-relative .rodata and .data relocations, and absolute pointers in .data */
    for (size_t r = 0; r < obj->reloc_count; ++r) {
        ScRelocKind rk = obj->relocs[r].kind;
        if (rk == SC_RELOC_X64_RODATA_RIP32 || rk == SC_RELOC_X64_DATA_RIP32) {
            uint64_t base = (rk == SC_RELOC_X64_DATA_RIP32) ? data_off : rodata_off;
            int64_t target_off = (int64_t)(base + obj->relocs[r].addend);
            int64_t rip_off = (int64_t)(TEXT_OFF + obj->relocs[r].offset + 4);
            wr_u32(img + TEXT_OFF + obj->relocs[r].offset, (uint32_t)(int32_t)(target_off - rip_off));
        } else if (rk == SC_RELOC_ARM64_RODATA_ADR || rk == SC_RELOC_ARM64_DATA_ADR) {
            uint64_t base = (rk == SC_RELOC_ARM64_DATA_ADR) ? data_off : rodata_off;
            int64_t target_off = (int64_t)(base + obj->relocs[r].addend);
            int64_t pc_off = (int64_t)(TEXT_OFF + obj->relocs[r].offset);
            int32_t delta = (int32_t)(target_off - pc_off);
            uint32_t immlo = ((uint32_t)delta & 0x3U) << 29;
            uint32_t immhi = (((uint32_t)delta >> 2) & 0x7FFFFU) << 5;
            wr_u32(img + TEXT_OFF + obj->relocs[r].offset, 0x10000009U | immlo | immhi);
        } else if (rk == SC_RELOC_DATA_ABS64_RODATA || rk == SC_RELOC_DATA_ABS64_DATA) {
            uint64_t base = (rk == SC_RELOC_DATA_ABS64_DATA) ? data_off : rodata_off;
            wr_u64(img + data_off + obj->relocs[r].offset, BASE_VADDR + base + obj->relocs[r].addend);
        }
    }

    /* Copy .shstrtab */
    memcpy(img + shstr_off, SHSTRTAB, shstr_len);
    if (debug == nullptr) img[shstr_off + debug_names] = 0;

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

    /* Section Header 3: .data */
    uint8_t *sh3 = img + shdr_off + 192;
    wr_u32(sh3 + 0, 15);                 /* sh_name = ".data" */
    wr_u32(sh3 + 4, 1);                  /* SHT_PROGBITS */
    wr_u64(sh3 + 8, 3);                  /* SHF_ALLOC | SHF_WRITE */
    wr_u64(sh3 + 16, BASE_VADDR + data_off);
    wr_u64(sh3 + 24, data_off);
    wr_u64(sh3 + 32, data_size);
    wr_u64(sh3 + 48, 16);

    /* Section Header 4: .shstrtab */
    uint8_t *sh4 = img + shdr_off + 256;
    wr_u32(sh4 + 0, 21);                 /* sh_name = ".shstrtab" */
    wr_u32(sh4 + 4, 3);                  /* SHT_STRTAB */
    wr_u64(sh4 + 24, shstr_off);
    wr_u64(sh4 + 32, shstr_len);
    wr_u64(sh4 + 48, 1);

    /* Section Header 5: .eh_frame */
    uint8_t *sh5 = img + shdr_off + 320;
    wr_u32(sh5 + 0, 31);                 /* sh_name = ".eh_frame" */
    wr_u32(sh5 + 4, 1);                  /* SHT_PROGBITS */
    wr_u64(sh5 + 8, 2);                  /* SHF_ALLOC */
    wr_u64(sh5 + 16, eh_addr);
    wr_u64(sh5 + 24, eh_off);
    wr_u64(sh5 + 32, eh_size);
    wr_u64(sh5 + 48, 8);

    if (debug != nullptr) {
        uint64_t off = eh_off + eh_size;
        uint32_t name = debug_names;
        for (size_t i = 0; i < SC_DEBUG_COUNT; ++i) {
            uint8_t *sh = img + shdr_off + (6 + i) * 64;
            wr_u32(sh + 0, name);
            wr_u32(sh + 4, 1); /* SHT_PROGBITS. Debug sections have no allocation flags. */
            wr_u64(sh + 24, off);
            wr_u64(sh + 32, sections[i].size);
            wr_u64(sh + 48, 1);
            if (sections[i].size != 0) memcpy(img + off, sections[i].data, sections[i].size);
            free(sections[i].data);
            off += sections[i].size;
            name += (uint32_t)strlen(SHSTRTAB + name) + 1;
        }
    }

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
