#include "common/target.h"

#include <string.h>

static const ScTargetInfo SC_TARGETS[] = {
    {
        .triple = "x86_64-linux-gnu",
        .arch = SC_ARCH_X86_64,
        .os = SC_OS_LINUX,
        .obj_fmt = SC_OBJ_ELF64,
        .call_conv = SC_CC_SYSV_AMD64,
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
        .triple = "aarch64-linux-gnu",
        .arch = SC_ARCH_AARCH64,
        .os = SC_OS_LINUX,
        .obj_fmt = SC_OBJ_ELF64,
        .call_conv = SC_CC_AAPCS64,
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
        .triple = "x86_64-windows-msvc",
        .arch = SC_ARCH_X86_64,
        .os = SC_OS_WINDOWS,
        .obj_fmt = SC_OBJ_PE32PLUS,
        .call_conv = SC_CC_WIN64,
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
        .triple = "aarch64-macos",
        .arch = SC_ARCH_AARCH64,
        .os = SC_OS_MACOS,
        .obj_fmt = SC_OBJ_MACHO64,
        .call_conv = SC_CC_APPLE_AAPCS64,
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
        .triple = "x86_64-macos",
        .arch = SC_ARCH_X86_64,
        .os = SC_OS_MACOS,
        .obj_fmt = SC_OBJ_MACHO64,
        .call_conv = SC_CC_SYSV_AMD64,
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

ScTargetInfo sc_target_default(void) {
#if defined(_WIN32)
    return SC_TARGETS[2];
#elif defined(__APPLE__) && defined(__aarch64__)
    return SC_TARGETS[3];
#elif defined(__APPLE__)
    return SC_TARGETS[4];
#elif defined(__aarch64__)
    return SC_TARGETS[1];
#else
    return SC_TARGETS[0];
#endif
}

bool sc_target_parse(const char *triple, ScTargetInfo *out) {
    if (triple == nullptr || out == nullptr) {
        return false;
    }
    size_t n = sizeof(SC_TARGETS) / sizeof(SC_TARGETS[0]);
    for (size_t i = 0; i < n; ++i) {
        if (strcmp(triple, SC_TARGETS[i].triple) == 0) {
            *out = SC_TARGETS[i];
            return true;
        }
    }
    return false;
}

const char *sc_target_list_help(void) {
    return "x86_64-linux-gnu, aarch64-linux-gnu, x86_64-windows-msvc, aarch64-macos, x86_64-macos";
}
