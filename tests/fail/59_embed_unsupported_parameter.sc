// EXPECT: SC0030
int main(void) {
    const unsigned char bytes[4] = {
#embed "../pass/embed_data.bin" limit(1) prefix(0,)
    };
    return bytes[0];
}
