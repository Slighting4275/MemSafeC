// EXPECT: SC0029
#define BAD

int main(void) {
    const unsigned char bytes[3] = {
#embed "../pass/embed_data.bin" limit(1BAD)
    };
    return bytes[0];
}
