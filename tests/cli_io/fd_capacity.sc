int main(int argc, char **argv) {
    if (argc != 4) return 1;
    const char *source = argv[1];
    const char *target = argv[2];
    int descriptors[32] = {};
    for (unsigned i = 0; i < 32; ++i) {
        descriptors[i] = sc_open_read(source);
        if (descriptors[i] < 0) return 2;
    }
    if (sc_open_write(target) != -1 || sc_close_fd(descriptors[0]) != 0) return 3;
    if (sc_open_read(argv[3]) != -1) return 4;
    descriptors[0] = sc_open_read(source);
    if (descriptors[0] < 0) return 5;
    for (unsigned i = 0; i < 32; ++i) {
        if (sc_close_fd(descriptors[i]) != 0) return 6;
    }
    return 0;
}
