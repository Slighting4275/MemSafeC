#include <stddef.h>
#include <stdint.h>

float sum_f32(const float[_Slice] a, float seed) {
    float acc = seed;
    for (size_t i = 0; i < a.len; ++i) acc += a[i];
    return acc;
}

double sum_f64(const double[_Slice] a, double seed) {
    double acc = seed;
    for (size_t i = 0; i < a.len; ++i) acc = acc + a[i];
    return acc;
}

float dot_f32(const float[_Slice] a, const float[_Slice] b, float seed) {
    if (a.len > b.len) return seed;
    float acc = seed;
    for (size_t i = 0; i < a.len; ++i) acc = acc + a[i] * b[i];
    return acc;
}

double dot_f64(const double[_Slice] a, const double[_Slice] b, double seed) {
    if (a.len > b.len) return seed;
    double acc = seed;
    for (size_t i = 0; i < a.len; ++i) acc += a[i] * b[i];
    return acc;
}

float unchecked_dot_f32(const float[_Slice] a, const float[_Slice] b) {
    float acc = 0.0;
    for (size_t i = 0; i < a.len; ++i) acc += a[i] * b[i];
    return acc;
}

double unchecked_dot_f64(const double[_Slice] a, const double[_Slice] b) {
    double acc = 0.0;
    for (size_t i = 0; i < a.len; ++i) acc = acc + a[i] * b[i];
    return acc;
}
