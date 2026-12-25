#include "backend/enc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Built-in PE32+ Cross-Linker (`x86_64-windows-msvc`, Zero Windows SDK)
 *
 * Emits a runnable Windows x64 .exe with:
 *   - .text  (RVA 0x1000): mainCRTStartup + compiled functions (with __chkstk)
 *   - .rdata (RVA 0x2000): Import Directory (.idata) importing actual exports
 *                          from kernel32.dll (ExitProcess) and ucrtbase.dll
 *                          (puts, malloc, free) + .xdata UNWIND_INFO
 *   - .pdata (RVA 0x3000): RUNTIME_FUNCTION unwind entries for every function
 *   - .data and .reloc when static storage exists and holds pointers
 */

static void pe_u16(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)(v >> 8);
}

static void pe_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFF);
    p[1] = (uint8_t)((v >> 8) & 0xFF);
    p[2] = (uint8_t)((v >> 16) & 0xFF);
    p[3] = (uint8_t)((v >> 24) & 0xFF);
}

static void pe_u64(uint8_t *p, uint64_t v) {
    pe_u32(p, (uint32_t)(v & 0xFFFFFFFFULL));
    pe_u32(p + 4, (uint32_t)(v >> 32));
}

static uint32_t pe_align(uint32_t v, uint32_t a) {
    uint32_t r = v % a;
    return r == 0 ? v : v + (a - r);
}

static bool pe_is_data_pointer(const ScReloc *reloc) {
    return reloc->kind == SC_RELOC_DATA_ABS64_RODATA || reloc->kind == SC_RELOC_DATA_ABS64_DATA;
}

/* Base relocations: the loader adjusts each absolute pointer in .data when it
 * moves the image. One block per page that has any; returns their size and
 * writes them to `out` unless it is nullptr. */
static uint32_t pe_base_relocs(const ScCodeObj *obj, uint32_t data_rva, uint32_t page_size, uint8_t *out) {
    uint32_t size = 0;
    bool any = false;
    for (size_t r = 0; r < obj->reloc_count && !any; ++r) any = pe_is_data_pointer(&obj->relocs[r]);
    if (!any) return 0;
    for (uint32_t page = 0; page < obj->data_len; page += page_size) {
        uint32_t entries = 0;
        for (size_t r = 0; r < obj->reloc_count; ++r) {
            const ScReloc *reloc = &obj->relocs[r];
            if (!pe_is_data_pointer(reloc) || reloc->offset / page_size != page / page_size) continue;
            if (out != nullptr) {
                pe_u16(out + size + 8 + entries * 2, (uint16_t)(10U << 12 | reloc->offset % page_size)); /* DIR64 */
            }
            entries++;
        }
        if (entries == 0) continue;
        uint32_t block = pe_align(8 + entries * 2, 4); /* Padding is an ABSOLUTE entry, which is zero. */
        if (out != nullptr) {
            pe_u32(out + size, data_rva + page);
            pe_u32(out + size + 4, block);
        }
        size += block;
    }
    return size;
}

