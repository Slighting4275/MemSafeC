// EXPECT: error[SC0029]: invalid numeric literal after preprocessing
// EXPECT: tests/fail/75_embed_macro_literal_origin.sc:7:13
// EXPECT: tests/fail/75_embed_macro_literal_origin.sc:11:39
// EXPECT: token in the macro definition
// EXPECT: help: Check the literal's digits, separators, and suffix after macro expansion.

#define BAD 1UU

int main(void) {
    const unsigned char bytes[3] = {
#embed "../pass/embed_data.bin" limit(BAD)
    };
    return bytes[0];
}
