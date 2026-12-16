// EXPECT: error[SC0029]: decimal integer literal exceeds the signed 64-bit range
int main(void) {
    const unsigned char bytes[3] = {
#embed "../pass/embed_data.bin" limit(9223372036854775808 < 1)
    };
    return bytes[0];
}
