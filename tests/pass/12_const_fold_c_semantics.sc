#include <stdint.h>

/* Integer constant expressions fold with C23 types: usual arithmetic
 * conversions, unsigned wraparound, two's complement wrap of signed results
 * (Safe C wraps without --trap-overflow), and the full operator set. */
static_assert(!(-1 < 0u));
static_assert(4294967295u + 1u == 0);
static_assert(0u - 1u > 0);
static_assert(0u - 1u == 4294967295u);
static_assert(2147483647 + 1 < 0);
static_assert(-2147483647 - 1 == -2147483647 - 1);
static_assert(5 % 3 == 2);
static_assert(-7 % 3 == -1);
static_assert(-7 / 2 == -3);
static_assert((1 << 4) == 16);
static_assert((256 >> 4) == 16);
static_assert((-16 >> 2) == -4);
static_assert((0xF0 & 0x3C) == 0x30);
static_assert((0xF0 | 0x0F) == 0xFF);
static_assert((0xFF ^ 0x0F) == 0xF0);
static_assert(~0u == 4294967295u);
static_assert((uint8_t)300 == 44);
static_assert((int8_t)200 == -56);
static_assert((uint32_t)-1 == 4294967295u);
static_assert((1 ? 3 : 4) == 3);
static_assert((0 ? 3 : 4) == 4);
static_assert(sizeof(int32_t) * 2 == 8);
static_assert(-1 < (int64_t)0u);

struct Bits {
    unsigned lo : 2 + 1;
    unsigned hi : (1 << 2);
};

int main(void) {
    static_assert(18446744073709551615u + 1u == 0);
    static_assert((uint16_t)65535 + 1 == 65536);
    return 0;
}
