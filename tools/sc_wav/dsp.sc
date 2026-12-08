#include "wav.h"

struct WaveChannel wav_channel(float[_Slice] scaled, int16_t[_Slice] pcm, size_t frames) {
    return (struct WaveChannel){ scaled[0..frames], pcm[0..frames] };
}

static int32_t pcm16_sample(uint8_t low, uint8_t high) {
    int32_t bits = (int32_t)low | ((int32_t)high << 8);
    return (int16_t)bits;
}

static void decode_pcm16(float[_Slice] output, const uint8_t[_Slice] input) {
    size_t complete = input.len / 2;
    if (output.len > complete) return;
    for (size_t i = 0; i < output.len; ++i) {
        output[i] = (float)(int16_t)((uint32_t)input[i * 2] | ((uint32_t)input[i * 2 + 1] << 8));
    }
}

static void decode_stereo_pcm16(float[_Slice] left, float[_Slice] right, const uint8_t[_Slice] input) {
    size_t complete = input.len / 4;
    if (left.len > complete || left.len > right.len) return;
    for (size_t i = 0; i < left.len; ++i) {
        left[i] = (float)(int16_t)((uint32_t)input[i * 4] | ((uint32_t)input[i * 4 + 1] << 8));
        right[i] = (float)(int16_t)((uint32_t)input[i * 4 + 2] | ((uint32_t)input[i * 4 + 3] << 8));
    }
}

static void quantize_pcm16(int16_t[_Slice] output, const float[_Slice] input) {
    if (output.len > input.len) return;
    for (size_t i = 0; i < output.len; ++i) {
        float sample = input[i];
        float lower = sample > (float)-32768 ? sample : (float)-32768;
        float bounded = lower < (float)32767 ? lower : (float)32767;
        output[i] = (int16_t)(int32_t)bounded;
    }
}

static void serialize_pcm16(char[_Slice] output, const int16_t[_Slice] input) {
    size_t complete = output.len / 2;
    if (input.len > complete) return;
    for (size_t i = 0; i < input.len; ++i) {
        uint16_t word = (uint16_t)input[i];
        output[i * 2] = (char)(uint8_t)word;
        output[i * 2 + 1] = (char)(uint8_t)(word >> 8);
    }
}

static void serialize_stereo_pcm16(char[_Slice] output, const int16_t[_Slice] left, const int16_t[_Slice] right) {
    size_t complete = output.len / 4;
    if (left.len > complete || left.len > right.len) return;
    for (size_t i = 0; i < left.len; ++i) {
        uint16_t lword = (uint16_t)left[i];
        uint16_t rword = (uint16_t)right[i];
        output[i * 4] = (char)(uint8_t)lword;
        output[i * 4 + 1] = (char)(uint8_t)(lword >> 8);
        output[i * 4 + 2] = (char)(uint8_t)rword;
        output[i * 4 + 3] = (char)(uint8_t)(rword >> 8);
    }
}

static uint32_t peak_pcm16(const int16_t[_Slice] input, uint32_t peak) {
    for (size_t i = 0; i < input.len; ++i) {
        int32_t sample = (int32_t)input[i];
        uint32_t magnitude = (uint32_t)(sample < 0 ? -sample : sample);
        peak = magnitude > peak ? magnitude : peak;
    }
    return peak;
}

static void apply_gain(float[_Slice] samples, int gain) {
    if (gain == WAV_HALF) {
        for (size_t i = 0; i < samples.len; ++i) samples[i] = samples[i] * (float)0.5;
    } else if (gain == WAV_DOUBLE) {
        for (size_t i = 0; i < samples.len; ++i) samples[i] = samples[i] * (float)2.0;
    }
}

static uint64_t sum_squares(const int16_t[_Slice] pcm) {
    int64_t sum = 0;
    for (size_t i = 0; i < pcm.len; ++i) sum += (int64_t)pcm[i] * (int64_t)pcm[i];
    return (uint64_t)sum;
}

static void finish_channel(struct WaveChannel *channel, int gain,
                           struct ChannelReport *report) {
    apply_gain(channel->scaled, gain);
    float[_Slice] scaled = channel->scaled;
    int16_t[_Slice] pcm = channel->pcm;
    quantize_pcm16(pcm, scaled);
    report->peak = peak_pcm16(pcm, report->peak);
    report->squares += sum_squares(pcm);
}

void wav_process_block(const uint8_t[_Slice] bytes, char[_Slice] output, struct WaveBlock *block, bool stereo,
                       int gain, struct WaveReport *report) {
    size_t frame_bytes = stereo ? 4 : 2;
    {
        float[_Slice] left = block->left.scaled;
        size_t i = 0;
        if (stereo) {
            float[_Slice] right = block->right.scaled;
            size_t complete = bytes.len / 4;
            if (left.len <= complete && left.len <= right.len) {
                /* A short block can use its scalar loop without setting up three ranges. */
                if (left.len >= 16) {
                    decode_stereo_pcm16(left, right, bytes);
                    i = left.len;
                } else {
                    for (; i < left.len; ++i) {
                        size_t pos = 4 * i;
                        left[i] = (float)pcm16_sample(bytes[pos], bytes[pos + 1]);
                        right[i] = (float)pcm16_sample(bytes[pos + 2], bytes[pos + 3]);
                    }
                }
            }
        } else {
            size_t complete = bytes.len / 2;
            if (left.len <= complete) {
                decode_pcm16(left, bytes);
                i = left.len;
            }
        }
        /* An incomplete frame still takes the original checked access path. */
        for (; i < left.len; ++i) {
            size_t pos = i * frame_bytes;
            left[i] = (float)pcm16_sample(bytes[pos], bytes[pos + 1]);
            if (stereo) block->right.scaled[i] = (float)pcm16_sample(bytes[pos + 2], bytes[pos + 3]);
        }
    }
    finish_channel(&block->left, gain, &report->left);
    if (stereo) finish_channel(&block->right, gain, &report->right);

    const int16_t[_Slice] left_pcm = block->left.pcm;
    size_t i = 0;
    if (stereo) {
        const int16_t[_Slice] right_pcm = block->right.pcm;
        size_t complete = output.len / 4;
        if (left_pcm.len <= complete && left_pcm.len <= right_pcm.len) {
            serialize_stereo_pcm16(output, left_pcm, right_pcm);
            i = left_pcm.len;
        }
    } else {
        size_t complete = output.len / 2;
        if (left_pcm.len <= complete) {
            serialize_pcm16(output, left_pcm);
            i = left_pcm.len;
        }
    }
    for (; i < left_pcm.len; ++i) {
        size_t pos = i * frame_bytes;
        uint16_t left = (uint16_t)left_pcm[i];
        output[pos] = (char)(uint8_t)left;
        output[pos + 1] = (char)(uint8_t)(left >> 8);
        if (stereo) {
            uint16_t right = (uint16_t)block->right.pcm[i];
            output[pos + 2] = (char)(uint8_t)right;
            output[pos + 3] = (char)(uint8_t)(right >> 8);
        }
    }
    report->frames += left_pcm.len;
}
