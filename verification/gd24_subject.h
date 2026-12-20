#ifndef GD24_SUBJECT_H
#define GD24_SUBJECT_H
#include "gd24_wire.h"
typedef struct {
    unsigned load, scale, step, double_b, double_e;
    unsigned keys[3], fmt_capacity;
} Subject24;
bool history24(Subject24 *subject,const Octet *history,size_t n);
#endif
