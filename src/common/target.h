#ifndef SC_COMMON_TARGET_H
#define SC_COMMON_TARGET_H

#include <stdint.h>

typedef enum ScArch : uint8_t {
    SC_ARCH_X86_64 = 0,
    SC_ARCH_AARCH64,
} ScArch;

typedef enum ScOs : uint8_t {
    SC_OS_LINUX = 0,
    SC_OS_WINDOWS,
    SC_OS_MACOS,
} ScOs;

typedef enum ScObjFormat : uint8_t {
    SC_OBJ_ELF64 = 0,
    SC_OBJ_PE32PLUS,
    SC_OBJ_MACHO64,
} ScObjFormat;

typedef enum ScCallConv : uint8_t {
    SC_CC_SYSV_AMD64 = 0,
    SC_CC_AAPCS64,
    SC_CC_WIN64,
    SC_CC_APPLE_AAPCS64,
} ScCallConv;

typedef struct ScTargetInfo {
    const char *triple;
    ScArch arch;
    ScOs os;
    ScObjFormat obj_fmt;
    ScCallConv call_conv;

    uint32_t ptr_size;
    uint32_t ptr_align;
    uint32_t long_size;
    uint32_t long_align;
    uint32_t llong_size;
    uint32_t llong_align;
    uint32_t wchar_size;
    uint32_t page_size;

    uint32_t shadow_space;         /* 32 on Win64, 0 elsewhere */
    uint32_t stack_probe_size;     /* 4096 on Win64 (__chkstk), 0 elsewhere */
    bool char_is_signed;           /* false on aarch64-linux-gnu, true elsewhere */
    bool pie_mandatory;            /* true on macOS */
    bool slice_uses_hidden_ptr;    /* true on Win64 (structs > 8B use sret) */
    bool x86_avx2;                  /* Explicit opt-in to the x86-64 AVX2 ISA. */
} ScTargetInfo;

/* Whether int64_t and uint64_t, or size_t and ptrdiff_t, are long types on a
 * target. Otherwise they are long long, even where both have 64 bits. */
static inline bool sc_target_int64_is_long(const ScTargetInfo *target) {
    return target->os == SC_OS_LINUX;
}

static inline bool sc_target_size_is_long(const ScTargetInfo *target) {
    return target->long_size == target->ptr_size;
}

/* The value of a character literal that holds BYTE, extended from char on a target. */
static inline uint64_t sc_target_char_value(const ScTargetInfo *target, uint64_t byte) {
    return target->char_is_signed ? (uint64_t)(int64_t)(int8_t)byte : (uint8_t)byte;
}

[[nodiscard]] ScTargetInfo sc_target_default(void);
[[nodiscard]] bool sc_target_parse(const char *triple, ScTargetInfo *out);
[[nodiscard]] const char *sc_target_list_help(void);

#endif /* SC_COMMON_TARGET_H */
