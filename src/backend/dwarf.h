#ifndef SC_BACKEND_DWARF_H
#define SC_BACKEND_DWARF_H

#include "backend/enc.h"

typedef struct ScDwarfInput {
    const ScLirProgram *program;
    const ScInterner *intern;
    const ScSourceManager *sources;
    const char *source_root; /* Build directory for reproducible Mach-O paths. */
} ScDwarfInput;

typedef struct ScDwarfBuffer {
    uint8_t *data;
    size_t size, cap;
} ScDwarfBuffer;

enum {
    SC_DEBUG_INFO, SC_DEBUG_ABBREV, SC_DEBUG_LINE, SC_DEBUG_STR,
    SC_DEBUG_RANGES, SC_DEBUG_LOC, SC_DEBUG_COUNT,
};

void sc_dwarf_build(const ScDwarfInput *input, const ScCodeObj *code, const ScTargetInfo *target,
                    uint64_t text, uint64_t data, ScDwarfBuffer sections[SC_DEBUG_COUNT]);

#endif
