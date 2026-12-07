/* M5d stress: FFI workload. Calls the C side (ffi_impl.c via ffi_decls.sc, or
 * ffi_stub.sc) and checks native conversions against C's. */
#include <stdint.h>
#include <stddef.h>

uint64_t stress_ffi(uint64_t seed) {
    uint64_t s = seed;
    uint64_t digest = 0;
    uint64_t conv_mismatch = 0;
    struct Particle p = { .id = seed, .x = 1.5, .y = 2.25, .vx = -3.0, .vy = 8.0, .mass = 5, .hits = 1 };
    for (int i = 0; i < 300; ++i) {
        s = s * 6364136223846793005ULL + 1442695040888963407ULL;
        digest = c_mix64(digest, s);
        p = c_particle_scale(p, (int32_t)(s >> 61) - 3);
        if (p.x > 1.0e12 || p.x < -1.0e12) {
            p.x = 1.0;
        }
        if (p.y > 1.0e12 || p.y < -1.0e12) {
            p.y = 1.0;
        }
        digest ^= p.id + (uint64_t)(int64_t)p.mass + p.hits;

        struct PacketHdr h = {};
        h.version = (uint32_t)(s & 7U);
        h.kind = (uint32_t)((s >> 3) & 31U);
        h.flags = (uint32_t)((s >> 8) & 255U);
        h.length = (uint32_t)((s >> 16) & 65535U);
        h.delta = (int32_t)((int64_t)((s >> 32) & 4095U) - 2048);
        h.seq = (uint32_t)((s >> 44) & 1048575U);
        h.stamp = s;
        h.check = s >> 40;
        digest = sc_rotl64(digest, 9) ^ c_hdr_pack(h);

        uint64_t big = s | ((uint64_t)i << 63);
        double mine = (double)big;
        double theirs = c_u64_to_f64(big);
        if (sc_bit_cast(uint64_t, mine) != sc_bit_cast(uint64_t, theirs)) {
            ++conv_mismatch;
        }
        if (mine < 18446744073709551616.0) {
            if ((uint64_t)mine != c_f64_to_u64(mine)) {
                ++conv_mismatch;
            }
        }
        digest += sc_bit_cast(uint64_t, theirs);
    }
    digest ^= (uint64_t)(int64_t)(p.x * 16.0) ^ (uint64_t)(int64_t)(p.vy * 16.0);
    return digest ^ (conv_mismatch << 48);
}
