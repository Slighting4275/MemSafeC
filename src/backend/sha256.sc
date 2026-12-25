/*
 * SHA-256 (FIPS 180-4) in Safe C23, streaming and one-shot. The bootstrap emits
 * this unit with `emit-c --lib`; sha256.c adapts it to the C API in sha256.h.
 */

#include <stddef.h>
#include <stdint.h>

static constexpr size_t SHA_BLOCK = 64;
static constexpr size_t SHA_DIGEST = 32;
static constexpr size_t SHA_LENGTH_AT = 56; /* Where a final block keeps the bit length. */

struct ShaState {
    uint32_t h[8];
    uint8_t block[SHA_BLOCK]; /* The first `used` bytes await a full block. */
    size_t used;
    uint64_t total; /* Bytes hashed so far. */
};

static const uint32_t K[64] = {
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
    0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
    0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
    0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
    0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
    0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
    0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
    0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U,
};

static uint32_t rotr(uint32_t x, uint32_t n) {
    return (x >> n) | (x << (32U - n));
}

/* Folds one 64-byte block into the hash value. */
static void compress(uint32_t[_Slice] h, const uint8_t[_Slice] block) {
    uint32_t w[64] = {};
    for (size_t i = 0; i < 16; ++i) {
        w[i] = ((uint32_t)block[i * 4] << 24) | ((uint32_t)block[i * 4 + 1] << 16) |
               ((uint32_t)block[i * 4 + 2] << 8) | (uint32_t)block[i * 4 + 3];
    }
    for (size_t i = 16; i < 64; ++i) {
        uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    uint32_t a = h[0];
    uint32_t b = h[1];
    uint32_t c = h[2];
    uint32_t d = h[3];
    uint32_t e = h[4];
    uint32_t f = h[5];
    uint32_t g = h[6];
    uint32_t last = h[7];
    for (size_t i = 0; i < 64; ++i) {
        uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
        uint32_t choice = (e & f) ^ (~e & g);
        uint32_t t1 = last + s1 + choice + K[i] + w[i];
        uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
        uint32_t majority = (a & b) ^ (a & c) ^ (b & c);
        last = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + s0 + majority;
    }
    h[0] += a;
    h[1] += b;
    h[2] += c;
    h[3] += d;
    h[4] += e;
    h[5] += f;
    h[6] += g;
    h[7] += last;
}

void sc_sha256_core_init(struct ShaState *s) {
    *s = (struct ShaState){
        .h = { 0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU, 0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U },
    };
}

/* Copies bytes of data from `at` into the pending block until either runs out;
 * returns the offset after the last byte taken. */
static size_t fill(struct ShaState *s, const uint8_t[_Slice] data, size_t at) {
    size_t p = at;
    while (p < data.len && s->used < SHA_BLOCK) {
        s->block[s->used] = data[p];
        ++s->used;
        ++p;
    }
    return p;
}

void sc_sha256_core_update(struct ShaState *s, const uint8_t[_Slice] data) {
    size_t at = 0;
    s->total += data.len;
    if (s->used > 0) {
        at = fill(s, data, 0);
        if (s->used < SHA_BLOCK) return;
        compress(s->h[0..8], s->block[0..SHA_BLOCK]);
        s->used = 0;
    }
    while (data.len - at >= SHA_BLOCK) {
        compress(s->h[0..8], data[at..at + SHA_BLOCK]);
        at += SHA_BLOCK;
    }
    fill(s, data, at);
}

/* Pads, then writes the 32-byte digest to the start of out. The state needs
 * another init before it can hash again. */
void sc_sha256_core_final(struct ShaState *s, uint8_t[_Slice] out) {
    uint64_t bits = s->total * 8;
    s->block[s->used] = 0x80;
    ++s->used;
    if (s->used > SHA_LENGTH_AT) {
        while (s->used < SHA_BLOCK) {
            s->block[s->used] = 0;
            ++s->used;
        }
        compress(s->h[0..8], s->block[0..SHA_BLOCK]);
        s->used = 0;
    }
    while (s->used < SHA_LENGTH_AT) {
        s->block[s->used] = 0;
        ++s->used;
    }
    for (size_t i = 0; i < 8; ++i) s->block[SHA_LENGTH_AT + i] = (uint8_t)(bits >> (56 - i * 8));
    compress(s->h[0..8], s->block[0..SHA_BLOCK]);
    s->used = 0;

    uint8_t[_Slice] digest = out[0..SHA_DIGEST];
    for (size_t i = 0; i < SHA_DIGEST; ++i) digest[i] = (uint8_t)(s->h[i / 4] >> (24 - i % 4 * 8));
}

void sc_sha256_core_digest(const uint8_t[_Slice] data, uint8_t[_Slice] out) {
    struct ShaState s = {};
    sc_sha256_core_init(&s);
    sc_sha256_core_update(&s, data);
    sc_sha256_core_final(&s, out);
}
