#include <stddef.h>
#include <stdint.h>

int main(void) {
    uint8_t bytes[4] = {};
    int fd = sc_open_write("runtime-probe");
    if (fd != -1) return 1;
    fd = sc_open_read("runtime-probe");
    if (fd < 0) return 2;
    if (sc_read_fd(fd, bytes, sizeof(bytes)) != -1) return 3;
    if (sc_write_fd(fd, bytes, sizeof(bytes)) != -1) return 4;
    if (sc_close_fd(fd) != -1) return 5;
    if (sc_write_stderr("runtime-probe", 13) != -1) return 6;
    __unsafe {
        uint8_t *pages = sc_alloc_pages(4096);
        if (pages != nullptr) return sc_free_pages(pages, 4096) == -1 ? 42 : 7;
    }
    return 43;
}
