#ifndef SC_BACKEND_CFI_H
#define SC_BACKEND_CFI_H

#include "backend/enc.h"

/* DWARF register numbers are supplied by the machine encoders. Offsets for
 * saved registers count bytes below the CFA. */
typedef enum ScCfiRule {
    SC_CFI_UNDEFINED = 0x07,
    SC_CFI_SAME_VALUE = 0x08,
    SC_CFI_REMEMBER = 0x0a,
    SC_CFI_RESTORE_STATE = 0x0b,
    SC_CFI_CFA = 0x0c,
    SC_CFI_SAVE = 0x80,
    SC_CFI_RESTORE = 0xc0,
} ScCfiRule;

void sc_cfi_begin(ScCodeObj *obj, ScArch arch);
void sc_cfi_rule(ScCodeObj *obj, ScCfiRule rule, uint8_t reg, uint32_t offset);
void sc_cfi_end(ScCodeObj *obj);

/* The image is zero-filled, including the four-byte terminator. Resolve FDE
 * text-relative addresses to their final ELF virtual addresses. */
void sc_cfi_write(const ScEhFrame *frame, uint64_t text_address, uint8_t *out);

void sc_cfi_write_debug_frame(const ScEhFrame *frame, uint64_t text_address, uint8_t *out);

#endif
