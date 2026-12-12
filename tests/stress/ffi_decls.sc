/* M5d stress: declarations for the C side of the FFI workload. */
#include <stdint.h>
#include <stddef.h>

extern uint64_t c_mix64(uint64_t a, uint64_t b);
extern struct Particle c_particle_scale(struct Particle p, int32_t k);
extern uint64_t c_hdr_pack(struct PacketHdr h);
extern double c_u64_to_f64(uint64_t v);
extern uint64_t c_f64_to_u64(double d);
