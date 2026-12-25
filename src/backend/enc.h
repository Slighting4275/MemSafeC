#ifndef SC_BACKEND_ENC_H
#define SC_BACKEND_ENC_H

#include "backend/lir.h"
#include "common/intern.h"
#include "common/target.h"

#include <stddef.h>
#include <stdint.h>

typedef enum ScRelocKind : uint8_t {
    SC_RELOC_X64_CALL_REL32 = 0,
    SC_RELOC_X64_RODATA_RIP32,
    SC_RELOC_X64_DATA_RIP32,
    SC_RELOC_ARM64_BL26,
    SC_RELOC_ARM64_FUNC_ADR,
    SC_RELOC_ARM64_RODATA_ADR,
    SC_RELOC_ARM64_DATA_ADR,
    SC_RELOC_X64_WIN64_IMPORT_RIP32, /* M5d: `call [rip+IAT slot]`, addend = ScWinImport */
    SC_RELOC_X64_MACHO_IMPORT_RIP32,
    SC_RELOC_ARM64_MACHO_IMPORT_PAGE,
    /* An 8-byte absolute address at `offset` in .data; ELF and PE only. */
    SC_RELOC_DATA_ABS64_RODATA,
    SC_RELOC_DATA_ABS64_DATA,
} ScRelocKind;

/* Stable libSystem import order in a native Mach-O image. */
typedef enum ScMachoImport : uint8_t {
    SC_MACHO_OPEN, SC_MACHO_READ, SC_MACHO_WRITE, SC_MACHO_CLOSE,
    SC_MACHO_MMAP, SC_MACHO_MUNMAP, SC_MACHO_IMPORT_COUNT,
} ScMachoImport;

ScMachoImport sc_macho_runtime_import(ScLirOp op);
bool sc_win_runtime_supported(ScLirOp op);

enum {
    SC_DARWIN_OPEN_WRITE = 0x0001 | 0x0200 | 0x0400, /* O_WRONLY | O_CREAT | O_TRUNC */
    SC_DARWIN_MAP_ANON = 0x0002 | 0x1000, /* MAP_PRIVATE | MAP_ANON */
};

/* M5d: kernel32 imports of a native PE32+ image, in IAT order. Built-ins that
 * are raw syscalls on Linux call these on Windows. */
typedef enum ScWinImport : uint8_t {
    SC_WIN_EXITPROCESS = 0,
    SC_WIN_GETSTDHANDLE,
    SC_WIN_WRITEFILE,
    SC_WIN_VIRTUALALLOC,
    SC_WIN_VIRTUALFREE,
    SC_WIN_CREATEFILE,
    SC_WIN_READFILE,
    SC_WIN_CLOSEHANDLE,
    SC_WIN_IMPORT_COUNT,
    /* ucrtbase imports: relocation addend SC_WIN_UCRT_BASE + index */
    SC_WIN_UCRT_BASE = 0x80,
    SC_WIN_UCRT_PUTS = SC_WIN_UCRT_BASE,
    SC_WIN_UCRT_MALLOC,
    SC_WIN_UCRT_FREE,
    SC_WIN_UCRT_CONFIGURE_NARROW_ARGV,
    SC_WIN_UCRT_P_ARGC,
    SC_WIN_UCRT_P_ARGV,
    SC_WIN_UCRT_END,
} ScWinImport;

typedef struct ScReloc {
    ScRelocKind kind;
    uint32_t offset;
    ScSymId target_sym;
    uint32_t addend;
} ScReloc;

typedef struct ScFuncSpan {
    ScSymId name;
    ScSpan source;
    uint32_t start_off;
    uint32_t end_off;
    uint32_t frame_size;
    const struct ScBitSet *debug_unmaterialized;
    bool is_foreign; /* M5a: merged from a --link-obj object (no native unwind info) */
    bool is_foreign_data; /* Exported symbol in a non-executable input section. */
} ScFuncSpan;

typedef struct ScCodeLocation {
    uint32_t start_off;
    uint32_t end_off;
    ScLirLocation source; /* Inlining provenance borrows the LIR arena. */
    ScLirDebugLive debug_live;
    size_t first_debug_move, debug_move_count;
} ScCodeLocation;

typedef struct ScDebugMove {
    uint32_t start, end, vreg;
    uint8_t reg; /* DWARF register number. */
    bool defines; /* The value enters its home at the end of this move. */
} ScDebugMove;

