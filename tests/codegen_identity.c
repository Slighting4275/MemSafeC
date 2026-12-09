/* Refactor guard: compiles every Safe C23 unit in the tree with a baseline and a
 * candidate compiler across every target, debug and code-generation mode, and
 * requires byte-identical results. A result is every file the compile wrote,
 * plus its exit status, stdout and stderr, so identical failures also match.
 *
 * Usage: codegen_identity BASELINE CANDIDATE WORKDIR
 * Both compilers write to the same paths, so paths embedded in outputs agree. */
#define _GNU_SOURCE

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>


enum { MAX_UNITS = 512, MAX_FILES = 64, MAX_ARGS = 96 };

typedef struct {
    char name[PATH_MAX];
    char *files[MAX_FILES];
    size_t count;
} Unit;

typedef struct {
    const char *name;
    const char *args[8];
} Config;

static const Config configs[] = {
    { "check", { "check", nullptr } },
    { "emit-c", { "emit-c", nullptr } },
    { "x64-sse2", { "build", "--backend=native", nullptr } },
    { "x64-sse2-g", { "build", "--backend=native", "-g", nullptr } },
    { "x64-avx2", { "build", "--backend=native", "--cpu-features=avx2", nullptr } },
    { "x64-avx2-g", { "build", "--backend=native", "--cpu-features=avx2", "-g", nullptr } },
    { "x64-trap-ovf", { "build", "--backend=native", "--trap-overflow", nullptr } },
    { "x64-fp-reassoc", { "build", "--backend=native", "--fp-reassociate", nullptr } },
    { "a64", { "build", "--backend=native", "--target=aarch64-linux-gnu", "--static-syscall", nullptr } },
    { "a64-g", { "build", "--backend=native", "--target=aarch64-linux-gnu", "--static-syscall", "-g", nullptr } },
    { "a64-fp-reassoc", { "build", "--backend=native", "--target=aarch64-linux-gnu", "--fp-reassociate", nullptr } },
    { "win64", { "build", "--backend=native", "--target=x86_64-windows-msvc", nullptr } },
    { "macos-a64", { "build", "--backend=native", "--target=aarch64-macos", nullptr } },
    { "macos-a64-g", { "build", "--backend=native", "--target=aarch64-macos", "-g", nullptr } },
    { "macos-x64", { "build", "--backend=native", "--target=x86_64-macos", nullptr } },
    { "macos-x64-g", { "build", "--backend=native", "--target=x86_64-macos", "-g", nullptr } },
};

static Unit units[MAX_UNITS];
static size_t unit_count;

[[noreturn]] static void die(const char *message, const char *detail) {
    fprintf(stderr, "codegen-identity: %s: %s\n", message, detail);
    exit(2);
}

static char *copy(const char *text) {
    char *out = strdup(text);
    if (out == nullptr) die("out of memory", text);
    return out;
}

static bool has_suffix(const char *name, const char *suffix) {
    size_t n = strlen(name), s = strlen(suffix);
    return n >= s && strcmp(name + n - s, suffix) == 0;
}

static int compare_names(const void *a, const void *b) {
    return strcmp(*(char *const *)a, *(char *const *)b);
}

static Unit *new_unit(const char *name) {
    if (unit_count == MAX_UNITS) die("too many units", name);
    Unit *u = &units[unit_count++];
    snprintf(u->name, sizeof u->name, "%s", name);
    return u;
}

static void add_file(Unit *u, const char *path) {
    if (u->count == MAX_FILES) die("too many files in unit", u->name);
    u->files[u->count++] = copy(path);
}

/* Lists a directory's entries in sorted order into a heap array the caller frees. */
static size_t list_dir(const char *dir, char ***out) {
    DIR *d = opendir(dir);
    if (d == nullptr) die("cannot open directory", dir);
    size_t n = 0, cap = 16;
    char **names = malloc(cap * sizeof *names);
    if (names == nullptr) die("out of memory", dir);
    for (struct dirent *e; (e = readdir(d)) != nullptr;) {
        if (e->d_name[0] == '.') continue;
        if (n == cap) {
            char **grown = realloc(names, (cap *= 2) * sizeof *names);
            if (grown == nullptr) die("out of memory", dir);
            names = grown;
        }
        names[n++] = copy(e->d_name);
    }
    closedir(d);
    qsort(names, n, sizeof *names, compare_names);
    *out = names;
    return n;
}

