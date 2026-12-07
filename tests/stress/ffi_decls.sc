/* M5d stress: reviewed contracts for the C side of the FFI workload. */
#include <stdint.h>
#include <stddef.h>

[[sc::ffi_contract("reviewed: pure, no pointers, total on all inputs")]]
extern uint64_t c_mix64(uint64_t a, uint64_t b);
[[sc::ffi_contract("reviewed: 48-byte struct by value both ways, no pointers")]]
extern struct Particle c_particle_scale(struct Particle p, int32_t k);
[[sc::ffi_contract("reviewed: bitfield struct by value, read-only")]]
extern uint64_t c_hdr_pack(struct PacketHdr h);
[[sc::ffi_contract("reviewed: C reference for (double)uint64_t")]]
extern double c_u64_to_f64(uint64_t v);
[[sc::ffi_contract("reviewed: C reference for (uint64_t)double, called with 0 <= d < 2^64 only")]]
extern uint64_t c_f64_to_u64(double d);
