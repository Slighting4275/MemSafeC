/*
 * The C API of target.h over the Safe C23 table in target.sc. This file only finds
 * the host, guards against null pointers and converts between the two structs.
 *
 * build/safec23 links this file. Stage 0 links target.c.
 */

#include "common/target.h"
#include "target_sc.h" /* Generated from target.sc by the bootstrap. */

#include <stddef.h>
#include <string.h>

static_assert((int)TG_ARCH_X86_64 == SC_ARCH_X86_64 && (int)TG_ARCH_AARCH64 == SC_ARCH_AARCH64);
static_assert((int)TG_OS_LINUX == SC_OS_LINUX && (int)TG_OS_WINDOWS == SC_OS_WINDOWS && (int)TG_OS_MACOS == SC_OS_MACOS);
static_assert((int)TG_OBJ_ELF64 == SC_OBJ_ELF64 && (int)TG_OBJ_PE32PLUS == SC_OBJ_PE32PLUS &&
              (int)TG_OBJ_MACHO64 == SC_OBJ_MACHO64);
static_assert((int)TG_CC_SYSV_AMD64 == SC_CC_SYSV_AMD64 && (int)TG_CC_AAPCS64 == SC_CC_AAPCS64 &&
              (int)TG_CC_WIN64 == SC_CC_WIN64 && (int)TG_CC_APPLE_AAPCS64 == SC_CC_APPLE_AAPCS64);

/* TgInfo is ScTargetInfo between `triple` and `x86_avx2`. A field added to one of them
 * alone, moved or resized fails here instead of being left out of describe(). */
#define SAME_FIELD(field)                                                                            \
    static_assert(offsetof(ScTargetInfo, field) - offsetof(ScTargetInfo, arch) ==                    \
                      offsetof(struct TgInfo, field) &&                                              \
                  sizeof(((ScTargetInfo){}).field) == sizeof(((struct TgInfo){}).field))
SAME_FIELD(arch);
SAME_FIELD(os);
SAME_FIELD(obj_fmt);
SAME_FIELD(call_conv);
SAME_FIELD(ptr_size);
SAME_FIELD(ptr_align);
SAME_FIELD(long_size);
SAME_FIELD(long_align);
SAME_FIELD(llong_size);
SAME_FIELD(llong_align);
SAME_FIELD(wchar_size);
SAME_FIELD(page_size);
SAME_FIELD(shadow_space);
SAME_FIELD(stack_probe_size);
SAME_FIELD(char_is_signed);
SAME_FIELD(pie_mandatory);
SAME_FIELD(slice_uses_hidden_ptr);
#undef SAME_FIELD
static_assert(offsetof(ScTargetInfo, x86_avx2) ==
              offsetof(ScTargetInfo, slice_uses_hidden_ptr) + sizeof(((ScTargetInfo){}).slice_uses_hidden_ptr));
static_assert(sizeof(ScTargetInfo) == offsetof(ScTargetInfo, arch) + sizeof(struct TgInfo));

static ScTargetInfo describe(enum TgTarget target) {
    const struct TgInfo t = sc_target_core_info(target);
    return (ScTargetInfo){
        .triple = (const char *)sc_target_core_triple(target).ptr, /* It ends in a NUL. */
        .arch = (ScArch)t.arch,
        .os = (ScOs)t.os,
        .obj_fmt = (ScObjFormat)t.obj_fmt,
        .call_conv = (ScCallConv)t.call_conv,
        .ptr_size = t.ptr_size,
        .ptr_align = t.ptr_align,
        .long_size = t.long_size,
        .long_align = t.long_align,
        .llong_size = t.llong_size,
        .llong_align = t.llong_align,
        .wchar_size = t.wchar_size,
        .page_size = t.page_size,
        .shadow_space = t.shadow_space,
        .stack_probe_size = t.stack_probe_size,
        .char_is_signed = t.char_is_signed,
        .pie_mandatory = t.pie_mandatory,
        .slice_uses_hidden_ptr = t.slice_uses_hidden_ptr,
        .x86_avx2 = false, /* Not a fact about the target. Only options.c sets it. */
    };
}

ScTargetInfo sc_target_default(void) {
#if defined(_WIN32)
    return describe(TG_X86_64_WINDOWS_MSVC);
#elif defined(__APPLE__) && defined(__aarch64__)
    return describe(TG_AARCH64_MACOS);
#elif defined(__APPLE__)
    return describe(TG_X86_64_MACOS);
#elif defined(__aarch64__)
    return describe(TG_AARCH64_LINUX_GNU);
#else
    return describe(TG_X86_64_LINUX_GNU);
#endif
}

bool sc_target_parse(const char *triple, ScTargetInfo *out) {
    if (triple == nullptr || out == nullptr) return false;
    enum TgTarget found;
    if (!sc_target_core_find((sc_slice_c_uint8_t){ .ptr = (const uint8_t *)triple, .len = strlen(triple) }, &found)) {
        return false;
    }
    *out = describe(found);
    return true;
}

const char *sc_target_list_help(void) {
    return (const char *)sc_target_core_help().ptr; /* It ends in a NUL. */
}
