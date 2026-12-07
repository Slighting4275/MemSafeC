#ifndef SAFEC23_H
#define SAFEC23_H

/*
 * Safe C23 User-Facing Compatibility & Runtime Support Header
 *
 * When compiled by `safec23`, the compiler recognizes Safe C23 keywords,
 * attributes, and dialect constructs natively.
 *
 * When emitted C23 output (or attribute-only Safe C23 headers) is compiled by
 * stock C23 compilers (filcc, clang -std=c23, gcc -std=c23), this header
 * degrades annotations cleanly and provides portability shims.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static inline int64_t sc_write_stdout(const char *buf, size_t len) {
    return (int64_t)fwrite(buf, 1, len, stdout);
}

static inline int64_t sc_write_stderr(const char *buf, size_t len) {
    return (int64_t)fwrite(buf, 1, len, stderr);
}

static inline int64_t sc_read_stdin(uint8_t *buf, size_t len) {
    return (int64_t)fread(buf, 1, len, stdin);
}

static inline uint8_t *sc_alloc_pages(size_t len) {
    return (uint8_t *)calloc(1, len > 0 ? len : 1);
}

static inline int64_t sc_free_pages(uint8_t *ptr, size_t len) {
    (void)len;
    free(ptr);
    return 0;
}

static inline void sc_exit(int32_t code) {
    exit(code);
}

static inline int64_t sc_clock_ns(void) {
    struct timespec ts = {};
    (void)timespec_get(&ts, TIME_UTC);
    return (int64_t)ts.tv_sec * 1000000000LL + (int64_t)ts.tv_nsec;
}

static inline size_t sc_strlen(const char *s) {
    return strlen(s);
}

static inline int64_t sc_print(const char *s) {
    return sc_write_stdout(s, strlen(s));
}

static inline int64_t sc_print_i64(int64_t v) {
    char buf[32];
    int n = snprintf(buf, sizeof(buf), "%lld", (long long)v);
    return n > 0 ? sc_write_stdout(buf, (size_t)n) : 0;
}

static inline int64_t sc_print_u64(uint64_t v) {
    char buf[32];
    int n = snprintf(buf, sizeof(buf), "%llu", (unsigned long long)v);
    return n > 0 ? sc_write_stdout(buf, (size_t)n) : 0;
}

static inline void sc_memcpy(uint8_t *dst, const uint8_t *src, size_t n) {
    if (n > 0) memcpy(dst, src, n);
}

static inline void sc_memset(uint8_t *dst, uint8_t val, size_t n) {
    if (n > 0) memset(dst, (int)val, n);
}

static inline int32_t sc_memcmp(const uint8_t *a, const uint8_t *b, size_t n) {
    return n > 0 ? (int32_t)memcmp(a, b, n) : 0;
}

/* --------------------------------------------------------------------------
 * Portability shims for C23 runtime helpers and optimization hints
 * -------------------------------------------------------------------------- */

/*
 * free_sized portability shim:
 * Fil-C (glibc 2.43+) and C23-compliant libcs export `free_sized(ptr, size)`.
 * Fall back to `free(ptr)` on older libcs where not declared.
 */
#if defined(__FILC__) || (defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 43)))
#define SC_FREE_SIZED(ptr, sz) free_sized((ptr), (sz))
#else
#define SC_FREE_SIZED(ptr, sz) ((void)(sz), free((ptr)))
#endif

/*
 * Proven side-effect-free assumption hint:
 * Clang 20 / Fil-C does not support C23 `[[assume(...)]]`, so prefer
 * `__builtin_assume` on Clang/Fil-C and `__attribute__((assume(...)))` on GCC.
 */
#if defined(__clang__)
#define SC_ASSUME(cond) __builtin_assume(cond)
#elif defined(__GNUC__) && (__GNUC__ >= 13)
#define SC_ASSUME(cond) __attribute__((assume(cond)))
#else
#define SC_ASSUME(cond) ((void)0)
#endif

/* Trap intrinsic for runtime bounds / arithmetic checks */
#if defined(__clang__) || defined(__GNUC__)
#define SC_TRAP() __builtin_trap()
#else
#define SC_TRAP() abort()
#endif

/* Non-null parameter attribute hint */
#if defined(__clang__) || defined(__GNUC__)
#define SC_NONNULL(...) __attribute__((nonnull(__VA_ARGS__)))
#else
#define SC_NONNULL(...)
#endif

/* --------------------------------------------------------------------------
 * Safe C23 qualifier & keyword degradation when parsed by stock C23 compilers
 * -------------------------------------------------------------------------- */
#ifndef __SAFEC23__

#define _Owned
#define _Nullable
#define _Noescape
#define _Static
#define __unsafe

/*
 * _Take(place): atomically moves an _Owned pointer out of a slot, replacing
 * the slot with nullptr. In lowered C23 this is emitted explicitly; this macro
 * provides a safe expression fallback for stock C23.
 */
#define _Take(place) ({ auto _sc_tmp = (place); (place) = nullptr; _sc_tmp; })

/*
 * sc_bit_cast(To, val): strict-aliasing-safe value reinterpretation.
 * Safe C23 statically enforces equal size, zero padding, and all-bit-patterns-valid
 * plain numeric/byte types before lowering to memcpy.
 */
#define sc_bit_cast(To, val)                                                   \
    ({                                                                         \
        static_assert(sizeof(To) == sizeof(val), "sc_bit_cast size mismatch"); \
        To _sc_dst;                                                            \
        auto _sc_src = (val);                                                  \
        memcpy(&_sc_dst, &_sc_src, sizeof(To));                                \
        _sc_dst;                                                               \
    })

#endif /* !__SAFEC23__ */

#endif /* SAFEC23_H */
