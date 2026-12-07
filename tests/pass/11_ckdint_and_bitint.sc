#include <stdckdint.h>
#include <stdint.h>

int main(void) {
    int32_t out = 0;
    bool ov1 = ckd_add(&out, 20, 22);
    int32_t prod = 0;
    bool ov2 = ckd_mul(&prod, 6, 7);

    const int32_t c = 10;
    typeof_unqual(c) m = c;
    m += 5;

    _BitInt(128) big = 100;
    big += 23;

    if (!ov1 && !ov2 && out == 42 && prod == 42 && m == 15 && big == 123) {
        return 0;
    }
    return 1;
}
