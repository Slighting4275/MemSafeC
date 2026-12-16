// EXPECT: SC0029
#define JOIN(a, b) a ## b

int main(void) {
    const unsigned char bytes[3] = {
#embed "../pass/embed_data.bin" limit(JOIN(0, 8))
    };
    return bytes[0];
}
