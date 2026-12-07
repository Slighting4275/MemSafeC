#include <stddef.h>
#include <stdint.h>

#define I32_MIN (-2147483647 - 1)
#define I32_MAX 2147483647
#define U32_MAX 4294967295U
#define I64_MIN (-9223372036854775807LL - 1)
#define I64_MAX 9223372036854775807LL
#define U64_MAX 18446744073709551615ULL
#define WINDOW 22
#define CAPACITY 26

static int64_t sum_widen_i32(const int32_t[_Slice] s) {
    int64_t sum = I64_MAX;
    for (size_t i = 0; i < s.len; ++i) sum += (int64_t)s[i] * 3 + 1;
    return sum;
}

static uint64_t sum_widen_u32(const uint32_t[_Slice] s) {
    uint64_t sum = U64_MAX;
    for (size_t i = 0; i < s.len; ++i) sum += s[i];
    return sum;
}

static int32_t sum_i32(const int32_t[_Slice] s) {
    int32_t sum = I32_MAX;
    for (size_t i = 0; i < s.len; ++i) sum += s[i];
    return sum;
}

static uint32_t sum_u32(const uint32_t[_Slice] s) {
    uint32_t sum = U32_MAX;
    for (size_t i = 0; i < s.len; ++i) sum += s[i];
    return sum;
}

static int64_t sum_i64(const int64_t[_Slice] s) {
    int64_t sum = I64_MIN;
    for (size_t i = 0; i < s.len; ++i) sum += s[i];
    return sum;
}

static uint64_t sum_u64(const uint64_t[_Slice] s) {
    uint64_t sum = U64_MAX;
    for (size_t i = 0; i < s.len; ++i) sum += s[i];
    return sum;
}

static void update_i32(int32_t[_Slice] s) {
    for (size_t i = 0; i < s.len; ++i) s[i] = s[i] + 1;
}

static void update_u32(uint32_t[_Slice] s) {
    for (size_t i = 0; i < s.len; ++i) s[i] = (s[i] ^ 3U) + 5U;
}

static void update_i64(int64_t[_Slice] s) {
    for (size_t i = 0; i < s.len; ++i) s[i] = s[i] - 1;
}

static void update_u64(uint64_t[_Slice] s) {
    for (size_t i = 0; i < s.len; ++i) s[i] = s[i] + 1U;
}

static void dependent_overlap(uint32_t[_Slice] s) {
    if (s.len == 0) return;
    /* The first store changes the source read by every later iteration. */
    for (size_t i = 0; i < s.len; ++i) s[i] = s[0] + 1U;
}

static void word(uint64_t bits) {
    sc_print_hex64(bits);
    sc_print(" ");
}

static size_t aligned_origin(uintptr_t address, size_t element_size) {
    return (((uintptr_t)0 - address) & 15U) / element_size;
}

/* Check the actual address in addition to selecting the offset. */
static void check_base(uintptr_t address, size_t offset, size_t element_size) {
    if ((address & 15U) != ((offset * element_size) & 15U)) sc_exit(91);
}

/* Four extra slots allow for alignment padding before the initialized window. */
static void check_i32(size_t length, size_t offset) {
    int32_t data[CAPACITY] = {};
    const int32_t pattern[8] = {I32_MAX, I32_MIN, -1, 0, 1, I32_MAX, 7, -9};
    size_t origin = 0;
    __unsafe { origin = aligned_origin((uintptr_t)&data[0], 4); }
    for (size_t j = 0; j < WINDOW; ++j) data[origin + j] = pattern[j & 7];
    size_t lo = origin + offset;
    size_t hi = lo + length;
    __unsafe { check_base((uintptr_t)&data[lo], offset, 4); }
    {
        const int32_t[_Slice] s = data[lo..hi];
        word((uint64_t)sum_widen_i32(s));
        word((uint32_t)sum_i32(s));
    }
    {
        int32_t[_Slice] s = data[lo..hi];
        update_i32(s);
    }
    for (size_t j = 0; j < WINDOW; ++j) word((uint32_t)data[origin + j]);
}

static void check_u32(size_t length, size_t offset) {
    uint32_t data[CAPACITY] = {};
    const uint32_t pattern[8] = {U32_MAX, 0, 2147483648U, 1, 2147483647U, U32_MAX - 1U, 5, 9};
    size_t origin = 0;
    __unsafe { origin = aligned_origin((uintptr_t)&data[0], 4); }
    for (size_t j = 0; j < WINDOW; ++j) data[origin + j] = pattern[j & 7];
    size_t lo = origin + offset;
    size_t hi = lo + length;
    __unsafe { check_base((uintptr_t)&data[lo], offset, 4); }
    {
        const uint32_t[_Slice] s = data[lo..hi];
        word(sum_widen_u32(s));
        word(sum_u32(s));
    }
    {
        uint32_t[_Slice] s = data[lo..hi];
        update_u32(s);
    }
    for (size_t j = 0; j < WINDOW; ++j) word(data[origin + j]);
}

static void check_i64(size_t length, size_t offset) {
    int64_t data[CAPACITY] = {};
    const int64_t pattern[8] = {I64_MAX, I64_MIN, -1, 0, 1, I64_MAX, 4294967297LL, -9};
    size_t origin = 0;
    __unsafe { origin = aligned_origin((uintptr_t)&data[0], 8); }
    for (size_t j = 0; j < WINDOW; ++j) data[origin + j] = pattern[j & 7];
    size_t lo = origin + offset;
    size_t hi = lo + length;
    __unsafe { check_base((uintptr_t)&data[lo], offset, 8); }
    {
        const int64_t[_Slice] s = data[lo..hi];
        word((uint64_t)sum_i64(s));
    }
    {
        int64_t[_Slice] s = data[lo..hi];
        update_i64(s);
    }
    for (size_t j = 0; j < WINDOW; ++j) word((uint64_t)data[origin + j]);
}

static void check_u64(size_t length, size_t offset) {
    uint64_t data[CAPACITY] = {};
    const uint64_t pattern[8] = {U64_MAX, 0, 9223372036854775808ULL, 1, I64_MAX, U64_MAX - 1U, 4294967297ULL, 9};
    size_t origin = 0;
    __unsafe { origin = aligned_origin((uintptr_t)&data[0], 8); }
    for (size_t j = 0; j < WINDOW; ++j) data[origin + j] = pattern[j & 7];
    size_t lo = origin + offset;
    size_t hi = lo + length;
    __unsafe { check_base((uintptr_t)&data[lo], offset, 8); }
    {
        const uint64_t[_Slice] s = data[lo..hi];
        word(sum_u64(s));
    }
    {
        uint64_t[_Slice] s = data[lo..hi];
        update_u64(s);
    }
    for (size_t j = 0; j < WINDOW; ++j) word(data[origin + j]);
}

int main(void) {
    const size_t lengths[9] = {0, 1, 3, 4, 7, 8, 15, 16, 17};
    for (size_t j = 0; j < 9; ++j) {
        for (size_t offset = 0; offset < 4; ++offset) {
            size_t length = lengths[j];
            word(length);
            word(offset);
            check_i32(length, offset);
            check_u32(length, offset);
            check_i64(length, offset);
            check_u64(length, offset);
            sc_print("\n");
        }
    }

    uint32_t shared[11] = {97, 17, 6, 2, 8, 9, 5, 14, 12, 3, 100};
    {
        uint32_t[_Slice] s = shared[1..10];
        dependent_overlap(s);
    }
    sc_print("overlap ");
    for (size_t j = 0; j < 11; ++j) word(shared[j]);
    sc_print("\n");
    return 0;
}
