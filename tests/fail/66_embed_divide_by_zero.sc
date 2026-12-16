// EXPECT: error[SC0029]: division by zero in preprocessing integer expression
// EXPECT: tests/fail/66_embed_divide_by_zero.sc:6:46
// EXPECT: help: Use a nonzero divisor.
int main(void) {
    const unsigned char bytes[3] = {
#embed "../pass/embed_data.bin" limit(10 + 1 / 0)
    };
    return bytes[0];
}
