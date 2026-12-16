// EXPECT: division by zero in preprocessing integer expression
int main(void) {
    const unsigned char bytes[3] = {
#embed "../pass/embed_data.bin" limit(10 + 1 / 0)
    };
    return bytes[0];
}
