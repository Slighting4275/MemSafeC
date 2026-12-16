// EXPECT: SC0029
#define JOIN(a, b) a ## b

int main(void) {
    const unsigned char bytes[3] = {
#embed "../pass/embed_data.bin" limit(JOIN(1844674407370955161, 60ULL))
    };
    return bytes[0];
}
