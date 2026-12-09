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

#include <stdckdint.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* M5c: flushed per call, like Native Backend B's one write(2) per call, so
 * output written before a trap is not lost and stays ordered with sc_write_fd. */
static inline int64_t sc_write_stdout(const char *buf, size_t len) {
    size_t n = fwrite(buf, 1, len, stdout);
    if (fflush(stdout) == EOF) return -1;
    return (int64_t)n;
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
    for (int32_t fd = 3; fd < 35; ++fd) {
        FILE **slot = sc_fd_table_slot(fd);
        if (slot != nullptr && *slot == nullptr) {
            FILE *f = fopen(path, mode);
            if (f == nullptr) return -1;
            *slot = f;
            return fd;
        }
    }
    return -1;
}

static inline int32_t sc_open_read(const char *path) { return sc_open_mode(path, "rb"); }
static inline int32_t sc_open_write(const char *path) { return sc_open_mode(path, "wb"); }

static inline int64_t sc_read_fd(int32_t fd, uint8_t *buf, size_t len) {
    FILE **slot = sc_fd_table_slot(fd);
    if (slot == nullptr || *slot == nullptr) return -1;
    clearerr(*slot);
    size_t n = fread(buf, 1, len, *slot);
    return n == 0 && ferror(*slot) ? -1 : (int64_t)n;
}

static inline int64_t sc_write_fd(int32_t fd, const uint8_t *buf, size_t len) {
    FILE **slot = sc_fd_table_slot(fd);
    if (slot == nullptr || *slot == nullptr) return -1;
    clearerr(*slot);
    size_t n = fwrite(buf, 1, len, *slot);
    if (fflush(*slot) != 0 || (n == 0 && ferror(*slot))) return -1;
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

/*
 * M5c: --trap-overflow. The operation runs in C's common type of the promoted
 * operands (the unary + promotes bool, char, short, enum and bitfields); a
 * signed result that does not fit traps, an unsigned one wraps. Emitted
 * explicitly so the guarantee does not depend on -ftrapv, which GCC skips for
 * some multiplications at -O2. Native Backend B applies the same rule.
 *
 * _BitInt is excluded: when the common type is bit-precise the operation runs
 * unchecked, as natively. The emitter cannot always tell, because a binary
 * expression records its left operand's type, so the C compiler decides with
 * _Generic. The builtins replace ckd_*, which C23 rejects for a bit-precise
 * operand even when the common type is standard (uint64_t * _BitInt(40)).
 */
/* Without --trap-overflow signed arithmetic wraps (Backend A passes -fwrapv),
 * so a constant expression that wraps is defined. Clang (-Winteger-overflow)
 * and GCC (-Woverflow, on by default) still warn about it, which fails
 * --Werror and Fil-C builds of valid programs. */
#if defined(__clang__)
#pragma clang diagnostic ignored "-Winteger-overflow"
#elif defined(__GNUC__)
#pragma GCC diagnostic ignored "-Woverflow"
#endif
#define SC_OVF_STANDARD_INT(x)                                                   \
    _Generic((x), int: 1, unsigned int: 1, long: 1, unsigned long: 1,           \
             long long: 1, unsigned long long: 1, default: 0)
#define SC_OVF_OP(builtin, op, a, b)                                             \
    ({                                                                           \
        auto _sc_oa = +(a);                                                      \
        auto _sc_ob = +(b);                                                      \
        __typeof__(_sc_oa op _sc_ob) _sc_or;                                     \
        if (SC_OVF_STANDARD_INT(_sc_or)) {                                       \
            if (builtin(_sc_oa, _sc_ob, &_sc_or) &&                              \
                (__typeof__(_sc_or))-1 < (__typeof__(_sc_or))1)                  \
                SC_TRAP();                                                       \
        } else {                                                                 \
            _sc_or = _sc_oa op _sc_ob;                                           \
        }                                                                        \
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
