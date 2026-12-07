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

static inline FILE **sc_fd_table_slot(int32_t fd) {
    static FILE *tbl[32] = {};
    if (fd < 3 || fd >= 35) return nullptr;
    return &tbl[fd - 3];
}

static inline int32_t sc_open_mode(const char *path, const char *mode) {
    FILE *f = fopen(path, mode);
    if (f == nullptr) return -1;
    for (int32_t fd = 3; fd < 35; ++fd) {
        FILE **slot = sc_fd_table_slot(fd);
        if (slot != nullptr && *slot == nullptr) {
            *slot = f;
            return fd;
        }
    }
    fclose(f);
    return -1;
}

static inline int32_t sc_open_read(const char *path) { return sc_open_mode(path, "rb"); }
static inline int32_t sc_open_write(const char *path) { return sc_open_mode(path, "wb"); }

static inline int64_t sc_read_fd(int32_t fd, uint8_t *buf, size_t len) {
    FILE **slot = sc_fd_table_slot(fd);
    if (slot == nullptr || *slot == nullptr) return -1;
    return (int64_t)fread(buf, 1, len, *slot);
}

static inline int64_t sc_write_fd(int32_t fd, const uint8_t *buf, size_t len) {
    FILE **slot = sc_fd_table_slot(fd);
    if (slot == nullptr || *slot == nullptr) return -1;
    size_t n = fwrite(buf, 1, len, *slot);
    fflush(*slot);
    return (int64_t)n;
}

static inline int32_t sc_close_fd(int32_t fd) {
    FILE **slot = sc_fd_table_slot(fd);
    if (slot == nullptr || *slot == nullptr) return -1;
    int rc = fclose(*slot);
    *slot = nullptr;
    return rc == 0 ? 0 : -1;
}

static inline uint64_t sc_clz64(uint64_t x) {
    if (x == 0) return 64;
    return (uint64_t)__builtin_clzll(x);
}

static inline uint64_t sc_ctz64(uint64_t x) {
    if (x == 0) return 64;
    return (uint64_t)__builtin_ctzll(x);
}

static inline uint64_t sc_popcount64(uint64_t x) {
    return (uint64_t)__builtin_popcountll(x);
}

static inline uint64_t sc_bswap64(uint64_t x) {
    return __builtin_bswap64(x);
}

static inline double sc_fabs(double x) {
    return __builtin_fabs(x);
}

static inline double sc_sqrt(double x) {
    if (x <= 0.0) return 0.0;
    double g = x > 1.0 ? x * 0.5 : 1.0;
    for (int i = 0; i < 64; ++i) {
        double next = 0.5 * (g + x / g);
        if (next == g) break;
        g = next;
    }
    return g;
}

static inline bool sc_str_eq(const char *a, const char *b) {
    return strcmp(a, b) == 0;
}

static inline int64_t sc_parse_i64(const char *s) {
    bool neg = false;
    size_t i = 0;
    if (s[i] == '-') { neg = true; i++; }
    else if (s[i] == '+') { i++; }
    uint64_t acc = 0;
    while (s[i] >= '0' && s[i] <= '9') {
        acc = acc * 10ULL + (uint64_t)(s[i] - '0');
        i++;
    }
    return neg ? (int64_t)(0ULL - acc) : (int64_t)acc;
}

static inline int32_t sc_getpid(void) {
    FILE *f = fopen("/proc/self/stat", "rb");
    if (f == nullptr) return 1;
    long long pid = 1;
    if (fscanf(f, "%lld", &pid) != 1) pid = 1;
    fclose(f);
    return (int32_t)pid;
}

static inline int64_t sc_getrandom(uint8_t *buf, size_t len) {
    FILE *f = fopen("/dev/urandom", "rb");
    if (f == nullptr) return -1;
    size_t n = fread(buf, 1, len, f);
    fclose(f);
    return (int64_t)n;
}

static inline int32_t sc_sleep_ms(uint64_t ms) {
    int64_t end = sc_clock_ns() + (int64_t)ms * 1000000LL;
    while (sc_clock_ns() < end) {}
    return 0;
}

static inline int64_t sc_print_hex64(uint64_t v) {
    char buf[20];
    int n = snprintf(buf, sizeof(buf), "0x%016llx", (unsigned long long)v);
    return n > 0 ? sc_write_stdout(buf, (size_t)n) : 0;
}

static inline int64_t sc_print_f64(double v) {
    char buf[64];
    int n = snprintf(buf, sizeof(buf), "%.6f", v);
    return n > 0 ? sc_write_stdout(buf, (size_t)n) : 0;
}

static inline uint64_t sc_rotl64(uint64_t x, uint64_t n) {
    uint64_t s = n & 63ULL;
    return s == 0 ? x : (x << s) | (x >> (64ULL - s));
}

static inline uint64_t sc_rotr64(uint64_t x, uint64_t n) {
    uint64_t s = n & 63ULL;
    return s == 0 ? x : (x >> s) | (x << (64ULL - s));
}

static inline uint64_t sc_fnv1a64(const uint8_t *data, size_t len) {
    uint64_t h = 0xcbf29ce484222325ULL;
    for (size_t i = 0; i < len; ++i) {
        h ^= (uint64_t)data[i];
        h *= 0x00000100000001b3ULL;
    }
    return h;
}

static inline int32_t sc_unlink(const char *path) {
    return remove(path) == 0 ? 0 : -1;
}

static inline int32_t sc_rename(const char *old_path, const char *new_path) {
    return rename(old_path, new_path) == 0 ? 0 : -1;
}

static inline int64_t sc_min_i64(int64_t a, int64_t b) { return a < b ? a : b; }
static inline int64_t sc_max_i64(int64_t a, int64_t b) { return a > b ? a : b; }
static inline int64_t sc_clamp_i64(int64_t x, int64_t lo, int64_t hi) {
    return sc_min_i64(sc_max_i64(x, lo), hi);
}
static inline int64_t sc_abs_i64(int64_t x) {
    return x < 0 ? (int64_t)(0ULL - (uint64_t)x) : x;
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
