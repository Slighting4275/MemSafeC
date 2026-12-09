#include "../../tools/sc_wav/dsp.sc"

int main(void) {
    char output[132] = {};
    int16_t left[33] = {};
    int16_t right[33] = {};
    for (size_t i = 0; i < 33; ++i) {
        left[i] = (int16_t)(200 + 2 * i);
        right[i] = (int16_t)(400 + 2 * i);
    }
    serialize_stereo_pcm16(output[0..132], left[0..33], right[0..33]);
    return (uint8_t)output[128] == 8 && (uint8_t)output[130] == 208 ? 0 : 1;
}
