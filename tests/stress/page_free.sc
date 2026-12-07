#include <stdint.h>

int main(void) {
    __unsafe {
        uint8_t *p = sc_alloc_pages(8192);
        if (p == nullptr) return 2;
        *p = 42;
        int value = (int)*p;
        if (sc_free_pages(p, 8192) != 0) return 1;
        return value;
    }
}
