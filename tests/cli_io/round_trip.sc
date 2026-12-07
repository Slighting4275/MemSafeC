#include <stdint.h>

int main(int argc, char **argv) {
    if (argc != 3) return 1;
    const char *_Nullable path = argv[1];
    if (path == nullptr) return 1;
    int output = sc_open_write(path);
    if (output < 0) return 2;
    uint8_t bytes[1] = { 'X' };
    if (sc_write_fd(output, bytes, sizeof(bytes)) != 1 || sc_close_fd(output) != 0) return 3;

    int input = sc_open_read(argv[1]);
    if (input < 0) return 4;
    uint8_t got[1] = {};
    if (sc_read_fd(input, got, sizeof(got)) != 1 || got[0] != 'X') return 5;
    if (sc_read_fd(input, got, sizeof(got)) != 0 || sc_close_fd(input) != 0) return 6;
    if (sc_close_fd(input) >= 0 || sc_read_fd(input, got, sizeof(got)) >= 0 ||
        sc_write_fd(input, bytes, sizeof(bytes)) >= 0) return 7;
    if (sc_open_read(argv[2]) >= 0) return 8;
    sc_print("read X\n");
    return 0;
}
