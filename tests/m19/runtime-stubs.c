/* Darwin-shaped stand-ins used to exercise the linked machine code on Linux.
 * These checks deliberately return POSIX -1 instead of Linux -errno. */
_Noreturn void stub_failure(void);

static void require(_Bool ok) {
    if (!ok) stub_failure();
}

int open_args(const char *path, int flags, int mode) {
    require(path && path[0] == 'r' && path[12] == 'e' && path[13] == 0);
    require(mode == 0644 && (flags == 0 || flags == 0x601));
    return flags ? -1 : 73;
}

long stub_read(int fd, void *data, unsigned long length) {
    require(fd == 73 && data && length == 4);
    return -1;
}

long stub_write(int fd, const void *data, unsigned long length) {
    require(data && ((fd == 73 && length == 4) || (fd == 2 && length == 13)));
    return -1;
}

static unsigned char mapped[65536] __attribute__((section(".m19_stub_data"), aligned(16)));
static unsigned char unmapped __attribute__((section(".m19_stub_data")));

int stub_close(int fd) {
    require(fd == 73 && unmapped == 1);
    return -1;
}

void *stub_mmap(void *hint, unsigned long length, int protection, int flags, int fd, long offset) {
    require(!hint && length == sizeof mapped && protection == 3 && flags == 0x1002 && fd == -1 && offset == 0);
    return M19_MAP_FAILED ? (void *)-1L : mapped;
}

int stub_munmap(void *base, unsigned long length) {
    require(base == mapped && length == sizeof mapped && unmapped == 0);
    unmapped = 1;
    return -1;
}
