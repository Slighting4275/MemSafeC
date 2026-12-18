#include "translation_x86.h"

#include <stdio.h>

int main(int argc, char **argv) {
    if (argc != 2) return TV_INVALID;
    TvStatus result = tv_x86_arena_image(argv[1]);
    if (result == TV_UNSUPPORTED) puts("UNSUPPORTED linked arena instruction");
    if (result == TV_INVALID) fputs("REJECT linked arena behavior\n",stderr);
    return result;
}
