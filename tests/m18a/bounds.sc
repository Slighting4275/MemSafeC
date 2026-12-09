#include "../../tools/sc_pack/codec.sc"

/* Exercise the production copy primitive without the decoder's length guard. */
int main(int argc, char *argv[]) {
    uint8_t out[4] = { 7, 0, 0, 0 };
    if (argc != 2) return 2;
    size_t length = sc_strlen(argv[1]);
    copy_match(out[0..4], 1, 1, length);
    return out[3] == 7 ? 0 : 1;
}
