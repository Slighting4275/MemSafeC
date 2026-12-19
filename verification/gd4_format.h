#pragma once
#include "gd3_format.h"
typedef struct {
    Word name, block, yes, no, op, site, left, right, result, statements;
    Word must, may;
} Origin;
typedef struct {
    Word version;
    Origin origin[FUNCTIONS+2];
    Subject loop,mixed;
} Proof;

typedef struct {
    Word activation,visit,site,x,y,successor,after,live,loans,drops;
} Step;
