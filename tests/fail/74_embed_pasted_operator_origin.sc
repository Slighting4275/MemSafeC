// EXPECT: error[SC0029]: invalid shift count in preprocessing integer expression
// EXPECT: tests/fail/74_embed_pasted_operator_origin.sc:7:18
// EXPECT: tests/fail/74_embed_pasted_operator_origin.sc:11:39
// EXPECT: token formed by this '##'
// EXPECT: help: Use a shift count between 0 and 63.

#define BAD (1 < ## < 64)

int main(void) {
    const unsigned char bytes[3] = {
#embed "../pass/embed_data.bin" limit(BAD)
    };
    return bytes[0];
}
