// EXPECT: error[SC0029]: floating-point operand in preprocessing integer expression
// EXPECT: tests/fail/71_embed_float_operand.sc:6:40
// EXPECT: help: Use an integer literal instead.
int main(void) {
    const unsigned char bytes[3] = {
#embed "../pass/embed_data.bin" limit((1.0))
    };
    return bytes[0];
}
