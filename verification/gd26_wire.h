#ifndef GD26_WIRE_H
#define GD26_WIRE_H
#include "gd25_wire.h"
/* Free induction variables are not serialized machine pointers. */
typedef struct {
    U25 width, first, last_power, scale, old_epoch, next_epoch, retain[4], stop[3];
} Vector26;
typedef struct {
    U25 rule, minimum, look, append, diagnostic, query, offset, successor;
} Edge26;
enum {
    Space26, Newline26, Splice26, Line26, Block26, BrokenBlock26,
    Name26, Integer26, Overflow26, Float26, Tick26, Character26, BrokenChar26,
    String26, BrokenString26, Single26, Double26, Triple26, Unexpected26, Eof26, Cases26
};
typedef struct {
    U25 prefix[32], life[32], fields[6][5], owner, old_symbols[4];
    Vector26 raw, pp;
    Edge26 path[Cases26];
    U25 loop[13], rank[3], branches[2], probe[3], retained[2][3], writes[7],
        temporary[4], line[3], cursor[2], eof, claim;
} Lexer26;
typedef struct {
    U25 lexer[32], fields[6][5], file[3], recursive[4], arg[4], expand[4],
        angle[3], failure[5], release[7], claims[4];
} Route26;
#endif
