#include <stdint.h>

int main(void) {
    arena Pages {
        uint8_t *byte = arena_alloc(Pages, uint8_t);
        *byte = 42;
        int value = *byte;
        arena free Pages;
        return value;
    }
}
