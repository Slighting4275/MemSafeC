#include "backend/cfi.h"

#include <stdlib.h>
#include <string.h>

static void cfi_byte(ScEhFrame *frame, uint8_t byte) {
    if (frame->len == frame->cap) {
        size_t cap = frame->cap == 0 ? 128 : frame->cap * 2;
        uint8_t *bytes = realloc(frame->bytes, cap);
        if (bytes == nullptr) abort();
        frame->bytes = bytes;
        frame->cap = cap;
    }
    frame->bytes[frame->len++] = byte;
}

static void cfi_uint(ScEhFrame *frame, uint64_t n, unsigned width) {
    for (unsigned i = 0; i < width; ++i) cfi_byte(frame, (uint8_t)(n >> (8 * i)));
}

static void cfi_patch(uint8_t *dst, uint64_t n, unsigned width) {
    for (unsigned i = 0; i < width; ++i) dst[i] = (uint8_t)(n >> (8 * i));
}

static uint32_t cfi_read_u32(const uint8_t *src) {
    return (uint32_t)src[0] | (uint32_t)src[1] << 8 | (uint32_t)src[2] << 16 | (uint32_t)src[3] << 24;
}

static void cfi_uleb(ScEhFrame *frame, uint32_t val) {
    while (val >= 128) {
        cfi_byte(frame, (uint8_t)(val | 128));
        val >>= 7;
    }
    cfi_byte(frame, (uint8_t)val);
}

static void cfi_encode_rule(ScEhFrame *frame, ScCfiRule rule, uint8_t reg, uint32_t offset) {
    if (rule == SC_CFI_SAVE || rule == SC_CFI_RESTORE) {
        cfi_byte(frame, (uint8_t)(rule | reg));
        if (rule == SC_CFI_SAVE) cfi_uleb(frame, offset / 8);
    } else {
        cfi_byte(frame, (uint8_t)rule);
        if (rule != SC_CFI_REMEMBER && rule != SC_CFI_RESTORE_STATE) cfi_uleb(frame, reg);
        if (rule == SC_CFI_CFA) cfi_uleb(frame, offset);
    }
}

static void cfi_finish_record(ScEhFrame *frame, size_t start) {
    while (frame->len % 8 != 0) cfi_byte(frame, 0); /* DW_CFA_nop */
    cfi_patch(frame->bytes + start, frame->len - start - 4, 4);
}

static void cfi_cie(ScEhFrame *frame, ScArch arch) {
    bool a64 = arch == SC_ARCH_AARCH64;
    cfi_uint(frame, 0, 4); /* Record length */
    cfi_uint(frame, 0, 4); /* .eh_frame CIE ID */
    cfi_byte(frame, 1);    /* CIE version */
    cfi_byte(frame, 'z');
    cfi_byte(frame, 'R');
    cfi_byte(frame, 0);
    cfi_byte(frame, 1);    /* Code alignment */
    cfi_byte(frame, 0x78); /* Data alignment: SLEB128(-8) */
    cfi_byte(frame, a64 ? 30 : 16); /* Return column: x30 or rip */
    cfi_byte(frame, 1);    /* Augmentation length */
    cfi_byte(frame, 0);    /* DW_EH_PE_absptr */
    cfi_encode_rule(frame, SC_CFI_CFA, a64 ? 31 : 7, a64 ? 0 : 8);
    if (a64) {
        for (uint8_t reg = 19; reg <= 30; ++reg) cfi_encode_rule(frame, SC_CFI_SAME_VALUE, reg, 0);
    } else {
        cfi_encode_rule(frame, SC_CFI_SAVE, 16, 8);
        cfi_encode_rule(frame, SC_CFI_SAME_VALUE, 3, 0);
        cfi_encode_rule(frame, SC_CFI_SAME_VALUE, 6, 0);
        for (uint8_t reg = 12; reg <= 15; ++reg) cfi_encode_rule(frame, SC_CFI_SAME_VALUE, reg, 0);
    }
    cfi_finish_record(frame, 0);
}