typedef struct ScEhFrame {
    uint8_t *bytes;
    size_t len, cap;
    size_t fde;
    size_t last_remember;
    size_t final_restore;
    uint32_t start, pc;
} ScEhFrame;

typedef struct ScCodeObj {
    uint8_t *code;
    size_t code_len;
    size_t code_cap;

    ScFuncSpan *funcs;
    size_t func_count;
    size_t func_cap;
    ScCodeLocation *locations;
    size_t location_count, location_cap;
    const struct ScBitSet *debug_pending;
    struct ScBitSet *debug_unmaterialized;
    ScDebugMove *debug_moves;
    size_t debug_move_count, debug_move_cap, next_debug_move;
    bool record_debug_moves;
    ScEhFrame eh_frame;

    ScReloc *relocs;
    size_t reloc_count;
    size_t reloc_cap;

    uint8_t *rodata;
    size_t rodata_len;

    uint8_t *data;
    size_t data_len;

    uint32_t entry_offset;
    ScSymId entry_sym;
    bool direct_entry; /* Mach-O enters main directly, without a CRT trampoline. */
    bool bad_vreg; /* M5d: an instruction named a vreg its function does not have */
} ScCodeObj;

void sc_codeobj_init(ScCodeObj *obj);
void sc_codeobj_destroy(ScCodeObj *obj);
void sc_codeobj_emit_u8(ScCodeObj *obj, uint8_t b);
void sc_codeobj_emit_u32(ScCodeObj *obj, uint32_t v);
void sc_codeobj_emit_u64(ScCodeObj *obj, uint64_t v);
void sc_codeobj_add_reloc(ScCodeObj *obj, ScRelocKind kind, uint32_t offset, ScSymId sym);
void sc_codeobj_add_reloc_addend(ScCodeObj *obj, ScRelocKind kind, uint32_t offset, ScSymId sym, uint32_t addend);
void sc_codeobj_set_rodata(ScCodeObj *obj, const uint8_t *data, size_t len);
void sc_codeobj_set_data(ScCodeObj *obj, const uint8_t *data, size_t len);
/* Relocations for the pointers that static initializers put in .data. */
void sc_codeobj_add_data_pointers(ScCodeObj *obj, const ScLirProgram *prog);
void sc_codeobj_add_func(ScCodeObj *obj, ScSymId name, uint32_t start, uint32_t end, uint32_t frame);
void sc_codeobj_add_location(ScCodeObj *obj, ScArena *arena, uint32_t start, ScLirLocation source,
                            ScLirDebugLive debug_live);
void sc_codeobj_debug_move(ScCodeObj *obj, uint32_t start, uint32_t end, uint32_t vreg, uint8_t reg, bool defines);

[[nodiscard]] bool sc_encode_x86_64(ScInterner *intern,
                                    const ScTargetInfo *target,
                                    const ScLirProgram *prog,
                                    ScCodeObj *out_obj);

[[nodiscard]] bool sc_encode_aarch64(ScInterner *intern,
                                     const ScTargetInfo *target,
                                     const ScLirProgram *prog,
                                     ScCodeObj *out_obj);

/* Three concrete cross-linkers (M4c) */
struct ScDwarfInput;
[[nodiscard]] bool sc_link_elf64(const ScTargetInfo *target,
                                 const ScCodeObj *obj,
                                 const struct ScDwarfInput *debug,
                                 const char *out_path);

[[nodiscard]] bool sc_link_pe32plus(const ScTargetInfo *target,
                                    const ScCodeObj *obj,
                                    const char *out_path);

[[nodiscard]] bool sc_link_macho64(const ScTargetInfo *target,
                                   const ScCodeObj *obj,
                                   const struct ScDwarfInput *debug,
                                   const char *out_path);

/* M5a: foreign object input (--link-obj) and final native call resolution */
[[nodiscard]] bool sc_link_foreign_object(ScCodeObj *obj, ScInterner *intern, const ScTargetInfo *target,
                                          const char *path, char *err, size_t errlen);
[[nodiscard]] bool sc_codeobj_resolve_calls(ScCodeObj *obj, const ScInterner *intern, char *err, size_t errlen);

#endif /* SC_BACKEND_ENC_H */
