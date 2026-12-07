/* M5d stress driver: each workload prints a per-round digest. */
#include <stdint.h>
#include <stddef.h>

static void report(uint64_t round, uint64_t v) {
    sc_print(" ");
    sc_print_u64(round);
    sc_print(" ");
    sc_print_hex64(v);
    sc_print("\n");
}

int main(void) {
    uint64_t total = 0;
    for (uint64_t r = 1; r <= 4; ++r) {
        uint64_t c = stress_codec(r);
        sc_print("codec");
        report(r, c);
        uint64_t p = stress_records(r);
        sc_print("records");
        report(r, p);
        uint64_t t = stress_arena(r);
        sc_print("arena");
        report(r, t);
        uint64_t v = stress_vm(r);
        sc_print("vm");
        report(r, v);
        uint64_t f = stress_ffi(r);
        sc_print("ffi");
        report(r, f);
        total = sc_rotl64(total, 13) ^ c ^ p ^ t ^ v ^ f;
    }
    sc_print("total");
    report(0, total);
    return 0;
}
