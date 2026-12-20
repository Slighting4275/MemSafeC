#ifndef GD27_WIRE_H
#define GD27_WIRE_H
#include "gd26_wire.h"
typedef struct {
    U25 hit,entered,returned,ok,marked,resume,leave;
} Return27;
typedef struct {
    U25 predecessor[32],fields[6][5];
    /* Borrowed raw, output, other cache, definition, active stack,
       replacement, hide chain, older strings. */
    U25 roots[8],current[8],disposal[6];
    Return27 path[5];
    U25 charge,pop,interior,width,retained[2][3],buckets[2],symbols[4];
    U25 directives[14],delta[14],limits[2],release[7],claims[5];
} Proof27;
#endif
