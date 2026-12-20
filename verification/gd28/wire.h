#ifndef GD28_WIRE
#define GD28_WIRE
#include "gd27_wire.h"
/* All fields octets. No addresses, integer padding or host byte order. */
typedef struct {
    U25 parent[32],fields[6][5];
    U25 emitted[256][4]; /* decoded byte, quoted width, first, last */
    U25 gap[16][2];     /* prepend, pending after */
    U25 decimal[2][7];
    U25 paste[2][2];    /* operand, displacement term */
    U25 scan[6];        /* file, cursor, sentinel, span owner, query, escape */
    U25 append[5];      /* one per proposed child path */
    U25 rank[4],exits[6],classes[3];
} Witness28;
#endif
