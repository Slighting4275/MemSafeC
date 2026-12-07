/* M5d stress: a Safe C stand-in for ffi_impl.c with the same semantics, for
 * targets where a foreign object cannot be linked (Mach-O: --link-obj reads
 * ELF64 and COFF only). The suite cross-checks it against the C side. */
#include <stdint.h>
#include <stddef.h>

uint64_t c_mix64(uint64_t a, uint64_t b) {
    uint64_t h = a ^ (b * 0x9E3779B97F4A7C15ULL);
    h ^= h >> 31;
    h *= 0xBF58476D1CE4E5B9ULL;
    return h ^ (h >> 29);
}

struct Particle c_particle_scale(struct Particle p, int32_t k) {
    p.id = c_mix64(p.id, (uint64_t)(int64_t)k);
    p.x *= (double)k;
    p.y -= (double)k;
    p.vx = -p.vx;
    p.vy *= 0.5;
    p.mass = (int32_t)((uint32_t)p.mass * (uint32_t)k - 7U);
    p.hits += (uint32_t)k;
    return p;
}

uint64_t c_hdr_pack(struct PacketHdr h) {
    uint64_t v = h.version;
    v = v * 33U + h.kind;
    v = v * 33U + h.flags;
    v = v * 33U + h.length;
    v = v * 33U + (uint64_t)(int64_t)h.delta;
    v = v * 33U + h.seq;
    v = v * 33U + h.stamp;
    v = v * 33U + h.check;
    return v;
}

double c_u64_to_f64(uint64_t v) {
    return (double)v;
}

uint64_t c_f64_to_u64(double d) {
    return (uint64_t)d;
}
