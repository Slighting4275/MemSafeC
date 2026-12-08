#include <stddef.h>
#include <stdint.h>

/* Volatile induction variables force the reference loops to execute one
 * element at a time in both the native and C backends. */
void add_f32(float[_Slice] dst, const float[_Slice] a, const float[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (size_t i = 0; i < dst.len; ++i) dst[i] = a[i] + b[i];
}

void add_f32_scalar(float[_Slice] dst, const float[_Slice] a, const float[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (volatile size_t i = 0; i < dst.len; i = i + 1) dst[i] = a[i] + b[i];
}

void sub_f32(float[_Slice] dst, const float[_Slice] a, const float[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (size_t i = 0; i < dst.len; ++i) dst[i] = a[i] - b[i];
}

void sub_f32_scalar(float[_Slice] dst, const float[_Slice] a, const float[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (volatile size_t i = 0; i < dst.len; i = i + 1) dst[i] = a[i] - b[i];
}

void mul_f32(float[_Slice] dst, const float[_Slice] a, const float[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (size_t i = 0; i < dst.len; ++i) dst[i] = a[i] * b[i];
}

void mul_f32_scalar(float[_Slice] dst, const float[_Slice] a, const float[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (volatile size_t i = 0; i < dst.len; i = i + 1) dst[i] = a[i] * b[i];
}

void div_f32(float[_Slice] dst, const float[_Slice] a, const float[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (size_t i = 0; i < dst.len; ++i) dst[i] = a[i] / b[i];
}

void div_f32_scalar(float[_Slice] dst, const float[_Slice] a, const float[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (volatile size_t i = 0; i < dst.len; i = i + 1) dst[i] = a[i] / b[i];
}

void add_f64(double[_Slice] dst, const double[_Slice] a, const double[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (size_t i = 0; i < dst.len; ++i) dst[i] = a[i] + b[i];
}

void add_f64_scalar(double[_Slice] dst, const double[_Slice] a, const double[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (volatile size_t i = 0; i < dst.len; i = i + 1) dst[i] = a[i] + b[i];
}

void sub_f64(double[_Slice] dst, const double[_Slice] a, const double[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (size_t i = 0; i < dst.len; ++i) dst[i] = a[i] - b[i];
}

void sub_f64_scalar(double[_Slice] dst, const double[_Slice] a, const double[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (volatile size_t i = 0; i < dst.len; i = i + 1) dst[i] = a[i] - b[i];
}

void mul_f64(double[_Slice] dst, const double[_Slice] a, const double[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (size_t i = 0; i < dst.len; ++i) dst[i] = a[i] * b[i];
}

void mul_f64_scalar(double[_Slice] dst, const double[_Slice] a, const double[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (volatile size_t i = 0; i < dst.len; i = i + 1) dst[i] = a[i] * b[i];
}

void div_f64(double[_Slice] dst, const double[_Slice] a, const double[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (size_t i = 0; i < dst.len; ++i) dst[i] = a[i] / b[i];
}

void div_f64_scalar(double[_Slice] dst, const double[_Slice] a, const double[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (volatile size_t i = 0; i < dst.len; i = i + 1) dst[i] = a[i] / b[i];
}

void chained_f32(float[_Slice] dst, const float[_Slice] a, const float[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (size_t i = 0; i < dst.len; ++i) dst[i] = (a[i] + b[i]) - b[i];
}

void chained_f32_scalar(float[_Slice] dst, const float[_Slice] a, const float[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (volatile size_t i = 0; i < dst.len; i = i + 1) dst[i] = (a[i] + b[i]) - b[i];
}

void chained_f64(double[_Slice] dst, const double[_Slice] a, const double[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (size_t i = 0; i < dst.len; ++i) dst[i] = (a[i] + b[i]) - a[i];
}

void chained_f64_scalar(double[_Slice] dst, const double[_Slice] a, const double[_Slice] b) {
    if (dst.len > a.len || dst.len > b.len) return;
    for (volatile size_t i = 0; i < dst.len; i = i + 1) dst[i] = (a[i] + b[i]) - a[i];
}

void scale_f32(float[_Slice] dst) {
    for (size_t i = 0; i < dst.len; ++i) dst[i] = dst[i] * (float)0.5;
}

void scale_f32_scalar(float[_Slice] dst) {
    for (volatile size_t i = 0; i < dst.len; i = i + 1) dst[i] = dst[i] * (float)0.5;
}

void scale_f64(double[_Slice] dst) {
    for (size_t i = 0; i < dst.len; ++i) dst[i] = dst[i] / 2.0;
}

void scale_f64_scalar(double[_Slice] dst) {
    for (volatile size_t i = 0; i < dst.len; i = i + 1) dst[i] = dst[i] / 2.0;
}

void read_unproven(float[_Slice] dst, const float[_Slice] in) {
    for (size_t i = 0; i < dst.len; ++i) dst[i] = in[i] + in[i];
}

void write_unproven(double[_Slice] dst, const double[_Slice] in) {
    for (size_t i = 0; i < in.len; ++i) dst[i] = in[i] * in[i];
}
