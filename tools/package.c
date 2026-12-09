#define _XOPEN_SOURCE 700

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "backend/sha256.h"

static char workspace[PATH_MAX];
static volatile sig_atomic_t interrupted, child;

static void interrupt_package(int signal_number) {
    interrupted = signal_number;
    if (child > 0) (void)kill((pid_t)child, signal_number);
}

static void remove_tree(const char *path) {
    struct stat info;
    if (lstat(path, &info) != 0) return;
    if (!S_ISDIR(info.st_mode)) {
        (void)unlink(path);
        return;
    }
    DIR *dir = opendir(path);
    if (dir == nullptr) return;
    for (struct dirent *e; (e = readdir(dir)) != nullptr;) {
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
        char entry[PATH_MAX];
        int size = snprintf(entry, sizeof entry, "%s/%s", path, e->d_name);
        if (size >= 0 && (size_t)size < sizeof entry) remove_tree(entry);
    }
    (void)closedir(dir);
    (void)rmdir(path);
}

static void clean_workspace(void) {
    if (workspace[0] != '\0') remove_tree(workspace);
}

[[noreturn]] static void fail(const char *message) {
    fprintf(stderr, "dist: %s\n", message);
    exit(interrupted ? 128 + interrupted : 1);
}

static void join(char out[PATH_MAX], const char *directory, const char *name) {
    int len = snprintf(out, PATH_MAX, "%s/%s", directory, name);
    if (len < 0 || len >= PATH_MAX) fail("package path is too long");
}

static void create_directory(const char *name) {
    if (mkdir(name, 0755) != 0) {
        struct stat st;
        if (errno != EEXIST || stat(name, &st) != 0 || !S_ISDIR(st.st_mode)) fail("cannot create package directory");
    }
}

static void make_directories(const char *name) {
    char path[PATH_MAX];
    size_t size = strlen(name);
    if (size == 0 || size >= sizeof path) fail("invalid package directory");
    memcpy(path, name, size + 1);
    for (size_t i = 1; i < size; ++i) {
        if (path[i] != '/') continue;
        path[i] = '\0';
        create_directory(path);
        path[i] = '/';
    }
    create_directory(path);
}

static void run(const char *const argv[], int output) {
    if (interrupted) fail("interrupted");
    pid_t pid = fork();
    if (pid < 0) fail("cannot start packaging command");
    if (pid == 0) {
        (void)signal(SIGHUP, SIG_DFL);
        (void)signal(SIGINT, SIG_DFL);
        (void)signal(SIGTERM, SIG_DFL);
        if (output >= 0 && dup2(output, STDOUT_FILENO) < 0) _exit(126);
        if (output > STDERR_FILENO) close(output);
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
    child = (sig_atomic_t)pid;
    if (interrupted) (void)kill(pid, interrupted);
    int status;
    pid_t got;
    do got = waitpid(pid, &status, 0); while (got < 0 && errno == EINTR);
    child = 0;
    if (interrupted || got != pid || !WIFEXITED(status) || WEXITSTATUS(status) != 0) fail(argv[0]);
}

static void write_command(const char *path, const char *const argv[]) {
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0666);
    if (fd < 0) fail("cannot create temporary archive");
    run(argv, fd);
    if (close(fd) != 0) fail("cannot close temporary archive");
}

static void capture(char *out, size_t size, const char *const argv[]) {
    FILE *file = tmpfile();
    if (file == nullptr) fail("cannot create metadata buffer");
    run(argv, fileno(file));
    if (fseek(file, 0, SEEK_SET) != 0 || fgets(out, (int)size, file) == nullptr) fail("missing package metadata");
    size_t len = strlen(out);
    if (len == 0 || out[len - 1] != '\n' || fgetc(file) != EOF || fclose(file) != 0)
        fail("invalid package metadata");
    out[len - 1] = '\0';
}

static size_t hash_file(const char *path, char hex[65]) {
    FILE *file = fopen(path, "rb");
    if (file == nullptr || fseek(file, 0, SEEK_END) != 0) fail("cannot read canonical archive");
    long size = ftell(file);
    if (size <= 0 || fseek(file, 0, SEEK_SET) != 0) fail("cannot read canonical archive");
    uint8_t *data = malloc((size_t)size);
    if (data == nullptr) fail("cannot buffer canonical archive");
    if (fread(data, 1, (size_t)size, file) != (size_t)size || fclose(file) != 0) fail("cannot read canonical archive");
    uint8_t sum[32];
    sc_sha256(data, (size_t)size, sum);
    free(data);
    for (size_t i = 0; i < sizeof sum; ++i) snprintf(hex + 2 * i, 3, "%02x", sum[i]);
    return (size_t)size;
}

