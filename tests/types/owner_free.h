/*
 * Shows every free in the C generated from owners.sc. safec23.h maps
 * SC_FREE_SIZED to free_sized only on glibc 2.43 or later and to free
 * otherwise, so the macro is replaced instead of either function. This file is
 * included ahead of the generated code and sets the same feature macro first.
 */
#ifndef TESTS_TYPES_OWNER_FREE_H
#define TESTS_TYPES_OWNER_FREE_H

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "safec23.h"

/* Defined in owners.c. */
void owner_free(void *p, size_t size);

#undef SC_FREE_SIZED
#define SC_FREE_SIZED(ptr, sz) owner_free((ptr), (sz))

#endif
