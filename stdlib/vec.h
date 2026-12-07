#ifndef SC_STDLIB_VEC_H
#define SC_STDLIB_VEC_H

#include "safec23.h"
#include <stdckdint.h>
#include <stddef.h>
#include <stdlib.h>

#define SC_DEFINE_VEC(Name, T)                                        \
    typedef struct Name {                                             \
        T *ptr;                                                       \
        size_t len;                                                   \
        size_t cap;                                                   \
    } Name;                                                           \
    static inline void Name##_push(Name *v, T val) {                  \
        if (v->len >= v->cap) {                                       \
            size_t nc = v->cap == 0 ? 8 : 0;                          \
            if (nc == 0 && ckd_mul(&nc, v->cap, (size_t)2)) SC_TRAP();\
            size_t bytes = 0;                                         \
            if (ckd_mul(&bytes, nc, sizeof(T))) SC_TRAP();            \
            T *np = realloc(v->ptr, bytes);                           \
            if (np == nullptr) SC_TRAP();                             \
            v->ptr = np;                                              \
            v->cap = nc;                                              \
        }                                                             \
        v->ptr[v->len++] = val;                                       \
    }                                                                 \
    static inline void Name##_free(Name *v) {                         \
        free(v->ptr);                                                 \
        v->ptr = nullptr;                                             \
        v->len = 0;                                                   \
        v->cap = 0;                                                   \
    }

#endif /* SC_STDLIB_VEC_H */
