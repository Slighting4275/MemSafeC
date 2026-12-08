/* Link the production DSP unit on Mach-O, which lacks checked CRT argv. */
#include "../../tools/sc_wav/wav.h"

int main(void) {
    uint8_t input[18] = {};
    char output[18] = {};
    float left[9] = {};
    float right[1] = {};
    int32_t left_pcm[9] = {};
    int32_t right_pcm[1] = {};
    input[1] = 128;
    struct WaveBlock block = {
        wav_channel(left[0..9], left_pcm[0..9], 9),
        wav_channel(right[0..0], right_pcm[0..0], 0)
    };
    struct WaveReport report = {};
    wav_process_block(input[0..18], output[0..18], &block, false, WAV_HALF, &report);
    return report.frames == 9 && report.left.peak == 16384 ? 0 : 1;
}