static bool is_dir(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

/* Every .sc under tests/ is its own unit. */
static void scan_tests(const char *dir) {
    char **names;
    size_t n = list_dir(dir, &names);
    for (size_t i = 0; i < n; ++i) {
        char path[PATH_MAX];
        snprintf(path, sizeof path, "%s/%s", dir, names[i]);
        if (is_dir(path)) scan_tests(path);
        else if (has_suffix(names[i], ".sc")) add_file(new_unit(path), path);
        free(names[i]);
    }
    free(names);
}

/* Each tools/<name> directory is one multi-file unit. */
static void scan_tools(void) {
    char **names;
    size_t n = list_dir("tools", &names);
    for (size_t i = 0; i < n; ++i) {
        char dir[PATH_MAX];
        snprintf(dir, sizeof dir, "tools/%s", names[i]);
        if (is_dir(dir)) {
            char **files;
            size_t m = list_dir(dir, &files);
            Unit *u = nullptr;
            for (size_t j = 0; j < m; ++j) {
                if (has_suffix(files[j], ".sc")) {
                    if (u == nullptr) u = new_unit(dir);
                    char path[PATH_MAX];
                    snprintf(path, sizeof path, "%s/%s", dir, files[j]);
                    add_file(u, path);
                }
                free(files[j]);
            }
            free(files);
        }
        free(names[i]);
    }
    free(names);
}

static void remove_tree(const char *path) {
    struct stat st;
    if (lstat(path, &st) != 0) return;
    if (S_ISDIR(st.st_mode)) {
        char **names;
        size_t n = list_dir(path, &names);
        for (size_t i = 0; i < n; ++i) {
            char child[PATH_MAX];
            snprintf(child, sizeof child, "%s/%s", path, names[i]);
            remove_tree(child);
            free(names[i]);
        }
        free(names);
        rmdir(path);
    } else {
        unlink(path);
    }
}

typedef struct {
    uint8_t *data;
    size_t size, cap;
} Buf;

static void put(Buf *b, const void *data, size_t n) {
    if (b->size + n > b->cap) {
        size_t cap = b->cap == 0 ? 4096 : b->cap;
        while (cap < b->size + n) cap *= 2;
        uint8_t *grown = realloc(b->data, cap);
        if (grown == nullptr) die("out of memory", "buffer");
        b->data = grown;
        b->cap = cap;
    }
    if (n != 0) memcpy(b->data + b->size, data, n);
    b->size += n;
}

static void put_file(Buf *b, const char *path) {
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) die("cannot read output", path);
    uint8_t chunk[65536];
    for (ssize_t got; (got = read(fd, chunk, sizeof chunk)) != 0;) {
        if (got < 0) {
            if (errno == EINTR) continue;
            die("cannot read output", path);
        }
        put(b, chunk, (size_t)got);
    }
    close(fd);
}

/* Serialises a directory tree: relative path, size and bytes of each file, sorted. */
static void put_tree(Buf *b, const char *root, const char *rel) {
    char path[PATH_MAX];
    snprintf(path, sizeof path, "%s%s%s", root, rel[0] ? "/" : "", rel);
    char **names;
    size_t n = list_dir(path, &names);
    for (size_t i = 0; i < n; ++i) {
        char child_rel[PATH_MAX], child[PATH_MAX];
        snprintf(child_rel, sizeof child_rel, "%s%s%s", rel, rel[0] ? "/" : "", names[i]);
        snprintf(child, sizeof child, "%s/%s", root, child_rel);
        struct stat st;
        if (lstat(child, &st) != 0) die("cannot stat output", child);
        put(b, child_rel, strlen(child_rel) + 1);
        if (S_ISDIR(st.st_mode)) {
            put(b, "D", 1);
            put_tree(b, root, child_rel);
        } else {
            char mode[48];
            snprintf(mode, sizeof mode, "F%o:%lld:", (unsigned)(st.st_mode & 0777), (long long)st.st_size);
            put(b, mode, strlen(mode));
            put_file(b, child);
        }
        free(names[i]);
    }
    free(names);
}

