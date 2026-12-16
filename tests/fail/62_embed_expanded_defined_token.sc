// EXPECT: SC0029
#define COUNT defined

int main(void) {
    const unsigned char bytes[3] = {
#embed "../pass/embed_data.bin" limit(COUNT + 1)
    };
    return bytes[0];
}
