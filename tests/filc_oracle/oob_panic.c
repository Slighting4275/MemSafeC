#include <stdlib.h>

int main(void) {
    volatile char *buf = malloc(16);
    if (buf == nullptr) {
        return 1;
    }
    /* Intentional out-of-bounds write: must trigger Fil-C safety error / SIGTRAP. */
    buf[16] = 0x41;
    return 0;
}
