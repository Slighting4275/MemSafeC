// EXPECT: error[SC0029]: division by zero in preprocessing integer expression
// EXPECT: tests/fail/70_embed_macro_divide_by_zero.sc:7:16
// EXPECT: tests/fail/70_embed_macro_divide_by_zero.sc:11:39
// EXPECT: token in the macro definition
// EXPECT: help: Use a nonzero divisor.

#define BAD (2 / 0)

int main(void) {
    const unsigned char bytes[3] = {
#embed "../pass/embed_data.bin" limit(BAD)
    };
    return bytes[0];
}
