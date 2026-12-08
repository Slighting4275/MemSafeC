#include <stddef.h>
#include <stdint.h>

struct WaveChannel wav_channel(float[_Slice] scaled, int32_t[_Slice] pcm, size_t frames) {
    return (struct WaveChannel){ scaled[0..frames], pcm[0..frames] };
}

static int32_t pcm16_sample(uint8_t low, uint8_t high) {
    int32_t bits = (int32_t)low | ((int32_t)high << 8);
    return bits >= 32768 ? bits - 65536 : bits;
}

static int32_t quantize(float sample) {
    if (sample < (float)-32768) return -32768;
    if (sample > (float)32767) return 32767;
    return (int32_t)sample;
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
    for (size_t i = 0; i < channel->scaled.len; ++i) {
        int32_t sample = quantize(channel->scaled[i]);
        channel->pcm[i] = sample;
        uint32_t magnitude = (uint32_t)(sample < 0 ? -sample : sample);
        if (magnitude > report->peak) report->peak = magnitude;
    }
    report->squares += sum_squares(channel->pcm);
}

void wav_process_block(const uint8_t[_Slice] bytes, char[_Slice] output, struct WaveBlock *block, bool stereo,
                       int gain, struct WaveReport *report) {
    size_t frame_bytes = stereo ? 4 : 2;
    for (size_t i = 0; i < block->left.scaled.len; ++i) {
        size_t pos = i * frame_bytes;
        block->left.scaled[i] = (float)pcm16_sample(bytes[pos], bytes[pos + 1]);
        if (stereo) block->right.scaled[i] = (float)pcm16_sample(bytes[pos + 2], bytes[pos + 3]);
    }
    finish_channel(&block->left, gain, &report->left);
    if (stereo) finish_channel(&block->right, gain, &report->right);

    for (size_t i = 0; i < block->left.pcm.len; ++i) {
        size_t pos = i * frame_bytes;
        uint16_t left = (uint16_t)block->left.pcm[i];
        output[pos] = (char)(uint8_t)left;
        output[pos + 1] = (char)(uint8_t)(left >> 8);
        if (stereo) {
            uint16_t right = (uint16_t)block->right.pcm[i];
            output[pos + 2] = (char)(uint8_t)right;
            output[pos + 3] = (char)(uint8_t)(right >> 8);
        }
    }
    report->frames += block->left.pcm.len;
}
