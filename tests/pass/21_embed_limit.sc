#define BYTE_LIMIT(n) ((n) - 1)

int main(void) {
    const unsigned char one[3] = {
#embed "embed_data.bin" __limit__(BYTE_LIMIT(2))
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
