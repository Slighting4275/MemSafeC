int main(int argc, char **argv) {
    if (argc != 2) return 1;
    const char *argument = argv[1];
    const char *path = argument;
    int fd = sc_open_read(path);
    if (fd < 0) return 2;
    return sc_close_fd(fd) == 0 ? 0 : 3;
}
