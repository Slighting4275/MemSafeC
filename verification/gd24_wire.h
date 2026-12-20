#ifndef GD24_WIRE_H
#define GD24_WIRE_H
/* Wire format only. No semantic decision shared with the producer. All
 * entries are individual octets, counts in split[] are little endian. */
typedef unsigned char Octet;
enum { Domains=25, Variables=14, Sites=40 };
typedef struct {
    Octet inputs[3][32]; /* manifest, history, component */
    Octet guard, split[Domains][4], induction[6], frame[6];
    Octet actual[Variables], formal[Variables], exits[4];
} Edge24;
typedef struct {
    Octet input[2][32]; /* individual edge certificates */
    Octet outcomes[32][2], continuation[2][3][5];
    Octet fresh[4], files[8], permutations[6][3];
    Octet callers[Sites], edges, classes[2];
    Octet spell[3][3][4], extent[4], decimal[3], origin[8], ranges[6], effects[6];
} Join24;
_Static_assert(sizeof(Edge24)==96+1+4*Domains+12+2*Variables+4);
_Static_assert(sizeof(Join24)==64+64+30+4+8+18+Sites+3+36+4+3+8+12);
#endif
