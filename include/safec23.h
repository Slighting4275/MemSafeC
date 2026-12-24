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

#include <stdatomic.h>
#include <stdckdint.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !defined(__STDC_NO_THREADS__)
#include <threads.h>
#endif
#include <time.h>
#if defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#endif

/* M5c / Cluster 2 Wave B: on POSIX, write directly to fd 1 (matching Native
 * Backend B's single write(2) syscall) so redirected stdout preserves exact
 * partial-write byte counts under RLIMIT_FSIZE / pipes without stdio buffer
 * inflation or loss before a trap. On non-POSIX targets, flush per call while
 * preserving genuine short writes and reporting flush/zero-byte errors. */
static inline int64_t sc_write_stdout(const char *buf, size_t len) {
#if defined(__unix__) || defined(__APPLE__)
    if (len > (size_t)INT64_MAX) return -1;
    ssize_t n = write(1, buf, len);
    if (n < 0 || (uint64_t)n > (uint64_t)INT64_MAX) return -1;
    return (int64_t)n;
#else
    clearerr(stdout);
    size_t n = fwrite(buf, 1, len, stdout);
    if (n > (size_t)INT64_MAX) return -1;
    bool short_write = n > 0 && n < len;
    if (fflush(stdout) == EOF && !short_write) return -1;
    if (n == 0 && len > 0 && ferror(stdout)) return -1;
    return (int64_t)n;
#endif
}

static inline int64_t sc_write_stderr(const char *buf, size_t len) {
    clearerr(stderr);
    size_t n = fwrite(buf, 1, len, stderr);
    if (n > (size_t)INT64_MAX) return -1;
    bool short_write = n > 0 && n < len;
    if (fflush(stderr) == EOF && !short_write) return -1;
    if (n == 0 && len > 0 && ferror(stderr)) return -1;
    return (int64_t)n;
}

static inline int64_t sc_read_stdin(uint8_t *buf, size_t len) {
    clearerr(stdin);
    size_t n = fread(buf, 1, len, stdin);
    if (n > (size_t)INT64_MAX) return -1;
    return n == 0 && ferror(stdin) ? -1 : (int64_t)n;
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
#ifdef TIME_MONOTONIC
    if (timespec_get(&ts, TIME_MONOTONIC) != TIME_MONOTONIC) return -1;
#else
    if (timespec_get(&ts, TIME_UTC) != TIME_UTC) return -1;
#endif
    if (ts.tv_sec < 0 || ts.tv_nsec < 0 || ts.tv_nsec >= 1000000000L) return -1;
    int64_t sec_ns = 0, total = 0;
    if (ckd_mul(&sec_ns, (int64_t)ts.tv_sec, 1000000000LL) ||
        ckd_add(&total, sec_ns, (int64_t)ts.tv_nsec)) {
        return -1;
    }
    return total;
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
    if (n < 0 || (size_t)n >= sizeof(buf)) return -1;
    return sc_write_stdout(buf, (size_t)n);
}

static inline int64_t sc_print_u64(uint64_t v) {
    char buf[32];
    int n = snprintf(buf, sizeof(buf), "%llu", (unsigned long long)v);
    if (n < 0 || (size_t)n >= sizeof(buf)) return -1;
    return sc_write_stdout(buf, (size_t)n);
}

