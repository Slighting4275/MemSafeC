#include <stddef.h>
#include <stdint.h>

int gate(int64_t value);
int pressure(int64_t p0, int64_t p1, int64_t p2,
             int64_t p3, int64_t p4, int64_t p5,
             int64_t p6, int64_t p7, int64_t p8,
             int64_t p9, int64_t p10, int64_t p11,
             int64_t p12, int64_t p13, int64_t p14,
             int64_t p15, int64_t p16, int64_t p17, double fraction, const int32_t[_Slice] held);
int64_t partial(const int32_t[_Slice] input);
int64_t constant_window(const int32_t[_Slice] input, size_t start);
