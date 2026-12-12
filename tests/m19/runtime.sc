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
    if (sc_write_stderr("runtime-probe", 13) != -1) return 6;
    int result = 0;
    arena Scratch {
        uint8_t *byte = arena_alloc(Scratch, uint8_t);
        *byte = 42;
        result = *byte;
    }
    if (sc_close_fd(fd) != -1) return 5;
    return result;
}