void sc_cfi_begin(ScCodeObj *obj, ScArch arch) {
    ScEhFrame *frame = &obj->eh_frame;
    if (frame->len == 0) cfi_cie(frame, arch);
    frame->fde = frame->len;
    frame->last_remember = 0;
    frame->final_restore = 0;
    frame->start = frame->pc = (uint32_t)obj->code_len;
    cfi_uint(frame, 0, 4);              /* Record length */
    cfi_uint(frame, frame->fde + 4, 4); /* Backwards distance to the CIE */
    cfi_uint(frame, frame->start, 8);   /* Initial location, fixed at ELF link time */
    cfi_uint(frame, 0, 8);              /* Address range */
    cfi_byte(frame, 0);                 /* FDE augmentation length */
}

void sc_cfi_rule(ScCodeObj *obj, ScCfiRule rule, uint8_t reg, uint32_t offset) {
    ScEhFrame *frame = &obj->eh_frame;
    if (frame->bytes == nullptr) return; /* No unwind recording on this target. */
    frame->final_restore = rule == SC_CFI_RESTORE_STATE ? frame->len : 0;
    uint32_t pc = (uint32_t)obj->code_len;
    uint32_t delta = pc - frame->pc;
    if (delta != 0) {
        if (delta < 64) {
            cfi_byte(frame, (uint8_t)(0x40 | delta)); /* DW_CFA_advance_loc */
        } else {
            cfi_byte(frame, 0x04); /* DW_CFA_advance_loc4 */
            cfi_uint(frame, delta, 4);
        }
        frame->pc = pc;
    }
    if (rule == SC_CFI_REMEMBER) frame->last_remember = frame->len;
    cfi_encode_rule(frame, rule, reg, offset);
}

void sc_cfi_end(ScCodeObj *obj) {
    ScEhFrame *frame = &obj->eh_frame;
    if (frame->bytes == nullptr) return;
    /* No instructions follow the final epilogue. Drop its state pair. */
    if (frame->pc == obj->code_len && frame->final_restore != 0) {
        frame->len = frame->final_restore;
        frame->bytes[frame->last_remember] = 0; /* DW_CFA_nop */
    }
    cfi_patch(frame->bytes + frame->fde + 16, obj->code_len - frame->start, 8);
    cfi_finish_record(frame, frame->fde);
}

void sc_cfi_write(const ScEhFrame *frame, uint64_t text_address, uint8_t *out) {
    if (frame->len == 0) return;
    memcpy(out, frame->bytes, frame->len);
    size_t fde = 4 + cfi_read_u32(out);
    while (fde < frame->len) {
        uint8_t *pc = out + fde + 8;
        cfi_patch(pc, text_address + cfi_read_u32(pc), 8);
        fde += 4 + cfi_read_u32(out + fde);
    }
}

/* Reuse the machine-PC CFI and translate only the record headers. The
 * emitted CIE uses zR/absptr and every FDE has an empty augmentation. */
void sc_cfi_write_debug_frame(const ScEhFrame *frame, uint64_t text_address, uint8_t *out) {
    if (frame->len == 0) return;
    sc_cfi_write(frame, text_address, out);
    size_t cie_size = 4 + cfi_read_u32(out);
    cfi_patch(out + 4, UINT32_MAX, 4); /* DWARF32 .debug_frame CIE ID */
    out[9] = 0;                       /* Empty augmentation string */
    memmove(out + 10, out + 12, 3);    /* Alignments and return column */
    memmove(out + 13, out + 17, cie_size - 17);
    memset(out + cie_size - 4, 0, 4); /* Preserve record alignment with DW_CFA_nop. */

    for (size_t offset = cie_size; offset < frame->len;) {
        uint8_t *fde = out + offset;
        size_t size = 4 + cfi_read_u32(fde);
        cfi_patch(fde + 4, 0, 4);     /* Section-relative CIE offset. */
        memmove(fde + 24, fde + 25, size - 25);
        fde[size - 1] = 0;
        offset += size;
    }
}
