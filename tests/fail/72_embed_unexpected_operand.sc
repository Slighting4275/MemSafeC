// EXPECT: error[SC0029]: unexpected token in preprocessing integer expression
// EXPECT: tests/fail/72_embed_unexpected_operand.sc:6:41
// EXPECT: help: Add an operator between operands or remove the extra token.
int main(void) {
    const unsigned char bytes[3] = {
#embed "../pass/embed_data.bin" limit(1 2)
    };
    return bytes[0];
}
