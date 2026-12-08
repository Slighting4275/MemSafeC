#include <stddef.h>
#include <stdint.h>

void add_u32(uint32_t[_Slice] dst, const uint32_t[_Slice] a, const uint32_t[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (size_t i = 0; i < dst.len; ++i) dst[i] = a[i] + b[i];
}

void mul_i32(int32_t[_Slice] dst, const int32_t[_Slice] a, const int32_t[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (size_t i = 0; i < dst.len; ++i) dst[i] = a[i] * b[i];
}

void bits_u32(uint32_t[_Slice] dst, const uint32_t[_Slice] a, const uint32_t[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (size_t i = 0; i < dst.len; ++i) dst[i] = (a[i] & b[i]) ^ (a[i] | b[i]);
}

void sub_i64(int64_t[_Slice] dst, const int64_t[_Slice] a, const int64_t[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (size_t i = 0; i < dst.len; ++i) dst[i] = a[i] - b[i];
}

void mul_u64(uint64_t[_Slice] dst, const uint64_t[_Slice] a, const uint64_t[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (size_t i = 0; i < dst.len; ++i) dst[i] = a[i] * b[i];
}

void add_mixed_i64(int64_t[_Slice] dst, const int32_t[_Slice] a, const int64_t[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (size_t i = 0; i < dst.len; ++i) dst[i] = (int64_t)a[i] + b[i];
}

int32_t dot_i32(const int32_t[_Slice] a, const int32_t[_Slice] b) {
    if (a.len > b.len) return 0;
    int32_t sum = 0;
    for (size_t i = 0; i < a.len; ++i) sum += a[i] * b[i];
    return sum;
}

int64_t dot_widen_i32(const int32_t[_Slice] a, const int32_t[_Slice] b) {
    if (a.len > b.len) return 0;
    int64_t sum = 0;
    for (size_t i = 0; i < a.len; ++i) sum += (int64_t)a[i] * (int64_t)b[i];
    return sum;
}

uint64_t dot_widen_u32(const uint32_t[_Slice] a, const uint32_t[_Slice] b) {
    if (a.len > b.len) return 0;
    uint64_t sum = 0;
    for (size_t i = 0; i < a.len; ++i) sum += (uint64_t)a[i] * (uint64_t)b[i];
    return sum;
}

int64_t dot_unproven(const int32_t[_Slice] a, const int32_t[_Slice] b) {
    int64_t sum = 0;
    for (size_t i = 0; i < a.len; ++i) sum += (int64_t)a[i] * (int64_t)b[i];
    return sum;
}
