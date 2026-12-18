/* GD3/1 little-endian uint64_t records. No host pointers, proof flags,
 * implicit memory ownership or pointer-sized integers in the image. */
#pragma once
#include <stdint.h>
enum { FUNCTIONS=12, BLOCKS=8, OPS=24, REGS=64 };
typedef uint64_t Word;
typedef struct { Word op,dst,a,b,imm,bytes,uns,trap; } Ins;
typedef struct { Word n,kind,cond,t,f,ret; Ins code[OPS]; } Block;
typedef struct { Word count,regs; Block bb[BLOCKS]; } Program;
typedef struct {
    Word name,op,x,y,params[2],positions[2],operands[2],values[2],returns[2],literals[2];
    Word count;
    Block mir[BLOCKS];
    Program native[2];
} Subject;
typedef struct { Word version; Subject fn[FUNCTIONS]; } Image;
