#include <stdint.h>

int main(void) {
    uint8_t msg[3] = {
#embed "embed_data.bin"
    };
    int res = 1;
    if (msg[0] == 72 && msg[1] == 105 && msg[2] == 33) {
        res = 0;
        goto cleanup;
    }
    res = 2;
cleanup:
    return res;
}
