/* Checks that every approved coverage limit marked in code is recorded in the
 * specification, and that every recorded limit still has a code marker.
 * Usage: spec_limits SPEC.md DIR...  (directories are scanned recursively) */
#define _XOPEN_SOURCE 700

#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

enum { MAX_IDS = 256, ID_BYTES = 96 };

static const char prefix[] = "SPEC-LIMIT-";

typedef struct {
    char id[ID_BYTES];
    char where[PATH_MAX];
} Mark;

typedef struct {
    Mark items[MAX_IDS];
    size_t count;
} Marks;

static Marks spec, code;

[[noreturn]] static void die(const char *message, const char *detail) {
    fprintf(stderr, "spec-limits: %s: %s\n", message, detail);
    exit(2);
}

static bool id_char(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-';
}

static bool contains(const Marks *marks, const char *id) {
    for (size_t i = 0; i < marks->count; ++i)
        if (strcmp(marks->items[i].id, id) == 0) return true;
    return false;
}

static void scan_file(Marks *marks, const char *path) {
    FILE *file = fopen(path, "rb");
    if (file == nullptr) die("cannot open", path);
    char line[4096];
    for (unsigned number = 1; fgets(line, sizeof line, file) != nullptr; ++number) {
        for (const char *at = strstr(line, prefix); at != nullptr; at = strstr(at + 1, prefix)) {
            if (at != line && id_char(at[-1])) continue;
            size_t len = strlen(prefix);
            while (id_char(at[len])) ++len;
            while (len > 0 && at[len - 1] == '-') --len;
            if (len == strlen(prefix)) continue;
            if (len >= ID_BYTES) die("limit ID is too long", path);
            char id[ID_BYTES];
            memcpy(id, at, len);
            id[len] = '\0';
            if (contains(marks, id)) continue;
            if (marks->count == MAX_IDS) die("too many limit IDs", path);
            Mark *mark = &marks->items[marks->count++];
            memcpy(mark->id, id, len + 1);
            snprintf(mark->where, sizeof mark->where, "%s:%u", path, number);
        }
    }
    if (ferror(file) || fclose(file) != 0) die("cannot read", path);
}

static bool source_file(const char *name) {
    const char *dot = strrchr(name, '.');
    return dot != nullptr && (strcmp(dot, ".c") == 0 || strcmp(dot, ".h") == 0 || strcmp(dot, ".inc") == 0 ||
                              strcmp(dot, ".sc") == 0);
}

static void scan_tree(Marks *marks, const char *path) {
    struct stat st;
    if (lstat(path, &st) != 0) die("cannot stat", path);
    if (S_ISREG(st.st_mode)) {
        if (source_file(path)) scan_file(marks, path);
        return;
    }
    if (!S_ISDIR(st.st_mode)) return;
    DIR *dir = opendir(path);
    if (dir == nullptr) die("cannot open directory", path);
    for (struct dirent *e; (e = readdir(dir)) != nullptr;) {
        if (e->d_name[0] == '.') continue;
        char child[PATH_MAX];
        int len = snprintf(child, sizeof child, "%s/%s", path, e->d_name);
        if (len < 0 || (size_t)len >= sizeof child) die("path is too long", path);
        scan_tree(marks, child);
    }
    if (closedir(dir) != 0) die("cannot close directory", path);
}

int main(int argc, char **argv) {
    if (argc < 3) die("usage", "spec_limits SPEC.md DIR...");
    scan_file(&spec, argv[1]);
    for (int i = 2; i < argc; ++i) scan_tree(&code, argv[i]);
    unsigned failures = 0;
    for (size_t i = 0; i < code.count; ++i) {
        if (contains(&spec, code.items[i].id)) continue;
        fprintf(stderr, "FAIL %s marks %s, which %s does not record\n", code.items[i].where, code.items[i].id, argv[1]);
        ++failures;
    }
    for (size_t i = 0; i < spec.count; ++i) {
        if (contains(&code, spec.items[i].id)) continue;
        fprintf(stderr, "FAIL %s records %s, but no code marker remains\n", spec.items[i].where, spec.items[i].id);
        ++failures;
    }
    if (failures != 0) return 1;
    printf("PASS %zu approved coverage limit%s recorded in %s and marked in code\n", spec.count,
           spec.count == 1 ? "" : "s", argv[1]);
    return 0;
}
