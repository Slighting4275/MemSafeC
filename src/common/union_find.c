#include "common/union_find.h"

#include <stdio.h>
#include <stdlib.h>

static void sc_uf_oom(void) {
    fputs("safec23: fatal: out of memory in union-find\n", stderr);
    abort();
}

void sc_uf_init(ScUnionFind *uf, uint32_t initial_cap) {
    uint32_t cap = initial_cap >= 16 ? initial_cap : 16;
    uf->parent = malloc(cap * sizeof(uint32_t));
    uf->rank = malloc(cap * sizeof(uint8_t));
    if (uf->parent == nullptr || uf->rank == nullptr) {
        sc_uf_oom();
    }
    uf->count = 0;
    uf->cap = cap;
}

void sc_uf_destroy(ScUnionFind *uf) {
    free(uf->parent);
    free(uf->rank);
    uf->parent = nullptr;
    uf->rank = nullptr;
    uf->count = 0;
    uf->cap = 0;
}

void sc_uf_reset(ScUnionFind *uf) {
    uf->count = 0;
}

uint32_t sc_uf_make_set(ScUnionFind *uf) {
    if (uf->count >= uf->cap) {
        uint32_t new_cap = uf->cap * 2;
        uint32_t *np = realloc(uf->parent, new_cap * sizeof(uint32_t));
        uint8_t *nr = realloc(uf->rank, new_cap * sizeof(uint8_t));
        if (np == nullptr || nr == nullptr) {
            sc_uf_oom();
        }
        uf->parent = np;
        uf->rank = nr;
        uf->cap = new_cap;
    }
    uint32_t id = uf->count++;
    uf->parent[id] = id;
    uf->rank[id] = 0;
    return id;
}

uint32_t sc_uf_find(ScUnionFind *uf, uint32_t x) {
    while (uf->parent[x] != x) {
        uf->parent[x] = uf->parent[uf->parent[x]];
        x = uf->parent[x];
    }
    return x;
}

uint32_t sc_uf_unite(ScUnionFind *uf, uint32_t a, uint32_t b) {
    uint32_t ra = sc_uf_find(uf, a);
    uint32_t rb = sc_uf_find(uf, b);
    if (ra == rb) {
        return ra;
    }
    if (uf->rank[ra] < uf->rank[rb]) {
        uf->parent[ra] = rb;
        return rb;
    }
    uf->parent[rb] = ra;
    if (uf->rank[ra] == uf->rank[rb]) {
        uf->rank[ra]++;
    }
    return ra;
}

bool sc_uf_connected(ScUnionFind *uf, uint32_t a, uint32_t b) {
    return sc_uf_find(uf, a) == sc_uf_find(uf, b);
}
