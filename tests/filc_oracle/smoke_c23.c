#include <assert.h>
#include <stdckdint.h>
#include <stdfil.h>
#include <stdint.h>
#include <stdlib.h>

[[nodiscard]] static int compute_sum(int a, int b) {
    int out = 0;
    bool overflow = ckd_add(&out, a, b);
    assert(!overflow);
    return out;
}

int main(void) {
    constexpr int base = 20;
    int *p = malloc(sizeof(int));
    assert(p != nullptr);
    *p = compute_sum(base, 22);
    typeof(*p) val = *p;
    assert(val == 42);
    zprintf("PASS: filc C23 smoke test ptr=%P val=%d\n", p, val);
    free_sized(p, sizeof(int));
    return 0;
}
