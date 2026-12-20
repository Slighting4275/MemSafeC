#include <stdio.h>

/* Coefficients for the index, prefix and placement consequences. */
int main(void) {
    static const unsigned char witness[] = {
        1,1, 1,1, 1,1, 1,1, 1,1, 1,1, 1,1, 1,1, 1,1,
        /* A free query is outside the updated slot or equal to it. */
        0,1,
        /* Old/old, old/new, new/old, new/new image-equality relations. */
        2,0,0,1
    };
    return fwrite(witness, 1, sizeof witness, stdout) == sizeof witness &&
        fflush(stdout) == 0 ? 0 : 1;
}
