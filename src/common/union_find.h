#ifndef SC_COMMON_UNION_FIND_H
#define SC_COMMON_UNION_FIND_H

#include <stdint.h>

typedef struct ScUnionFind {
    uint32_t *parent;
    uint8_t *rank;
    uint32_t count;
    uint32_t cap;
} ScUnionFind;

void sc_uf_init(ScUnionFind *uf, uint32_t initial_cap);
void sc_uf_destroy(ScUnionFind *uf);
void sc_uf_reset(ScUnionFind *uf);

[[nodiscard]] uint32_t sc_uf_make_set(ScUnionFind *uf);
[[nodiscard]] uint32_t sc_uf_find(ScUnionFind *uf, uint32_t x);
uint32_t sc_uf_unite(ScUnionFind *uf, uint32_t a, uint32_t b);
[[nodiscard]] bool sc_uf_connected(ScUnionFind *uf, uint32_t a, uint32_t b);

#endif /* SC_COMMON_UNION_FIND_H */
