#ifndef SC_BACKEND_SHA256_H
#define SC_BACKEND_SHA256_H

#include <stddef.h>
#include <stdint.h>

void sc_sha256(const uint8_t *data, size_t len, uint8_t out[32]);

#endif /* SC_BACKEND_SHA256_H */
