/* M5d stress: byte codecs over slices (CRC-32, run-length coding, varints). */
#include <stdint.h>
#include <stddef.h>

static uint32_t crc32_slice(const uint8_t[_Slice] s) {
    uint32_t c = 0xFFFFFFFFU;
    for (size_t i = 0; i < s.len; ++i) {
        c ^= s[i];
        for (int k = 0; k < 8; ++k) {
            uint32_t m = 0U - (c & 1U);
            c = (c >> 1) ^ (0xEDB88320U & m);
        }
    }
    return ~c;
}

/* Run-length encodes src into dst as (count, byte) pairs; returns bytes written. */
static size_t rle_encode(const uint8_t[_Slice] src, uint8_t[_Slice] dst) {
    size_t o = 0;
    size_t i = 0;
    while (i < src.len) {
        uint8_t b = src[i];
        size_t run = 1;
        while (i + run < src.len && src[i + run] == b && run < 255) {
            ++run;
        }
        if (o + 2 > dst.len) {
            return o;
        }
        dst[o] = (uint8_t)run;
        dst[o + 1] = b;
        o += 2;
        i += run;
    }
    return o;
}

static size_t rle_decode(const uint8_t[_Slice] src, uint8_t[_Slice] dst) {
    size_t o = 0;
    for (size_t i = 0; i + 1 < src.len; i += 2) {
        size_t run = src[i];
        for (size_t k = 0; k < run && o < dst.len; ++k) {
            dst[o] = src[i + 1];
            ++o;
        }
    }
    return o;
}

/* LEB128 varint of v into dst at o; returns the new offset. */
static size_t varint_put(uint8_t[_Slice] dst, size_t o, uint64_t v) {
    while (v >= 0x80U && o < dst.len) {
        dst[o] = (uint8_t)(v | 0x80U);
        v >>= 7;
        ++o;
    }
    if (o < dst.len) {
        dst[o] = (uint8_t)v;
        ++o;
    }
    return o;
}

static uint64_t varint_get(const uint8_t[_Slice] src, size_t o, size_t *end) {
    uint64_t v = 0;
    unsigned shift = 0;
    while (o < src.len) {
        uint8_t b = src[o];
        ++o;
        v |= (uint64_t)(b & 0x7FU) << shift;
        if ((b & 0x80U) == 0) {
            break;
        }
        shift += 7;
    }
    *end = o;
    return v;
}

/* Workload: fills a 4 KiB buffer with runs, round-trips it through RLE,
 * round-trips 256 varints (including values >= 2^63) and returns a digest. */
uint64_t stress_codec(uint64_t seed) {
    uint8_t buf[4096] = {};
    uint8_t enc[8192] = {};
    uint8_t dec[4096] = {};
    uint64_t s = seed;
    size_t n = 0;
    while (n < 4096) {
        s = s * 6364136223846793005ULL + 1442695040888963407ULL;
        size_t run = (size_t)((s >> 33) % 23U) + 1U;
        uint8_t b = (uint8_t)(s >> 56);
        for (size_t k = 0; k < run && n < 4096; ++k) {
            buf[n] = b;
            ++n;
        }
    }
    size_t elen = rle_encode(buf[0..4096], enc[0..8192]);
    size_t dlen = rle_decode(enc[0..elen], dec[0..4096]);
    uint64_t digest = crc32_slice(buf[0..4096]);
    digest = digest * 31U + crc32_slice(enc[0..elen]);
    digest = digest * 31U + elen;
    if (dlen != 4096 || sc_memcmp(buf, dec, 4096) != 0) {
        digest ^= 0xDEADU;
    }

    uint8_t vb[2560] = {};
    uint64_t vals[256] = {};
    size_t o = 0;
    for (size_t i = 0; i < 256; ++i) {
        s = s * 6364136223846793005ULL + 1442695040888963407ULL;
        uint64_t v = s >> (s & 63U);
        if ((i & 7U) == 0) {
            v |= 0x8000000000000000ULL;
        }
        vals[i] = v;
        o = varint_put(vb[0..2560], o, v);
    }
    size_t p = 0;
    double fsum = 0.0;
    for (size_t i = 0; i < 256; ++i) {
        size_t end = 0;
        uint64_t v = varint_get(vb[0..o], p, &end);
        p = end;
        if (v != vals[i]) {
            digest ^= 0xBEEF0000U + i;
        }
        double d = (double)v;
        uint64_t back = (uint64_t)(d * 0.5);
        fsum += d * 1.0e-18;
        digest = sc_rotl64(digest, 5) ^ back;
    }
    digest += (uint64_t)fsum + o;
    return digest;
}
