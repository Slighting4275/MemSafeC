// EXPECT: SC0029
int main(void) {
    const unsigned char bytes[3] = {
#embed "../pass/embed_data.bin" limit(defined + 1)
    };
    return bytes[0];
}