[[gnu::format(printf, 2, 3)]] static void write_text(const char *path, const char *format, ...) {
    FILE *file = fopen(path, "wx");
    if (file == nullptr) fail("cannot create release metadata");
    va_list args;
    va_start(args, format);
    int written = vfprintf(file, format, args);
    va_end(args);
    if (written < 0 || fclose(file) != 0) fail("cannot write release metadata");
}

int main(int argc, char **argv) {
    if (argc != 2) fail("expected the output directory");
    const char *requested = getenv("DIST_REV");
    if (requested == nullptr) requested = "HEAD";
    if (setenv("LC_ALL", "C", 1) != 0 || unsetenv("TAR_OPTIONS") != 0 || unsetenv("GZIP") != 0)
        fail("cannot configure the package environment");
    if (signal(SIGHUP, interrupt_package) == SIG_ERR || signal(SIGINT, interrupt_package) == SIG_ERR ||
        signal(SIGTERM, interrupt_package) == SIG_ERR || atexit(clean_workspace) != 0)
        fail("cannot configure cleanup");
    char rev_arg[PATH_MAX], revision[80], epoch[64];
    int len = snprintf(rev_arg, sizeof rev_arg, "%s^{commit}", requested);
    if (len < 0 || (size_t)len >= sizeof rev_arg) fail("revision is too long");
    capture(revision, sizeof revision, (const char *const[]){ "git", "rev-parse", "--verify", "--end-of-options",
        rev_arg, nullptr });
    capture(epoch, sizeof epoch, (const char *const[]){ "git", "show", "-s", "--format=%ct", revision, nullptr });
    const char *override = getenv("SOURCE_DATE_EPOCH");
    const char *timestamp = override != nullptr && override[0] != '\0' ? override : epoch;
    if (timestamp[0] == '\0' || strspn(timestamp, "0123456789") != strlen(timestamp) || strlen(timestamp) >= sizeof epoch)
        fail("SOURCE_DATE_EPOCH must be a nonnegative integer");
    char name[100], prefix[112], filename[112], mtime[80];
    snprintf(name, sizeof name, "safec23-%s", revision);
    snprintf(prefix, sizeof prefix, "--prefix=%s/", name);
    snprintf(filename, sizeof filename, "%s.tar.gz", name);
    snprintf(mtime, sizeof mtime, "--mtime=@%s", timestamp);
    make_directories(argv[1]);
    char temp[PATH_MAX], tree[PATH_MAX], tarball[PATH_MAX], gz[PATH_MAX], output[PATH_MAX];
    join(temp, argv[1], ".dist.XXXXXX");
    if (mkdtemp(temp) == nullptr) fail("cannot make package workspace");
    strcpy(workspace, temp);
    join(tree, workspace, "tree.tar");
    join(tarball, workspace, "dist.tar");
    join(gz, workspace, "dist.tar.gz");
    join(output, argv[1], filename);
    write_command(tree, (const char *const[]){ "git", "-c", "tar.umask=0022", "archive",
        "--format=tar", prefix, revision, nullptr });
    run((const char *const[]){ "tar", "-xf", tree, "-C", workspace, "--no-same-owner", "--same-permissions", nullptr }, -1);
    run((const char *const[]){ "tar", "--format=gnu", "--sort=name", "--owner=0", "--group=0", "--numeric-owner",
        mtime, "-C", workspace, "-cf", tarball, "--", name, nullptr }, -1);
    write_command(gz, (const char *const[]){ "gzip", "-n", "-9", "-c", tarball, nullptr });
    char digest[65];
    size_t bytes = hash_file(gz, digest);
    if (interrupted || rename(gz, output) != 0) fail("cannot install canonical archive");

    /* One record feeds the release notes, both wikis and the download verifier. */
    char checksum[PATH_MAX], checksum_name[128], record[PATH_MAX], staged[PATH_MAX];
    snprintf(checksum_name, sizeof checksum_name, "%s.sha256", filename);
    join(checksum, argv[1], checksum_name);
    join(staged, workspace, "checksum");
    write_text(staged, "%s  %s\n", digest, filename);
    if (rename(staged, checksum) != 0) fail("cannot install archive checksum");
    char record_name[128];
    snprintf(record_name, sizeof record_name, "%s.release", name);
    join(record, argv[1], record_name);
    join(staged, workspace, "record");
    write_text(staged, "SC_RELEASE_COMMIT=%s\nSC_RELEASE_ARCHIVE=%s\nSC_RELEASE_CHECKSUM_FILE=%s\n"
                       "SC_RELEASE_SHA256=%s\nSC_RELEASE_BYTES=%zu\nSC_RELEASE_EPOCH=%s\n",
               revision, filename, checksum_name, digest, bytes, timestamp);
    if (rename(staged, record) != 0) fail("cannot install release record");
    puts(output);
    puts(checksum);
    puts(record);
    return 0;
}
