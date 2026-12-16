// EXPECT: SC0030
int main(void) {
    const unsigned char bytes[3] = {
#embed "../pass/embed_data.bin" limit(-1)
    };
    return bytes[0];
}
