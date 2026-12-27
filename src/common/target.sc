/*
 * The targets the compiler can build for: their triples, what the back ends need
 * to know about each, and the text of `--help`. The bootstrap emits this unit with
 * `emit-c --lib`; target_host.c adapts it to the C API in target.h.
 *
 * Stage 0 cannot link this module, because it needs a target table to emit it. It
 * has target.c instead, which nothing else links. selfhost_wf_test compares the two.
 *
 * Each string ends in a NUL, which its length counts, so that C can use its bytes
 * as a string.
 */

#include <stddef.h>
#include <stdint.h>

static constexpr size_t TG_COUNT = 5;

/* The rows of TARGETS. */
enum TgTarget : uint8_t {
    TG_X86_64_LINUX_GNU = 0,
    TG_AARCH64_LINUX_GNU,
    TG_X86_64_WINDOWS_MSVC,
    TG_AARCH64_MACOS,
    TG_X86_64_MACOS,
};

/* Same values as the enums in target.h; target_host.c checks that. */
enum TgArch : uint8_t {
    TG_ARCH_X86_64 = 0,
    TG_ARCH_AARCH64,
};

enum TgOs : uint8_t {
    TG_OS_LINUX = 0,
    TG_OS_WINDOWS,
    TG_OS_MACOS,
};

enum TgObjFormat : uint8_t {
    TG_OBJ_ELF64 = 0,
    TG_OBJ_PE32PLUS,
    TG_OBJ_MACHO64,
};

enum TgCallConv : uint8_t {
    TG_CC_SYSV_AMD64 = 0,
    TG_CC_AAPCS64,
    TG_CC_WIN64,
    TG_CC_APPLE_AAPCS64,
};

/* The fields of ScTargetInfo that are facts about the target, in the same order. The
 * triple is not among them: a slice with static storage cannot be initialized (SC0214). */
struct TgInfo {
    enum TgArch arch;
    enum TgOs os;
    enum TgObjFormat obj_fmt;
    enum TgCallConv call_conv;

    uint32_t ptr_size;
    uint32_t ptr_align;
    uint32_t long_size;
    uint32_t long_align;
    uint32_t llong_size;
    uint32_t llong_align;
    uint32_t wchar_size;
    uint32_t page_size;

    uint32_t shadow_space;
    uint32_t stack_probe_size;
    bool char_is_signed;
    bool pie_mandatory;
    bool slice_uses_hidden_ptr;
};

static const struct TgInfo TARGETS[TG_COUNT] = {
    {
        .arch = TG_ARCH_X86_64,
        .os = TG_OS_LINUX,
        .obj_fmt = TG_OBJ_ELF64,
        .call_conv = TG_CC_SYSV_AMD64,
        .ptr_size = 8,
        .ptr_align = 8,
        .long_size = 8,
        .long_align = 8,
        .llong_size = 8,
        .llong_align = 8,
        .wchar_size = 4,
        .page_size = 4096,
        .shadow_space = 0,
        .stack_probe_size = 0,
        .char_is_signed = true,
        .pie_mandatory = false,
        .slice_uses_hidden_ptr = false,
    },
    {
        .arch = TG_ARCH_AARCH64,
        .os = TG_OS_LINUX,
        .obj_fmt = TG_OBJ_ELF64,
        .call_conv = TG_CC_AAPCS64,
        .ptr_size = 8,
        .ptr_align = 8,
        .long_size = 8,
        .long_align = 8,
        .llong_size = 8,
        .llong_align = 8,
        .wchar_size = 4,
        .page_size = 4096,
        .shadow_space = 0,
        .stack_probe_size = 0,
        .char_is_signed = false,
        .pie_mandatory = false,
        .slice_uses_hidden_ptr = false,
    },
    {
        .arch = TG_ARCH_X86_64,
        .os = TG_OS_WINDOWS,
        .obj_fmt = TG_OBJ_PE32PLUS,
        .call_conv = TG_CC_WIN64,
        .ptr_size = 8,
        .ptr_align = 8,
        .long_size = 4,
        .long_align = 4,
        .llong_size = 8,
        .llong_align = 8,
        .wchar_size = 2,
        .page_size = 4096,
        .shadow_space = 32,
        .stack_probe_size = 4096,
        .char_is_signed = true,
        .pie_mandatory = false,
        .slice_uses_hidden_ptr = true,
    },
    {
        .arch = TG_ARCH_AARCH64,
        .os = TG_OS_MACOS,
        .obj_fmt = TG_OBJ_MACHO64,
        .call_conv = TG_CC_APPLE_AAPCS64,
        .ptr_size = 8,
        .ptr_align = 8,
        .long_size = 8,
        .long_align = 8,
        .llong_size = 8,
        .llong_align = 8,
        .wchar_size = 4,
        .page_size = 16384,
        .shadow_space = 0,
        .stack_probe_size = 0,
        .char_is_signed = true,
        .pie_mandatory = true,
        .slice_uses_hidden_ptr = false,
    },
    {
        .arch = TG_ARCH_X86_64,
        .os = TG_OS_MACOS,
        .obj_fmt = TG_OBJ_MACHO64,
        .call_conv = TG_CC_SYSV_AMD64,
        .ptr_size = 8,
        .ptr_align = 8,
        .long_size = 8,
        .long_align = 8,
        .llong_size = 8,
        .llong_align = 8,
        .wchar_size = 4,
        .page_size = 4096,
        .shadow_space = 0,
        .stack_probe_size = 0,
        .char_is_signed = true,
        .pie_mandatory = true,
        .slice_uses_hidden_ptr = false,
    },
};

static bool same(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {
    if (a.len != b.len) return false;
    for (size_t i = 0; i < a.len; ++i) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

struct TgInfo sc_target_core_info(enum TgTarget target) {
    return TARGETS[(size_t)target];
}

/* Its triple and a NUL. */
const uint8_t[_Slice] sc_target_core_triple(enum TgTarget target) {
    const uint8_t[_Slice] triples[TG_COUNT] = {
        "x86_64-linux-gnu\0",
        "aarch64-linux-gnu\0",
        "x86_64-windows-msvc\0",
        "aarch64-macos\0",
        "x86_64-macos\0",
    };
    return triples[(size_t)target];
}

/* Whether `triple`, which has no NUL, names a target exactly. Only then is *found set. */
bool sc_target_core_find(const uint8_t[_Slice] triple, enum TgTarget *found) {
    for (size_t i = 0; i < TG_COUNT; ++i) {
        const uint8_t[_Slice] name = sc_target_core_triple((enum TgTarget)i);
        if (same(name[..name.len - 1], triple)) {
            *found = (enum TgTarget)i;
            return true;
        }
    }
    return false;
}

/* Every triple, for messages, and a NUL. */
const uint8_t[_Slice] sc_target_core_help(void) {
    return "x86_64-linux-gnu, aarch64-linux-gnu, x86_64-windows-msvc, aarch64-macos, x86_64-macos\0";
}
