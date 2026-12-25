/* The C API of sha256.h over the Safe C23 implementation in sha256.sc. */

#include "backend/sha256.h"
#include "sha256_sc.h" /* Generated from sha256.sc by the bootstrap. */

void sc_sha256(const uint8_t *data, size_t len, uint8_t out[32]) {
    sc_sha256_core_digest((sc_slice_c_uint8_t){ .ptr = data, .len = len }, (sc_slice_uint8_t){ .ptr = out, .len = 32 });
}
