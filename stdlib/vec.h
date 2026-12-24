#ifndef SC_STDLIB_VEC_H
#define SC_STDLIB_VEC_H

#include "safec23.h"
#include <stdckdint.h>
#include <stddef.h>
#include <stdlib.h>

#define SC_DEFINE_VEC(Name, T)                                                      \
    typedef struct Name {                                                           \
        T *ptr;                                                                     \
        size_t len;                                                                 \
        size_t cap;                                                                 \
    } Name;                                                                         \
    static inline void Name##_check(const Name *v) {                                \
        if (v == nullptr || v->len > v->cap || (v->ptr == nullptr && v->cap != 0))  \
            SC_TRAP();                                                              \
    }                                                                               \
    static inline void Name##_push(Name *v, T val) {                                \
        Name##_check(v);                                                            \
        if (v->len == v->cap) {                                                     \
            size_t nc = v->cap == 0 ? 8u : 0u;                                      \
            if (nc == 0u && (ckd_mul(&nc, v->cap, (size_t)2) || nc <= v->cap))      \
                SC_TRAP();                                                          \
            size_t bytes = 0;                                                       \
            if (ckd_mul(&bytes, nc, sizeof(T)) || bytes == 0) SC_TRAP();            \
            T *np = (T *)realloc(v->ptr, bytes);                                    \
            if (np == nullptr) SC_TRAP();                                           \
            v->ptr = np;                                                            \
            v->cap = nc;                                                            \
        }                                                                           \
        v->ptr[v->len++] = val;                                                     \
    }                                                                               \
    static inline T Name##_get(const Name *v, size_t idx) {                         \
        Name##_check(v);                                                            \
        if (idx >= v->len) SC_TRAP();                                               \
        return v->ptr[idx];                                                         \
    }                                                                               \
    static inline void Name##_set(Name *v, size_t idx, T val) {                     \
        Name##_check(v);                                                            \
        if (idx >= v->len) SC_TRAP();                                               \
        v->ptr[idx] = val;                                                          \
    }                                                                               \
    static inline T Name##_pop(Name *v) {                                           \
        Name##_check(v);                                                            \
        if (v->len == 0) SC_TRAP();                                                 \
        return v->ptr[--v->len];                                                    \
    }                                                                               \
    static inline void Name##_free(Name *v) {                                       \
        Name##_check(v);                                                            \
        free(v->ptr);                                                               \
        v->ptr = nullptr;                                                           \
        v->len = 0;                                                                 \
        v->cap = 0;                                                                 \
    }

#endif /* SC_STDLIB_VEC_H */
