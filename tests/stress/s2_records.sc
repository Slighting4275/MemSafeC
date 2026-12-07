/* M5d stress: 48-byte structs by value, and bitfield packet headers. */
#include <stdint.h>
#include <stddef.h>

static struct Particle particle_step(struct Particle p, double dt) {
    p.x += p.vx * dt;
    p.y += p.vy * dt;
    if (p.x < 0.0 || p.x > 1000.0) {
        p.vx = -p.vx;
        p.hits += 1U;
    }
    if (p.y < 0.0 || p.y > 1000.0) {
        p.vy = -p.vy;
        p.hits += 1U;
    }
    p.mass = p.mass + (int32_t)(p.hits & 3U) - 1;
    return p;
}

static struct Particle particle_merge(struct Particle a, struct Particle b) {
    struct Particle m = a;
    m.id = a.id ^ sc_rotl64(b.id, 17);
    m.x = (a.x + b.x) * 0.5;
    m.y = (a.y + b.y) * 0.5;
    m.vx = a.vx - b.vx;
    m.vy = a.vy + b.vy;
    m.mass = a.mass - b.mass;
    m.hits = a.hits + b.hits;
    return m;
}

static uint64_t particle_digest(struct Particle p) {
    uint64_t h = p.id;
    h = h * 1099511628211ULL ^ (uint64_t)(int64_t)(p.x * 1000.0);
    h = h * 1099511628211ULL ^ (uint64_t)(int64_t)(p.y * 1000.0);
    h = h * 1099511628211ULL ^ (uint64_t)(int64_t)p.mass;
    h = h * 1099511628211ULL ^ p.hits;
    return h;
}

static struct PacketHdr hdr_make(uint64_t s) {
    struct PacketHdr h = {};
    h.version = (uint32_t)(s & 7U);
    h.kind = (uint32_t)((s >> 3) & 31U);
    h.flags = (uint32_t)((s >> 8) & 255U);
    h.length = (uint32_t)((s >> 16) & 65535U);
    h.delta = (int32_t)((int64_t)((s >> 32) & 4095U) - 2048);
    h.seq = (uint32_t)((s >> 44) & 1048575U);
    h.stamp = s * 2654435761ULL;
    h.check = 0;
    return h;
}

static uint64_t hdr_sum(struct PacketHdr h) {
    uint64_t v = h.version;
    v = v * 33U + h.kind;
    v = v * 33U + h.flags;
    v = v * 33U + h.length;
    v = v * 33U + (uint64_t)(int64_t)h.delta;
    v = v * 33U + h.seq;
    v = v * 33U + h.stamp;
    return v;
}

uint64_t stress_records(uint64_t seed) {
    struct Particle ps[64] = {};
    uint64_t s = seed;
    for (size_t i = 0; i < 64; ++i) {
        s = s * 6364136223846793005ULL + 1442695040888963407ULL;
        ps[i].id = s;
        ps[i].x = (double)(s >> 54);
        ps[i].y = (double)((s >> 44) & 1023U);
        ps[i].vx = (double)((int64_t)((s >> 20) & 255U) - 128) * 0.25;
        ps[i].vy = (double)((int64_t)((s >> 12) & 255U) - 128) * 0.25;
        ps[i].mass = (int32_t)(s & 1023U);
        ps[i].hits = 0;
    }
    for (int step = 0; step < 200; ++step) {
        for (size_t i = 0; i < 64; ++i) {
            ps[i] = particle_step(ps[i], 0.5);
        }
    }
    struct Particle acc = ps[0];
    for (size_t i = 1; i < 64; ++i) {
        acc = particle_merge(acc, ps[i]);
    }
    uint64_t digest = particle_digest(acc);

    for (size_t i = 0; i < 512; ++i) {
        s = s * 6364136223846793005ULL + 1442695040888963407ULL;
        struct PacketHdr h = hdr_make(s);
        h.check = hdr_sum(h) & 0xFFFFFFU;
        h.flags ^= 0x5AU;
        h.delta = h.delta + 1;
        h.length += 1U;
        digest = sc_rotl64(digest, 7) ^ hdr_sum(h) ^ h.check;
    }
    return digest;
}
