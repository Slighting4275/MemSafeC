#include "wav.h"

struct WaveChannel wav_channel(float[_Slice] scaled, int32_t[_Slice] pcm, size_t frames) {
    return (struct WaveChannel){ scaled[0..frames], pcm[0..frames] };
}

static int32_t pcm16_sample(uint8_t low, uint8_t high) {
    int32_t bits = (int32_t)low | ((int32_t)high << 8);
    return (int16_t)bits;
}

static int32_t quantize(float sample) {
    float bounded = sample < (float)-32768 ? (float)-32768 : sample;
    return (int32_t)(bounded > (float)32767 ? (float)32767 : bounded);
}

static void apply_gain(float[_Slice] samples, int gain) {
    if (gain == WAV_HALF) {
        for (size_t i = 0; i < samples.len; ++i) samples[i] = samples[i] * (float)0.5;
    } else if (gain == WAV_DOUBLE) {
        for (size_t i = 0; i < samples.len; ++i) samples[i] = samples[i] * (float)2.0;
    }
}

static uint64_t sum_squares(const int32_t[_Slice] pcm) {
    int64_t sum = 0;
    for (size_t i = 0; i < pcm.len; ++i) sum += (int64_t)pcm[i] * (int64_t)pcm[i];
    return (uint64_t)sum;
}

static void finish_channel(struct WaveChannel *channel, int gain,
                           struct ChannelReport *report) {
    apply_gain(channel->scaled, gain);
    float[_Slice] scaled = channel->scaled;
    int32_t[_Slice] pcm = channel->pcm;
    uint32_t peak = report->peak;
    for (size_t i = 0; i < scaled.len; ++i) {
        int32_t sample = quantize(scaled[i]);
        pcm[i] = sample;
        uint32_t magnitude = (uint32_t)(sample < 0 ? -sample : sample);
        peak = magnitude > peak ? magnitude : peak;
    }
    report->peak = peak;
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
                for (; i < left.len; ++i) {
                    size_t pos = 4 * i;
                    left[i] = (float)pcm16_sample(bytes[pos], bytes[pos + 1]);
                    right[i] = (float)pcm16_sample(bytes[pos + 2], bytes[pos + 3]);
                }
            }
        } else {
            size_t complete = bytes.len / 2;
            if (left.len <= complete) {
                for (; i < left.len; ++i) {
                    size_t pos = 2 * i;
                    left[i] = (float)pcm16_sample(bytes[pos], bytes[pos + 1]);
                }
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

    const int32_t[_Slice] left_pcm = block->left.pcm;
    size_t i = 0;
    if (stereo) {
        const int32_t[_Slice] right_pcm = block->right.pcm;
        size_t complete = output.len / 4;
        if (left_pcm.len <= complete && left_pcm.len <= right_pcm.len) {
            for (; i < left_pcm.len; ++i) {
                size_t pos = 4 * i;
                uint16_t left = (uint16_t)left_pcm[i];
                uint16_t right = (uint16_t)right_pcm[i];
                output[pos] = (char)(uint8_t)left;
                output[pos + 1] = (char)(uint8_t)(left >> 8);
                size_t right_pos = 4 * i + 2;
                output[right_pos] = (char)(uint8_t)right;
                output[right_pos + 1] = (char)(uint8_t)(right >> 8);
            }
        }
    } else {
        size_t complete = output.len / 2;
        if (left_pcm.len <= complete) {
            for (; i < left_pcm.len; ++i) {
                size_t pos = 2 * i;
                uint16_t left = (uint16_t)left_pcm[i];
                output[pos] = (char)(uint8_t)left;
                output[pos + 1] = (char)(uint8_t)(left >> 8);
            }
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
