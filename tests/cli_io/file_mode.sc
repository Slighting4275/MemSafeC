#include <stdint.h>

int main(int argc, char **argv) {
    if (argc != 2) return 1;
    const char *path = argv[1];
    uint8_t byte[1] = { 'X' };
    int fd = sc_open_write(path);
    if (fd < 0 || sc_read_fd(fd, byte, 1) >= 0) return 2;
    if (sc_write_fd(fd, byte, 1) != 1 || sc_close_fd(fd) != 0) return 3;
    fd = sc_open_read(path);
    if (fd < 0 || sc_write_fd(fd, byte, 1) >= 0) return 4;
    if (sc_read_fd(fd, byte, 1) != 1 || sc_read_fd(fd, byte, 1) != 0) return 5;
    return sc_close_fd(fd) == 0 ? 0 : 6;
}
