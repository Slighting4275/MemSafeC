#ifndef GD25_SUBJECT_H
#define GD25_SUBJECT_H
#include <stddef.h>
typedef struct {
    char spelling[5][32];
    size_t length[5];
    unsigned request, arena, macro_cap, guard, use[10];
} Subject25;
void decode25(Subject25 *);
#endif
