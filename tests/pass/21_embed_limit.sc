#define BYTE_LIMIT(n) ((n) - 1)
#define JOIN(a, b) a ## b

int main(void) {
    const unsigned char one[3] = {
#embed "embed_data.bin" __limit__(/* A block comment can span
                                    physical lines. */ BYTE_LIMIT(JOIN(0x, 2)))
    };
    const unsigned char none[3] = {
#embed "embed_data.bin" limit(0)
    };
    const unsigned char all[3] = {
#embed "embed_data.bin" limit(18446744073709551615ULL)
    };
    return one[0] != 72 || one[1] != 0 || one[2] != 0 ||
           none[0] != 0 || none[1] != 0 || none[2] != 0 ||
           all[0] != 72 || all[1] != 105 || all[2] != 33;
}
