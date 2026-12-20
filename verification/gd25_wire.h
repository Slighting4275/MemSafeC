#ifndef GD25_WIRE_H
#define GD25_WIRE_H
/* Little-endian integers, no host pointers. Names denote allocation events
   within the free activation, never numeric addresses. */
typedef unsigned char U25;
typedef struct {
    U25 key, destination, owner, entries, buckets, query, extent, count;
    U25 edge, digest[8], slot[2], offset[2], end[2], id, stores[5], failure;
} Call25;
typedef struct {
    U25 owner, entries, buckets, chunk, count, used[2], binding[3];
} Boundary25;
typedef struct {
    Call25 call[3];
    Boundary25 exit;
} Order25;
typedef struct {
    U25 input[32], init[4], file[8], copies[4], line[3], single[4], rank[4];
    Order25 order[6];
} Prefix25;
typedef struct {
    Boundary25 entry;
    Call25 builtin[2];
} Suffix25;
typedef struct {
    U25 input[32], left[32];
    Suffix25 order[6];
    U25 step[2][3][4], retain[4], read[10], retire[5], exits[4], gaps, promote;
} Lifetime25;
_Static_assert(sizeof(Call25)==30 && sizeof(Boundary25)==10);
#endif