/* Runs one compile into an empty directory and returns its serialised result. */
static Buf run_compile(const char *compiler, const Config *cfg, const Unit *u, const char *dir) {
    remove_tree(dir);
    char out_dir[PATH_MAX], out[PATH_MAX], so[PATH_MAX], se[PATH_MAX];
    snprintf(out_dir, sizeof out_dir, "%s/out", dir);
    snprintf(out, sizeof out, "%s/out/program", dir);
    snprintf(so, sizeof so, "%s/stdout", dir);
    snprintf(se, sizeof se, "%s/stderr", dir);
    if (mkdir(dir, 0755) != 0 || mkdir(out_dir, 0755) != 0) die("cannot create", dir);
    const char *argv[MAX_ARGS];
    size_t argc = 0;
    argv[argc++] = compiler;
    for (size_t i = 0; cfg->args[i] != nullptr; ++i) argv[argc++] = cfg->args[i];
    if (strcmp(cfg->args[0], "check") != 0) {
        argv[argc++] = "-o";
        argv[argc++] = out;
    }
    for (size_t i = 0; i < u->count; ++i) argv[argc++] = u->files[i];
    argv[argc] = nullptr;
    pid_t pid = fork();
    if (pid < 0) die("cannot fork", compiler);
    if (pid == 0) {
        int o = open(so, O_WRONLY | O_CREAT | O_TRUNC, 0644), e = open(se, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (o < 0 || e < 0 || dup2(o, 1) < 0 || dup2(e, 2) < 0) _exit(126);
        execv(compiler, (char *const *)argv);
        _exit(127);
    }
    int status;
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR) die("cannot wait", compiler);
    Buf b = {};
    char head[64];
    snprintf(head, sizeof head, "status:%d\n", status);
    put(&b, head, strlen(head));
    put(&b, "stdout:", 7);
    put_file(&b, so);
    put(&b, "\nstderr:", 8);
    put_file(&b, se);
    put(&b, "\ntree:", 6);
    put_tree(&b, out_dir, "");
    return b;
}

/* Child: compare one unit under every configuration. Exit 0 if all match. */
static int check_unit(const char *baseline, const char *candidate, const char *work, size_t index) {
    const Unit *u = &units[index];
    char dir[PATH_MAX], kept[PATH_MAX];
    snprintf(dir, sizeof dir, "%s/w%zu", work, index);
    int failures = 0;
    for (size_t c = 0; c < sizeof configs / sizeof *configs; ++c) {
        Buf a = run_compile(baseline, &configs[c], u, dir);
        snprintf(kept, sizeof kept, "%s/fail-%zu-%s-baseline", work, index, configs[c].name);
        bool differs;
        Buf b = {};
        {
            /* Keep the baseline result aside in case the candidate differs. */
            remove_tree(kept);
            if (rename(dir, kept) != 0) die("cannot keep baseline result", kept);
            b = run_compile(candidate, &configs[c], u, dir);
            differs = a.size != b.size || memcmp(a.data, b.data, a.size) != 0;
        }
        if (differs) {
            char cand[PATH_MAX];
            snprintf(cand, sizeof cand, "%s/fail-%zu-%s-candidate", work, index, configs[c].name);
            remove_tree(cand);
            if (rename(dir, cand) != 0) die("cannot keep candidate result", cand);
            fprintf(stderr, "DIFF %s [%s] (kept in %s and %s)\n", u->name, configs[c].name, kept, cand);
            ++failures;
        } else {
            remove_tree(kept);
            remove_tree(dir);
        }
        free(a.data);
        free(b.data);
    }
    return failures == 0 ? 0 : 1;
}

int main(int argc, char **argv) {
    if (argc != 4) die("usage", "codegen_identity BASELINE CANDIDATE WORKDIR");
    const char *baseline = argv[1], *candidate = argv[2], *work = argv[3];
    if (access(baseline, X_OK) != 0 || access(candidate, X_OK) != 0) die("compiler is not executable", baseline);
    scan_tests("tests");
    scan_tools();
    remove_tree(work);
    if (mkdir(work, 0755) != 0) die("cannot create", work);
    long cpus = sysconf(_SC_NPROCESSORS_ONLN);
    size_t workers = cpus > 1 ? (size_t)cpus : 1, running = 0, next = 0, failed = 0, done = 0;
    while (done < unit_count) {
        while (running < workers && next < unit_count) {
            pid_t pid = fork();
            if (pid < 0) die("cannot fork", "worker");
            if (pid == 0) _exit(check_unit(baseline, candidate, work, next));
            ++next;
            ++running;
        }
        int status;
        pid_t got = wait(&status);
        if (got < 0) {
            if (errno == EINTR) continue;
            die("cannot wait", "worker");
        }
        --running;
        ++done;
        if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) ++failed;
    }
    size_t configs_n = sizeof configs / sizeof *configs;
    if (failed != 0) {
        fprintf(stderr, "FAIL %zu of %zu units differ (%zu configurations each)\n", failed, unit_count, configs_n);
        return 1;
    }
    remove_tree(work);
    printf("PASS %zu units x %zu configurations byte-identical to the baseline compiler\n", unit_count, configs_n);
    return 0;
}