bool sc_link_pe32plus(const ScTargetInfo *target,
                      const ScCodeObj *obj,
                      const char *out_path) {
    (void)target;
    static constexpr uint64_t IMAGE_BASE = 0x140000000ULL;
    static constexpr uint32_t SECT_ALIGN = 0x1000U;
    static constexpr uint32_t FILE_ALIGN = 0x200U;

    bool has_data = (obj->data_len > 0 && obj->data != nullptr);
    uint32_t text_raw_sz = pe_align((uint32_t)(obj->code_len > 0 ? obj->code_len : 16), FILE_ALIGN);
    uint32_t text_vsz = (uint32_t)(obj->code_len > 0 ? obj->code_len : 16);
    uint32_t text_rva = 0x1000U;
    uint32_t text_file_off = has_data ? 0x400U : 0x200U;

    /* Import descriptors, lookup and address tables, names, then unwind info. */
    static constexpr uint32_t N_K32         = SC_WIN_IMPORT_COUNT;
    static constexpr uint32_t N_UCRT        = SC_WIN_UCRT_END - SC_WIN_UCRT_BASE;
    static constexpr uint32_t OFF_IDT       = 0;
    static constexpr uint32_t OFF_K32_ILT   = 0x40;
    static constexpr uint32_t OFF_UCRT_ILT  = OFF_K32_ILT + 8 * (N_K32 + 1);
    static constexpr uint32_t OFF_K32_IAT   = OFF_UCRT_ILT + 8 * (N_UCRT + 1);
    static constexpr uint32_t OFF_UCRT_IAT  = OFF_K32_IAT + 8 * (N_K32 + 1);
    static constexpr uint32_t OFF_K32_NAME  = OFF_UCRT_IAT + 8 * (N_UCRT + 1);
    static constexpr uint32_t OFF_UCRT_NAME = OFF_K32_NAME + 0x10;
    static constexpr uint32_t OFF_HN        = OFF_UCRT_NAME + 0x10;
    static constexpr uint32_t HN_SLOT       = 0x20;
    static constexpr uint32_t OFF_XDATA     = OFF_HN + HN_SLOT * (N_K32 + N_UCRT);
    static constexpr uint32_t OFF_RODATA    = (OFF_XDATA + 8 + 15) & ~15U;
    uint32_t rdata_rva = text_rva + pe_align(text_vsz, SECT_ALIGN);
    uint32_t rdata_file_off = text_file_off + text_raw_sz;
    uint32_t rdata_vsz = OFF_RODATA + (uint32_t)obj->rodata_len;
    uint32_t rdata_raw_sz = pe_align(rdata_vsz, FILE_ALIGN);

    uint32_t pdata_rva = rdata_rva + pe_align(rdata_vsz, SECT_ALIGN);
    uint32_t pdata_file_off = rdata_file_off + rdata_raw_sz;
    size_t native_funcs = 0;
    for (size_t i = 0; i < obj->func_count; ++i) {
        if (!obj->funcs[i].is_foreign) native_funcs++;
    }
    uint32_t pdata_vsz = (uint32_t)(native_funcs * 12U);
    if (pdata_vsz == 0) pdata_vsz = 12;
    uint32_t pdata_raw_sz = pe_align(pdata_vsz, FILE_ALIGN);

    uint32_t data_rva = pdata_rva + pe_align(pdata_vsz, SECT_ALIGN);
    uint32_t data_file_off = pdata_file_off + pdata_raw_sz;
    uint32_t data_vsz = has_data ? (uint32_t)obj->data_len : 0U;
    uint32_t data_raw_sz = has_data ? pe_align(data_vsz, FILE_ALIGN) : 0U;

    uint32_t size_of_image = has_data ? (data_rva + pe_align(data_vsz, SECT_ALIGN))
                                      : (pdata_rva + pe_align(pdata_vsz, SECT_ALIGN));
    uint32_t reloc_vsz = has_data ? pe_base_relocs(obj, data_rva, SECT_ALIGN, nullptr) : 0U;
    uint32_t reloc_raw_sz = pe_align(reloc_vsz, FILE_ALIGN);
    uint32_t reloc_rva = size_of_image;
    uint32_t reloc_file_off = data_file_off + data_raw_sz;
    size_of_image += pe_align(reloc_vsz, SECT_ALIGN);
    uint32_t total_file_sz = reloc_file_off + reloc_raw_sz;

    uint8_t *img = calloc(1, total_file_sz);
    if (img == nullptr) return false;

    /* 1. DOS Header */
    img[0] = 'M'; img[1] = 'Z';
    pe_u32(img + 0x3C, 0x80); /* e_lfanew */

    /* 2. PE Signature + COFF File Header (20 bytes at 0x84) */
    uint8_t *pe = img + 0x80;
    pe[0] = 'P'; pe[1] = 'E'; pe[2] = 0; pe[3] = 0;
    uint8_t *coff = pe + 4;
    pe_u16(coff + 0, 0x8664); /* IMAGE_FILE_MACHINE_AMD64 */
    /* NumberOfSections: .text, .rdata, .pdata [, .data [, .reloc]] */
    pe_u16(coff + 2, reloc_vsz > 0 ? 5 : has_data ? 4 : 3);
    pe_u16(coff + 16, 240);   /* SizeOfOptionalHeader */
    pe_u16(coff + 18, 0x0022);/* EXECUTABLE_IMAGE | LARGE_ADDRESS_AWARE */

    static const char *const K32_NAMES[N_K32] = {
        "ExitProcess", "GetStdHandle", "WriteFile", "VirtualAlloc", "VirtualFree",
        "CreateFileA", "ReadFile", "CloseHandle",
    };
    static const char *const UCRT_NAMES[N_UCRT] = {
        "puts", "malloc", "free", "_configure_narrow_argv", "__p___argc", "__p___argv",
    };

    /* 3. Optional Header PE32+ (240 bytes at coff + 20) */
    uint8_t *opt = coff + 20;
    pe_u16(opt + 0, 0x020B); /* PE32+ */
    opt[2] = 14; opt[3] = 0; /* Linker version */
    pe_u32(opt + 4, text_raw_sz);
    pe_u32(opt + 8, rdata_raw_sz + pdata_raw_sz + data_raw_sz + reloc_raw_sz);
    pe_u32(opt + 16, text_rva + obj->entry_offset); /* AddressOfEntryPoint */
    pe_u32(opt + 20, text_rva);                     /* BaseOfCode */
    pe_u64(opt + 24, IMAGE_BASE);
    pe_u32(opt + 32, SECT_ALIGN);
    pe_u32(opt + 36, FILE_ALIGN);
    pe_u16(opt + 40, 6); pe_u16(opt + 42, 0); /* OS version 6.0 */
    pe_u16(opt + 48, 6); pe_u16(opt + 50, 0); /* Subsystem version 6.0 */
    pe_u32(opt + 56, size_of_image);
    pe_u32(opt + 60, text_file_off);          /* SizeOfHeaders */
    pe_u16(opt + 68, 3);                      /* IMAGE_SUBSYSTEM_WINDOWS_CUI */
    pe_u16(opt + 70, 0x8160);                 /* HIGH_ENTROPY_VA | DYNAMIC_BASE | NX_COMPAT | TSA */
    pe_u64(opt + 72, 0x100000);               /* SizeOfStackReserve (1 MB) */
    pe_u64(opt + 80, 0x1000);                 /* SizeOfStackCommit */
    pe_u64(opt + 88, 0x100000);               /* SizeOfHeapReserve */
    pe_u64(opt + 96, 0x1000);                 /* SizeOfHeapCommit */
    pe_u32(opt + 108, 16);                    /* NumberOfRvaAndSizes */

    /* Data Directories (starting at opt + 112, 8 bytes each) */
    uint8_t *dd = opt + 112;
    /* [1] Import Table */
    pe_u32(dd + 1 * 8 + 0, rdata_rva + OFF_IDT);
    pe_u32(dd + 1 * 8 + 4, 60);
    /* [3] Exception Table (.pdata) */
    pe_u32(dd + 3 * 8 + 0, pdata_rva);
    pe_u32(dd + 3 * 8 + 4, pdata_vsz);
    /* [5] Base Relocation Table (.reloc) */
    if (reloc_vsz > 0) {
        pe_u32(dd + 5 * 8 + 0, reloc_rva);
        pe_u32(dd + 5 * 8 + 4, reloc_vsz);
    }
    /* [12] IAT */
    pe_u32(dd + 12 * 8 + 0, rdata_rva + OFF_K32_IAT);
    pe_u32(dd + 12 * 8 + 4, OFF_K32_NAME - OFF_K32_IAT); /* both IATs */

    /* 4. Section Headers (3 * 40 bytes at opt + 240) */
    uint8_t *sh = opt + 240;
    /* .text */
    memcpy(sh + 0, ".text", 5);
    pe_u32(sh + 8, text_vsz);
    pe_u32(sh + 12, text_rva);
    pe_u32(sh + 16, text_raw_sz);
    pe_u32(sh + 20, text_file_off);
    pe_u32(sh + 36, 0x60000020U); /* CODE | EXECUTE | READ */

    /* .rdata */
    sh += 40;
    memcpy(sh + 0, ".rdata", 6);
    pe_u32(sh + 8, rdata_vsz);
    pe_u32(sh + 12, rdata_rva);
    pe_u32(sh + 16, rdata_raw_sz);
    pe_u32(sh + 20, rdata_file_off);
    pe_u32(sh + 36, 0x40000040U); /* INITIALIZED_DATA | READ */

    /* .pdata */
    sh += 40;
    memcpy(sh + 0, ".pdata", 6);
    pe_u32(sh + 8, pdata_vsz);
    pe_u32(sh + 12, pdata_rva);
    pe_u32(sh + 16, pdata_raw_sz);
    pe_u32(sh + 20, pdata_file_off);
    pe_u32(sh + 36, 0x40000040U); /* INITIALIZED_DATA | READ */

    if (has_data) {
        sh += 40;
        memcpy(sh + 0, ".data", 5);
        pe_u32(sh + 8, data_vsz);
        pe_u32(sh + 12, data_rva);
        pe_u32(sh + 16, data_raw_sz);
        pe_u32(sh + 20, data_file_off);
        pe_u32(sh + 36, 0xC0000040U); /* INITIALIZED_DATA | READ | WRITE */
    }
    if (reloc_vsz > 0) {
        sh += 40;
        memcpy(sh + 0, ".reloc", 6);
        pe_u32(sh + 8, reloc_vsz);
        pe_u32(sh + 12, reloc_rva);
        pe_u32(sh + 16, reloc_raw_sz);
        pe_u32(sh + 20, reloc_file_off);
        pe_u32(sh + 36, 0x42000040U); /* INITIALIZED_DATA | DISCARDABLE | READ */
    }

    /* 5. Copy .text and patch RIP-relative relocations */
    if (obj->code_len > 0) {
        memcpy(img + text_file_off, obj->code, obj->code_len);
    }
    for (size_t r = 0; r < obj->reloc_count; ++r) {
        if (obj->relocs[r].kind == SC_RELOC_X64_WIN64_IMPORT_RIP32) {
            uint32_t a = obj->relocs[r].addend;
            if (a >= N_K32 && (a < SC_WIN_UCRT_BASE || a >= SC_WIN_UCRT_END)) {
                free(img);
                return false;
            }
            uint32_t slot_rva = a < N_K32 ? rdata_rva + OFF_K32_IAT + 8U * a
                                          : rdata_rva + OFF_UCRT_IAT + 8U * (a - SC_WIN_UCRT_BASE);
            uint32_t reloc_rva = text_rva + obj->relocs[r].offset;
            int32_t disp = (int32_t)slot_rva - (int32_t)(reloc_rva + 4);
            pe_u32(img + text_file_off + obj->relocs[r].offset, (uint32_t)disp);
        } else if (obj->relocs[r].kind == SC_RELOC_X64_RODATA_RIP32) {
            uint32_t target_rva = rdata_rva + OFF_RODATA + obj->relocs[r].addend;
            uint32_t reloc_rva = text_rva + obj->relocs[r].offset;
            int32_t disp = (int32_t)target_rva - (int32_t)(reloc_rva + 4);
            pe_u32(img + text_file_off + obj->relocs[r].offset, (uint32_t)disp);
        } else if (obj->relocs[r].kind == SC_RELOC_X64_DATA_RIP32 && has_data) {
            uint32_t target_rva = data_rva + obj->relocs[r].addend;
            uint32_t reloc_rva = text_rva + obj->relocs[r].offset;
            int32_t disp = (int32_t)target_rva - (int32_t)(reloc_rva + 4);
            pe_u32(img + text_file_off + obj->relocs[r].offset, (uint32_t)disp);
        }
    }

    /* 6. Populate .rdata (Import Directory, ILT, IAT, strings, .xdata) */
    uint8_t *rd = img + rdata_file_off;

    /* Descriptor 0: kernel32.dll */
    pe_u32(rd + OFF_IDT + 0,  rdata_rva + OFF_K32_ILT);
    pe_u32(rd + OFF_IDT + 12, rdata_rva + OFF_K32_NAME);
    pe_u32(rd + OFF_IDT + 16, rdata_rva + OFF_K32_IAT);

    /* Descriptor 1: ucrtbase.dll */
    pe_u32(rd + OFF_IDT + 20 + 0,  rdata_rva + OFF_UCRT_ILT);
    pe_u32(rd + OFF_IDT + 20 + 12, rdata_rva + OFF_UCRT_NAME);
    pe_u32(rd + OFF_IDT + 20 + 16, rdata_rva + OFF_UCRT_IAT);

    /* ILT & IAT entries */
    for (uint32_t k = 0; k < SC_WIN_IMPORT_COUNT; ++k) {
        uint32_t hn = OFF_HN + HN_SLOT * k;
        pe_u64(rd + OFF_K32_ILT + 8 * k, rdata_rva + hn);
        pe_u64(rd + OFF_K32_IAT + 8 * k, rdata_rva + hn);
        strcpy((char *)(rd + hn + 2), K32_NAMES[k]);
    }

    for (uint32_t k = 0; k < N_UCRT; ++k) {
        uint32_t hn = OFF_HN + HN_SLOT * (N_K32 + k);
        pe_u64(rd + OFF_UCRT_ILT + 8 * k, rdata_rva + hn);
        pe_u64(rd + OFF_UCRT_IAT + 8 * k, rdata_rva + hn);
        strcpy((char *)(rd + hn + 2), UCRT_NAMES[k]);
    }

    /* DLL names & Hint/Name entries */
    strcpy((char *)(rd + OFF_K32_NAME), "kernel32.dll");
    strcpy((char *)(rd + OFF_UCRT_NAME), "ucrtbase.dll");

    /* .xdata UNWIND_INFO: Version=1, Flags=0, PrologSize=4, CountOfCodes=1, UWOP_PUSH_NONVOL RBP(5) */
    rd[OFF_XDATA + 0] = 0x01; /* Version 1 | Flags 0 */
    rd[OFF_XDATA + 1] = 0x04; /* SizeOfProlog */
    rd[OFF_XDATA + 2] = 0x01; /* CountOfCodes */
    rd[OFF_XDATA + 3] = 0x00; /* FrameRegister = 0 */
    rd[OFF_XDATA + 4] = 0x01; /* CodeOffset = 1 */
    rd[OFF_XDATA + 5] = (5U << 4) | 0U; /* UWOP_PUSH_NONVOL (0), OpInfo = RBP (5) */

    /* Copy .rodata string literals at +0x200 inside .rdata */
    if (obj->rodata_len > 0 && obj->rodata != nullptr) {
        memcpy(rd + OFF_RODATA, obj->rodata, obj->rodata_len);
    }

    /* 7. Populate .pdata RUNTIME_FUNCTION entries for every function */
    uint8_t *pd = img + pdata_file_off;
    for (size_t i = 0, pi = 0; i < obj->func_count; ++i) {
        if (obj->funcs[i].is_foreign) continue; /* foreign code has no native unwind info */
        pe_u32(pd + pi * 12 + 0, text_rva + obj->funcs[i].start_off);
        pe_u32(pd + pi * 12 + 4, text_rva + obj->funcs[i].end_off);
        pe_u32(pd + pi * 12 + 8, rdata_rva + OFF_XDATA);
        pi++;
    }

    if (has_data) {
        memcpy(img + data_file_off, obj->data, obj->data_len);
        for (size_t r = 0; r < obj->reloc_count; ++r) {
            const ScReloc *reloc = &obj->relocs[r];
            if (!pe_is_data_pointer(reloc)) continue;
            uint32_t base = reloc->kind == SC_RELOC_DATA_ABS64_DATA ? data_rva : rdata_rva + OFF_RODATA;
            pe_u64(img + data_file_off + reloc->offset, IMAGE_BASE + base + reloc->addend);
        }
        (void)pe_base_relocs(obj, data_rva, SECT_ALIGN, img + reloc_file_off);
    }

    FILE *fp = fopen(out_path, "wb");
    if (fp == nullptr) {
        free(img);
        return false;
    }
    bool ok = (fwrite(img, 1, total_file_sz, fp) == total_file_sz);
    fclose(fp);
    free(img);
    return ok;
}
