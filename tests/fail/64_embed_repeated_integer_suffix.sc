// EXPECT: SC0029
int main(void) {
    const unsigned char bytes[3] = {
#embed "../pass/embed_data.bin" limit(1UU)
    };
    return bytes[0];
}