static inline void sc_memcpy(uint8_t *dst, const uint8_t *src, size_t n) {
    if (n > 0) memmove(dst, src, n);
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

/* Slot state word bits:
 *   0: FREE
 *   bit 0 (1U): INIT
 *   bit 1 (2U): OPEN
 *   bit 2 (4U): CLOSING
 *   bits 3..31 (+8U per active I/O): in-flight active_refcount */
static inline _Atomic(uint32_t) *sc_fd_state_slot(int32_t fd) {
    static _Atomic(uint32_t) state[32] = {};
    if (fd < 3 || fd >= 35) return nullptr;
    return &state[fd - 3];
}

static inline int32_t sc_open_mode(const char *path, const char *mode) {
    for (int32_t fd = 3; fd < 35; ++fd) {
        FILE **slot = sc_fd_table_slot(fd);
        _Atomic(uint32_t) *state = sc_fd_state_slot(fd);
        uint32_t free_state = 0U;
        if (slot == nullptr || state == nullptr ||
            !atomic_compare_exchange_strong_explicit(state, &free_state, 1U,
                                                     memory_order_acq_rel, memory_order_relaxed)) {
            continue;
        }
        FILE *f = fopen(path, mode);
        if (f == nullptr) {
            atomic_store_explicit(state, 0U, memory_order_release);
            return -1;
        }
        /* Report short writes at fwrite, before a buffered flush can
         * conceal a successfully written prefix. Never publish a slot
         * if configuring the newly acquired stream fails. */
        if (mode[0] == 'w' && setvbuf(f, nullptr, _IONBF, 0) != 0) {
            (void)fclose(f);
            atomic_store_explicit(state, 0U, memory_order_release);
            return -1;
        }
        *slot = f;
        atomic_store_explicit(state, 2U, memory_order_release);
        return fd;
    }
    return -1;
}

static inline int32_t sc_open_read(const char *path) { return sc_open_mode(path, "rb"); }
static inline int32_t sc_open_write(const char *path) { return sc_open_mode(path, "wb"); }

static inline int64_t sc_read_fd(int32_t fd, uint8_t *buf, size_t len) {
    FILE **slot = sc_fd_table_slot(fd);
    _Atomic(uint32_t) *state = sc_fd_state_slot(fd);
    if (slot == nullptr || state == nullptr) return -1;
    uint32_t cur = atomic_load_explicit(state, memory_order_relaxed);
    for (;;) {
        if ((cur & 7U) != 2U || cur >= 0xFFFFFFF0U) return -1;
        if (atomic_compare_exchange_weak_explicit(state, &cur, cur + 8U,
                                                  memory_order_acquire, memory_order_relaxed)) {
            break;
        }
    }
    FILE *f = *slot;
    int64_t res = -1;
    if (f != nullptr) {
        clearerr(f);
        size_t n = fread(buf, 1, len, f);
        if (n <= (size_t)INT64_MAX) {
            res = n == 0 && ferror(f) ? -1 : (int64_t)n;
        }
    }
    if (atomic_fetch_sub_explicit(state, 8U, memory_order_acq_rel) == (4U | 8U)) {
        if (f != nullptr) (void)fclose(f);
        *slot = nullptr;
        atomic_store_explicit(state, 0U, memory_order_release);
    }
    return res;
}

static inline int64_t sc_write_fd(int32_t fd, const uint8_t *buf, size_t len) {
    FILE **slot = sc_fd_table_slot(fd);
    _Atomic(uint32_t) *state = sc_fd_state_slot(fd);
    if (slot == nullptr || state == nullptr) return -1;
    uint32_t cur = atomic_load_explicit(state, memory_order_relaxed);
    for (;;) {
        if ((cur & 7U) != 2U || cur >= 0xFFFFFFF0U) return -1;
        if (atomic_compare_exchange_weak_explicit(state, &cur, cur + 8U,
                                                  memory_order_acquire, memory_order_relaxed)) {
            break;
        }
    }
    FILE *f = *slot;
    int64_t res = -1;
    if (f != nullptr) {
        clearerr(f);
        size_t n = fwrite(buf, 1, len, f);
        if (n <= (size_t)INT64_MAX) {
            bool short_write = n > 0 && n < len;
            if (!((fflush(f) != 0 && !short_write) || (n == 0 && ferror(f)))) {
                res = (int64_t)n;
            }
        }
    }
    if (atomic_fetch_sub_explicit(state, 8U, memory_order_acq_rel) == (4U | 8U)) {
        if (f != nullptr) (void)fclose(f);
        *slot = nullptr;
        atomic_store_explicit(state, 0U, memory_order_release);
    }
    return res;
}

static inline int32_t sc_close_fd(int32_t fd) {
    FILE **slot = sc_fd_table_slot(fd);
    _Atomic(uint32_t) *state = sc_fd_state_slot(fd);
    if (slot == nullptr || state == nullptr) return -1;
    uint32_t cur = atomic_load_explicit(state, memory_order_relaxed);
    for (;;) {
        if ((cur & 7U) != 2U) return -1;
        uint32_t next = (cur & ~7U) | 4U;
        if (atomic_compare_exchange_weak_explicit(state, &cur, next,
                                                  memory_order_acq_rel, memory_order_relaxed)) {
            break;
        }
    }
    if ((cur & ~7U) != 0U) {
        return 0;
    }
    FILE *f = *slot;
    *slot = nullptr;
    int rc = f != nullptr ? fclose(f) : EOF;
    atomic_store_explicit(state, 0U, memory_order_release);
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

/*
 * M5c: IEEE-754 correctly rounded square root without libm, bit-identical to
 * Native Backend B's hardware FSQRT (sqrtsd / fsqrt): sqrt(-0) = -0,
 * sqrt(+inf) = +inf, sqrt(NaN or x < 0) = NaN. Exact 128-bit integer root of
 * the scaled significand plus a sticky bit, rounded once by the int->double
 * conversion (round-to-nearest-even). The earlier Newton loop returned 0 for
 * x < 0, NaN for +inf, and could be 1 ulp off.
 */
static inline double sc_pow2_f64(int e) {
    uint64_t b = (uint64_t)(e + 1023) << 52;
    double d;
    memcpy(&d, &b, sizeof d);
    return d;
}

static inline double sc_sqrt(double x) {
    if (x != x || x == 0.0) return x;
    if (x < 0.0) return __builtin_nan("");
    if (x == __builtin_inf()) return x;
    uint64_t bits;
    memcpy(&bits, &x, sizeof bits);
    int ef = (int)((bits >> 52) & 0x7ffu);
    uint64_t m = bits & 0xfffffffffffffULL;
    int e;
    if (ef == 0) {
        e = -1074;
        while (m < (1ULL << 52)) { m <<= 1; --e; }
    } else {
        m |= 1ULL << 52;
        e = ef - 1075;
    }
    if (e & 1) { m <<= 1; --e; }
    unsigned __int128 n = (unsigned __int128)m << 56;
    unsigned __int128 r = 0, bit = (unsigned __int128)1 << 108;
    while (bit > n) bit >>= 2;
    while (bit != 0) {
        if (n >= r + bit) { n -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    uint64_t r2 = ((uint64_t)r << 1) | (n != 0 ? 1u : 0u);
    int p = e / 2 - 29;
    int pa = p / 2;
    return (double)r2 * sc_pow2_f64(pa) * sc_pow2_f64(p - pa);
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
    if (f == nullptr) return -1;
    long long pid = -1;
    int matched = fscanf(f, "%lld", &pid);
    fclose(f);
    if (matched != 1 || pid <= 0 || pid > INT32_MAX) return -1;
    return (int32_t)pid;
}

static inline int64_t sc_getrandom(uint8_t *buf, size_t len) {
    if (len > (size_t)INT64_MAX) return -1;
    FILE *f = fopen("/dev/urandom", "rb");
    if (f == nullptr) return -1;
    size_t n = fread(buf, 1, len, f);
    bool failed = (n == 0 && len > 0) || ferror(f) != 0;
    fclose(f);
    if (n > (size_t)INT64_MAX || (n == 0 && failed)) return -1;
    return (int64_t)n;
}

static inline int32_t sc_sleep_ms(uint64_t ms) {
    /* Reject durations whose nanosecond count overflows int64_t (> ~292 years),
     * matching Native Backend B's sc_sleep_ms bound. */
    if (ms > (uint64_t)(INT64_MAX / 1000000LL)) return -1;
    uint64_t sec = ms / 1000ULL;
    uint64_t rem = ms % 1000ULL;
#if !defined(__STDC_NO_THREADS__)
    time_t tsec = (time_t)sec;
    if (tsec < 0 || (uint64_t)tsec != sec) return -1;
    struct timespec ts = { .tv_sec = tsec, .tv_nsec = (long)(rem * 1000000ULL) };
    return thrd_sleep(&ts, nullptr) == 0 ? 0 : -1;
#else
    int64_t start = sc_clock_ns();
    if (start < 0) return -1;
    int64_t delta = 0, end = 0;
    if (ckd_mul(&delta, ms, 1000000LL) || ckd_add(&end, start, delta)) return -1;
    for (;;) {
        int64_t now = sc_clock_ns();
        if (now < 0) return -1;
        if (now >= end) return 0;
    }
#endif
}

static inline int64_t sc_print_hex64(uint64_t v) {
    char buf[20];
    int n = snprintf(buf, sizeof(buf), "0x%016llx", (unsigned long long)v);
    if (n < 0 || (size_t)n >= sizeof(buf)) return -1;
    return sc_write_stdout(buf, (size_t)n);
}

/*
 * M5c: mirrors Native Backend B's algorithm exactly so both backends print the
 * same bytes: scale |v| by 1e6, add 0.5, truncate, print [-]int.ffffff.
 * NaN prints "nan"; when |v| * 1e6 + 0.5 >= 2^63, infinities print "[-]inf" and
 * finite values outside the fixed-point range print "[-]ovf". (The previous
 * snprintf version wrote snprintf's untruncated length from a 64-byte buffer.)
 */
static inline int64_t sc_print_f64(double v) {
    char buf[40];
    size_t n = 0;
    if (v != v) return sc_write_stdout("nan", 3);
    if (v < 0.0) buf[n++] = '-';
    double a = v < 0.0 ? -v : v;
    double r = a * 1000000.0 + 0.5;
    if (r >= 9223372036854775808.0) {
        const char *tag = (a == __builtin_inf()) ? "inf" : "ovf";
        memcpy(buf + n, tag, 3);
        return sc_write_stdout(buf, n + 3);
    }
    uint64_t total = (uint64_t)(int64_t)r;
    uint64_t ip = total / 1000000ULL, fp = total % 1000000ULL;
    char digits[24];
    size_t nd = 0;
    do { digits[nd++] = (char)('0' + ip % 10ULL); ip /= 10ULL; } while (ip != 0 && nd < sizeof digits);
    while (nd > 0) buf[n++] = digits[--nd];
    buf[n++] = '.';
    for (int d = 5; d >= 0; --d) { buf[n + (size_t)d] = (char)('0' + fp % 10ULL); fp /= 10ULL; }
    n += 6;
    return sc_write_stdout(buf, n);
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
#if defined(__unix__) || defined(__APPLE__)
    return unlink(path) == 0 ? 0 : -1;
#else
    return remove(path) == 0 ? 0 : -1;
#endif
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
 * glibc 2.43+ (including glibc-based Fil-C) exports C23 `free_sized(ptr, size)`.
 * Fall back to `free(ptr)` on libcs where it is not declared (including musl-based
 * Fil-C and older glibc/BSD/macOS libcs).
 */
#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 43))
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

/*
 * M5c (Q13): integer division/remainder and shift checks, shared by the binary
 * and compound forms. Widths and signedness follow C's usual arithmetic
 * conversions; MIN / -1 is detected by negating at the promoted type. The
 * builtin is used rather than ckd_sub because C23 ckd_* rejects _BitInt.
 */
#define SC_DIV_CHECK(a, b)                                                       \
    do {                                                                         \
        __typeof__((a) / (b)) _sc_divisor = (b);                                  \
        if (_sc_divisor == 0) SC_TRAP();                                          \
        if ((__typeof__(_sc_divisor))-1 < (__typeof__(_sc_divisor))1 &&            \
            _sc_divisor == (__typeof__(_sc_divisor))-1) {                          \
            __typeof__(_sc_divisor) _sc_neg;                                      \
            if (__builtin_sub_overflow((__typeof__(_sc_divisor))0,                 \
                                       (__typeof__(_sc_divisor))(a), &_sc_neg))   \
                SC_TRAP();                                                       \
        }                                                                        \
    } while (0)
/* The width of the promoted left operand; sizeof is right for every type but
 * _BitInt, whose width the emitter passes to SC_SHIFT_CHECK_WIDTH. */
#define SC_SHIFT_CHECK(a, b) SC_SHIFT_CHECK_WIDTH(b, sizeof(+(a)) * 8)
#define SC_SHIFT_CHECK_WIDTH(b, width)                                           \
    do {                                                                         \
        if ((unsigned long long)(b) >= (width)) SC_TRAP();                       \
    } while (0)

/* Without --trap-overflow signed arithmetic wraps (Backend A passes -fwrapv),
 * so a constant expression that wraps is defined. Clang (-Winteger-overflow)
 * and GCC (-Woverflow, on by default) still warn about it, which fails
 * --Werror and Fil-C builds of valid programs. */
#if defined(__clang__)
#pragma clang diagnostic ignored "-Winteger-overflow"
#elif defined(__GNUC__)
#pragma GCC diagnostic ignored "-Woverflow"
#endif

/*
 * M5c: --trap-overflow. The operation runs in C's common type of the promoted
 * operands (the unary + promotes bool, char, short, enum and bitfields) and
 * traps when the result does not fit. Emitted explicitly so the guarantee does
 * not depend on -ftrapv, which GCC skips for some multiplications at -O2.
 *
 * The emitter uses these only where the shared arithmetic plan
 * (sema/checks.h) says the operation traps: a signed common type that is not
 * bit-precise. Native Backend B follows the same plan. The builtins, unlike
 * C23 ckd_*, accept a bit-precise operand whose common type is standard
 * (_BitInt(40) * int64_t).
 */
#define SC_OVF_OP(builtin, op, a, b)                                             \
    ({                                                                           \
        auto _sc_oa = +(a);                                                      \
        auto _sc_ob = +(b);                                                      \
        __typeof__(_sc_oa op _sc_ob) _sc_or;                                     \
        if (builtin(_sc_oa, _sc_ob, &_sc_or)) SC_TRAP();                         \
        _sc_or;                                                                  \
    })
#define SC_OVF_ADD(a, b) SC_OVF_OP(__builtin_add_overflow, +, a, b)
#define SC_OVF_SUB(a, b) SC_OVF_OP(__builtin_sub_overflow, -, a, b)
#define SC_OVF_MUL(a, b) SC_OVF_OP(__builtin_mul_overflow, *, a, b)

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
