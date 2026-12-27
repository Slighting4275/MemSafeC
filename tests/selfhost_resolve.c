#define _XOPEN_SOURCE 700

#include "selfhost_resolve.h"

#include "driver/version.h"
#include "pkg/resolve.h"
#include "test_process.h"

#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define SHA "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
#define LENGTH(array) (sizeof(array) / sizeof *(array))

/* What the root needs and what the registries have, as resolve_harness.sc reads it.
 * The root is a package named "root", "pure" or "filc-c" like its first line. */
typedef struct Case {
    const char *text;
    const char *answer;  /* What the harness prints: the packages asked for, then the result. */
    const char *message; /* What resolve.h gives, or null if it gives the versions in `answer`.
                          * '@' stands for this compiler's version, "~0" and "~1" for the
                          * directories of the registries. */
} Case;

static const Case CASES[] = {
    /* The highest version that every requirement allows, or the first of equal ones. */
    { "r|a|^1|0|pure\n" "p|a|0\nv|2.0.0|-\nv|1.10.0|-\nv|1.9.0|-\n", "a > a=1.10.0", nullptr },
    { "r|a|^1|0|pure\nr|b|*|0|pure\n"
      "p|a|0\nv|1.2.0|-\nd|b|<2\nv|1.0.0|-\n" "p|b|0\nv|2.0.0|-\nv|1.0.0|-\n", "a b > a=1.2.0 b=1.0.0", nullptr },
    { "r|a|*|0|pure\nr|b|*|0|pure\n" "p|a|0\nv|1.0.0|-\nd|c|>=1.1\n" "p|b|0\nv|1.0.0|-\nd|c|>0.9, <1.2\n"
      "p|c|0\nv|1.3.0|-\nv|1.2.0|-\nv|1.1.0|-\n", "a b c > a=1.0.0 b=1.0.0 c=1.1.0", nullptr },
    { "r|a|*|0|pure\n" "p|a|0\nv|2.0.0-rc.1|-\nv|1.0.0|-\n", "a > a=1.0.0", nullptr },
    { "r|a|>=2.0.0-rc.1|0|pure\n" "p|a|0\nv|2.0.0-rc.2|-\nv|2.0.0-rc.1|-\n", "a > a=2.0.0-rc.2", nullptr },
    { "r|a|*|0|pure\n" "p|a|0\nv|1.0.0+b|-\nv|1.0.0+a|-\nv|0.9.0|-\n", "a > a=1.0.0+b", nullptr },
    /* A choice taken back: for what it needs itself, and for what a later package needs. */
    { "r|a|*|0|pure\n" "p|a|0\nv|2.0.0|-\nd|c|^2\nv|1.0.0|-\nd|c|^1\n" "p|c|0\nv|1.5.0|-\n", "a c > a=1.0.0 c=1.5.0", nullptr },
    { "r|a|*|0|pure\nr|b|*|0|pure\n" "p|a|0\nv|2.0.0|-\nv|1.0.0|-\n" "p|b|0\nv|1.0.0|-\nd|a|<2\n", "a b > a=1.0.0 b=1.0.0", nullptr },
    /* Packages that need each other or themselves, and needs that do not count. */
    { "r|a|*|0|pure\n" "p|a|0\nv|1.0.0|-\nd|b|^1\n" "p|b|0\nv|1.0.0|-\nd|a|^1\n", "a b > a=1.0.0 b=1.0.0", nullptr },
    { "r|a|*|0|pure\n" "p|a|0\nv|2.0.0|-\nd|a|^1\nv|1.0.0|-\nd|a|^1\n", "a > a=1.0.0", nullptr },
    { "r|a|*|0|pure\n" "p|a|0\nv|1.0.0|-\nd|missing|^1|dev\nd|b|*|normal\n" "p|b|0\nv|1.0.0|-\n", "a b > a=1.0.0 b=1.0.0", nullptr },
    { "r|a|*|0|pure\nr|b|*|1|pure\n" "p|a|0\nv|1.0.0|-\n" "p|b|1\nv|3.0.0|-\n", "a b > a=1.0.0 b=3.0.0", nullptr },
    /* One name in two registries is two packages. The search gives up a version that
     * needs the copy other than the one in use, for one that needs neither or the same. */
    { "r|a|*|0|pure\nr|z|*|1|pure\n" "p|a|0\nv|1.0.0|-\n" "p|z|1\nv|2.0.0|-\nd|a|*\nv|1.0.0|-\n" "p|a|1\nv|9.0.0|-\n",
      "a z > a=1.0.0 z=1.0.0", nullptr },
    { "r|a|*|0|pure\nr|b|*|1|pure\nr|z|*|1|pure\n" "p|a|0\nv|1.0.0|-\n" "p|b|1\nv|1.2.0|-\nv|1.1.0|-\n"
      "p|z|1\nv|3.0.0|-\nd|a|*\nv|2.0.0|-\nd|c|*\nv|1.0.0|-\nd|b|<1.2\n" "p|c|1\nv|1.0.0|-\nd|a|*\n",
      "a b z c > a=1.0.0 b=1.1.0 z=1.0.0", nullptr },
    { "r|a|*|0|pure\nr|z|*|1|pure\n" "p|a|0\nv|2.0.0|-\nd|c|^9\nv|1.0.0|-\n" "p|c|0\nv|1.0.0|-\n" "p|z|1\nv|1.0.0|-\nd|c|*\n" "p|c|1\nv|3.0.0|-\n",
      "a c z c > a=1.0.0 z=1.0.0 c=3.0.0", nullptr },
    { "r|a|*|0|pure\nr|z|*|1|pure\n" "p|a|0\nv|2.0.0|-\nd|c|*\nv|1.0.0|-\n" "p|c|0\nv|1.0.0|-\nv|0.9.0|-\nv|0.8.0|-\n" "p|z|1\nv|1.0.0|-\nd|c|>2\n"
      "p|c|1\nv|3.0.0|-\n", "a c z c > a=1.0.0 z=1.0.0 c=3.0.0", nullptr },
    { "r|a|*|1|pure\nr|b|*|1|pure\n" "p|a|1\nv|1.0.0|-\nd|c|^1\n" "p|b|1\nv|1.0.0|-\nd|c|<1.2\n" "p|c|1\nv|1.2.0|-\nv|1.1.0|-\n" "p|c|0\nv|1.1.5|-\n",
      "a b c > a=1.0.0 b=1.0.0 c=1.1.0", nullptr },
    /* Versions passed over: yanked, "filc-c" and those for a newer compiler. */
    { "r|a|*|0|pure\n" "p|a|0\nv|1.3.0|y\nv|1.2.0|f\nv|1.1.0|-|99.0.0\nv|1.0.0|-|20.0.0\n", "a > a=1.0.0", nullptr },
    { "r|a|*|0|filc-c\n" "p|a|0\nv|1.1.0|f\nv|1.0.0|-\n", "a > a=1.1.0", nullptr },
    { "r|a|*|0|filc-c\n" "p|a|0\nv|1.0.0|f\nd|b|*\n" "p|b|0\nv|1.0.0|f\n", "a b > a=1.0.0 b=1.0.0", nullptr },
    { "r|a|*|0|filc-c\n" "p|a|0\nv|1.1.0|-\nd|b|*\nv|1.0.0|f\nd|b|*\n" "p|b|0\nv|1.0.0|f\n", "a b > a=1.0.0 b=1.0.0", nullptr },
    /* A lockfile's version comes first, even if yanked, but must still do. */
    { "r|a|*|0|pure\n" "p|a|0|1.0.0\nv|1.1.0|-\nv|1.0.0|y\n", "a > a=1.0.0", nullptr },
    { "r|a|>1.0.0|0|pure\n" "p|a|0|1.0.0\nv|1.1.0|-\nv|1.0.0|-\n", "a > !none a '>1.0.0'",
      "no version of package 'a' satisfies requirement '>1.0.0' requested by 'root'" },
    { "r|a|*|0|pure\n" "p|a|0|1.0.0\nv|1.1.0|-\nv|1.0.0|f\n", "a > !blocked a t=1.0.0 '*'",
      "package 'a' (e.g. v1.0.0) has safety = \"filc-c\", which is forbidden by 'pure' package 'root'"
      " (set safety = \"filc-c\" in safec23.toml to opt in)" },
    { "r|a|*|0|pure\n" "p|a|0|1.0.0\nv|1.0.0|-\nd|b|^9\nv|1.0.0|-\n" "p|b|0\nv|1.0.0|-\n", "a b > !none b '^9'",
      "no version of package 'b' satisfies requirement '^9' requested by 'a'" },

    /* No version. */
    { "r|a|^2|0|pure\n" "p|a|0\nv|1.0.0|-\n", "a > !none a '^2'",
      "no version of package 'a' satisfies requirement '^2' requested by 'root'" },
    { "r|a|*|0|pure\n" "p|a|0\nv|1.0.0|-\nd|b|=3.0.0\n" "p|b|0\nv|1.0.0|-\n", "a b > !none b '=3.0.0'",
      "no version of package 'b' satisfies requirement '=3.0.0' requested by 'a'" },
    { "r|a|*|0|pure\nr|b|*|0|pure\n" "p|a|0\nv|1.0.0|-\nd|c|^1\n" "p|b|0\nv|1.0.0|-\nd|c|^2\n"
      "p|c|0\nv|2.0.0|-\nv|1.0.0|-\n", "a b c > !conflict c '^1' '^2'",
      "unsatisfiable version conflict for package 'c': 'a' requires '^1' and 'b' requires '^2'" },
    /* The first package that failed is the one to blame. */
    { "r|a|*|0|pure\n" "p|a|0\nv|2.0.0|-\nd|b|^2\nv|1.0.0|-\nd|b|^3\n" "p|b|0\nv|1.0.0|-\n", "a b > !none b '^2'",
      "no version of package 'b' satisfies requirement '^2' requested by 'a'" },
    /* Blocked versions, by what can be done about it. */
    { "r|a|*|0|pure\n" "p|a|0\nv|1.5.0|fy\nv|1.4.0|y\nv|1.3.0|f|99.0.0\nv|1.2.0|-|99.1.0\nv|1.1.0|-|99.0.0\nv|1.0.0|f\n",
      "a > !blocked a y=1.5.0 t=1.0.0 c=1.1.0 b=1.3.0 '*'",
      "package 'a' (e.g. v1.0.0) has safety = \"filc-c\", which is forbidden by 'pure' package 'root'"
      " (set safety = \"filc-c\" in safec23.toml to opt in)" },
    { "r|a|*|0|filc-c\n" "p|a|0\nv|1.1.0|f|99.1.0\nv|1.0.0|-|99.0.0\n", "a > !blocked a c=1.0.0",
      "package 'a' (e.g. v1.0.0) requires min_compiler 99.0.0, but current safec23 is @" },
    { "r|a|*|0|pure\n" "p|a|0\nv|1.1.0|y\nv|1.0.0|f|99.0.0\n", "a > !blocked a y=1.1.0 b=1.0.0 '*'",
      "package 'a' (e.g. v1.0.0) requires min_compiler 99.0.0, but current safec23 is @; it also has"
      " safety = \"filc-c\", which is forbidden by 'pure' package 'root' (set safety = \"filc-c\" in safec23.toml to opt in)" },
    { "r|a|^1|0|filc-c\n" "p|a|0\nv|2.0.0|-\nv|1.1.0|y\nv|1.0.0|y\n", "a > !blocked a y=1.1.0",
      "matching versions of package 'a' exist (e.g. v1.1.0), but all of them are yanked" },
    /* A package of a registry cannot opt in. */
    { "r|a|*|0|filc-c\n" "p|a|0\nv|1.0.0|-\nd|b|^1\n" "p|b|0\nv|1.0.0|f\n", "a b > !blocked b t=1.0.0 '^1'",
      "package 'b' (e.g. v1.0.0) has safety = \"filc-c\", which is forbidden by 'pure' package 'a'" },
    /* Registries that do not fit together, or lack a package. */
    { "r|a|*|0|pure\nr|b|*|1|pure\n" "p|a|0\nv|1.0.0|-\nd|b|*\n" "p|b|1\nv|1.0.0|-\n", "a > !registries b 1 0",
      "package 'b' requested from conflicting registries ('sparse+file://~1' vs 'sparse+file://~0')" },
    { "r|a|*|0|pure\nr|z|*|1|pure\n" "p|a|0\nv|1.0.0|-\n" "p|z|1\nv|1.0.0|-\nd|a|*\n" "p|a|1\nv|1.0.0|-\n", "a z > !registries a 0 1",
      "package 'a' requested from conflicting registries ('sparse+file://~0' vs 'sparse+file://~1')" },
    { "r|a|*|1|pure\nr|z|*|0|pure\n" "p|a|1\nv|1.0.0|-\n" "p|z|0\nv|2.0.0|-\nd|y|*\nv|1.0.0|-\nd|a|^1\n" "p|y|0\nv|1.0.0|-\nd|a|*\n",
      "a z y > !registries a 1 0", "package 'a' requested from conflicting registries ('sparse+file://~1' vs 'sparse+file://~0')" },
    { "r|a|*|0|pure\nr|z|*|1|pure\n" "p|a|0\nv|1.0.0|-\nd|c|*\n" "p|z|1\nv|1.0.0|-\nd|c|*\n" "p|c|0\nv|1.0.0|-\n" "p|c|1\nv|1.0.0|-\n",
      "a c z > !registries c 0 1", "package 'c' requested from conflicting registries ('sparse+file://~0' vs 'sparse+file://~1')" },
    { "r|b|*|0|pure\nr|a|*|0|pure\nr|a|*|1|pure\n" "p|a|0\nv|1.0.0|-\n", "> !registries a 0 1",
      "package 'a' requested from conflicting registries ('sparse+file://~0' vs 'sparse+file://~1')" },
    /* Two registries are the reason to give, even after a version that failed for another. */
    { "r|a|*|0|pure\nr|z|*|1|pure\n" "p|a|0\nv|1.0.0|-\n" "p|z|1\nv|3.0.0|-\nd|b|^9\nv|2.0.0|-\nd|a|*\nv|1.0.0|-\nd|b|^8\n" "p|b|1\nv|1.0.0|-\n",
      "a z b > !registries a 0 1", "package 'a' requested from conflicting registries ('sparse+file://~0' vs 'sparse+file://~1')" },
    { "r|a|*|0|pure\n" "p|a|0\nv|1.0.0|-\nd|gone|*\n", "a gone > !missing", "cannot read index file '~0/go/ne/gone'" },
    /* Malformed texts: index.c and resolve.c stop at them before the solver does. */
    { "r|a|^x|0|pure\n" "p|a|0\nv|1.0.0|-\n", "a > !malformed", "invalid SemVer major version in '^x'" },
    { "r|a|*|0|pure\n" "p|a|0\nv|1.0.0|-\nd|b|=1.2.3.4\n" "p|b|0\nv|1.0.0|-\n", "a b > !malformed", "unexpected trailing text in SemVer constraint '=1.2.3.4'" },
    { "r|a|*|0|pure\n" "p|a|0\n", "a > !none a '*'", "sparse index contains no versions for 'a'" },
};

/* ==== resolve.h ==== */

/* A line, whose fields end in NUL, and the text after it. */
typedef struct Line {
    char kind;
    char *fields[4];
    char *next;
} Line;

static Line read_line(char *text) {
    char *end = strchr(text, '\n');
    REQUIRE(end != nullptr);
    *end = '\0';
    Line line = { .kind = *text, .fields = { end, end, end, end }, .next = end + 1 };
    size_t count = 0;
    for (char *p = strchr(text, '|'); p != nullptr; p = strchr(p, '|')) {
        *p++ = '\0';
        REQUIRE(count < LENGTH(line.fields));
        line.fields[count++] = p;
    }
    return line;
}

static void path_in(char out[static 512], const char *dir, const char *name) {
    int n = snprintf(out, 512, "%s/%s", dir, name);
    REQUIRE(n > 0 && n < 512);
}

static void remove_tree(const char *path) {
    DIR *d = opendir(path);
    REQUIRE(d != nullptr);
    for (const struct dirent *e; (e = readdir(d)) != nullptr;) {
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
        char inner[512];
        struct stat st;
        path_in(inner, path, e->d_name);
        REQUIRE(lstat(inner, &st) == 0);
        if (S_ISDIR(st.st_mode)) remove_tree(inner);
        else REQUIRE(unlink(inner) == 0);
    }
    REQUIRE(closedir(d) == 0 && rmdir(path) == 0);
}

static void save_package(const char *registry, const char *name, const Blob *lines, size_t count) {
    char bucket[128], path[512];
    REQUIRE(sc_pkg_index_bucket_path(name, bucket, sizeof bucket, nullptr, 0));
    path_in(path, registry, bucket);
    for (char *p = path + strlen(registry) + 1; (p = strchr(p, '/')) != nullptr; ++p) {
        *p = '\0';
        (void)mkdir(path, 0700);
        *p = '/';
    }
    /* The last one first, for resolve.c to sort. */
    FILE *f = fopen(path, "wb");
    REQUIRE(f != nullptr);
    for (size_t i = 0; i < count; ++i) fprintf(f, "%s]}\n", lines[(i + count - 1) % count].data);
    REQUIRE(fclose(f) == 0);
}

/* Writes the package at `line` to its registry and returns the text after it. */
static char *write_package(const char *registry, const Line *line) {
    static constexpr size_t MAX_VERSIONS = 80;
    Blob versions[MAX_VERSIONS] = {};
    size_t count = 0;
    char *text = line->next;
    while (*text == 'v') {
        Line v = read_line(text);
        REQUIRE(count < MAX_VERSIONS);
        FILE *out = open_memstream(&versions[count].data, &versions[count].size);
        REQUIRE(out != nullptr);
        fprintf(out, "{\"name\":\"%s\",\"vers\":\"%s\",\"cksum\":\"" SHA "\",\"safety_tier\":\"%s\",\"yanked\":%s,", line->fields[0],
                v.fields[0], strchr(v.fields[1], 'f') != nullptr ? "filc-c" : "pure", strchr(v.fields[1], 'y') != nullptr ? "true" : "false");
        if (v.fields[2][0] != '\0') fprintf(out, "\"min_compiler\":\"%s\",", v.fields[2]);
        fputs("\"deps\":[", out);
        text = v.next;
        for (const char *comma = ""; *text == 'd'; comma = ",") {
            Line d = read_line(text);
            fprintf(out, "%s{\"name\":\"%s\",\"req\":\"%s\"", comma, d.fields[0], d.fields[1]);
            if (d.fields[2][0] != '\0') fprintf(out, ",\"kind\":\"%s\"", d.fields[2]);
            fputs("}", out);
            text = d.next;
        }
        REQUIRE(fclose(out) == 0);
        ++count;
    }
    save_package(registry, line->fields[0], versions, count);
    for (size_t i = 0; i < count; ++i) free(versions[i].data);
    return text;
}

/* The message with the version and the directories in it. */
static Blob expand(const char *message, const char *const registries[2]) {
    Blob text = {};
    FILE *out = open_memstream(&text.data, &text.size);
    REQUIRE(out != nullptr);
    for (const char *p = message; *p != '\0'; ++p) {
        if (*p == '@') fputs(SC_VERSION, out);
        else if (*p == '~') fputs(registries[*++p - '0'], out);
        else fputc(*p, out);
    }
    REQUIRE(fclose(out) == 0);
    return text;
}

static void require_text(const char *text, const char *got, const char *expected) {
    if (strcmp(got, expected) != 0) fprintf(stderr, "%s\nexpected \"%s\", got \"%s\"\n", text, expected, got);
    REQUIRE(strcmp(got, expected) == 0);
}

/* Solves the case with resolve.h. */
static void require_result(const char *dir, const Case *c) {
    static char default_name[] = "zero", other_name[] = "one", root[] = "root";
    char registries[2][512], urls[2][520], sources[2][528], cache[512];
    REQUIRE(mkdir(dir, 0700) == 0);
    path_in(cache, dir, "cache");
    for (size_t i = 0; i < 2; ++i) {
        char config[512];
        path_in(registries[i], dir, i == 0 ? "r0" : "r1");
        snprintf(urls[i], sizeof urls[i], "file://%s", registries[i]);
        snprintf(sources[i], sizeof sources[i], "sparse+%s", urls[i]);
        REQUIRE(mkdir(registries[i], 0700) == 0);
        path_in(config, registries[i], "config.json");
        write_file(config, "{\"dl\":\"https://h/{crate}-{version}\"}");
    }

    static constexpr size_t MAX_DEPS = 70;
    ScPkgDep deps[MAX_DEPS] = {};
    ScPkgLockEntry pin = {};
    ScPkgRegistry places[2] = { { default_name, urls[0] }, { other_name, urls[1] } };
    ScPkgManifest manifest = { .name = root, .registries = places, .registry_count = 2, .deps = deps };
    char *copy = strdup(c->text);
    REQUIRE(copy != nullptr);
    for (char *text = copy; *text != '\0';) {
        Line line = read_line(text);
        text = line.next;
        size_t registry = (size_t)(line.fields[line.kind == 'r' ? 2 : 1][0] - '0');
        REQUIRE(registry < 2);
        if (line.kind == 'r') {
            REQUIRE(manifest.dep_count < MAX_DEPS);
            if (manifest.dep_count == 0) manifest.safety = strcmp(line.fields[3], "pure") == 0 ? SC_PKG_SAFETY_PURE : SC_PKG_SAFETY_FILC_C;
            deps[manifest.dep_count++] = (ScPkgDep){
                .name = line.fields[0], .kind = SC_PKG_DEP_REGISTRY, .version_req = line.fields[1], .registry = places[registry].name };
            continue;
        }
        REQUIRE(line.kind == 'p');
        if (line.fields[2][0] != '\0') {
            pin = (ScPkgLockEntry){ .name = line.fields[0], .version = line.fields[2], .source = sources[registry] };
        }
        text = write_package(registries[registry], &line);
    }

    ScPkgLockfile lockfile = { .packages = &pin, .package_count = 1 };
    const ScPkgSolverOpts opts = { .cache_root = cache, .allow_file_urls = true, .refresh_index = true,
                                   .honor_lockfile = pin.name != nullptr, .lockfile = pin.name != nullptr ? &lockfile : nullptr };
    ScPkgResolution found = {};
    char err[1024], cut[8];
    bool ok = sc_pkg_resolve_registry(dir, &manifest, &opts, &found, err, sizeof err);
    if (c->message != nullptr) {
        Blob expected = expand(c->message, (const char *const[]){ registries[0], registries[1] });
        require_text(c->text, err, expected.data);
        REQUIRE(!ok && found.count == 0);
        REQUIRE(!sc_pkg_resolve_registry(dir, &manifest, &opts, &found, cut, sizeof cut));
        REQUIRE(strlen(cut) == sizeof cut - 1 && memcmp(cut, expected.data, sizeof cut - 1) == 0);
        REQUIRE(!sc_pkg_resolve_registry(dir, &manifest, &opts, &found, nullptr, 0));
        free(expected.data);
    } else {
        Blob got = {};
        FILE *out = open_memstream(&got.data, &got.size);
        REQUIRE(out != nullptr);
        for (size_t i = 0; i < found.count; ++i) {
            fprintf(out, " %s=%s", found.items[i].name, found.items[i].version);
            REQUIRE(sc_pkg_resolution_find(&found, found.items[i].name) == &found.items[i]);
        }
        REQUIRE(fclose(out) == 0);
        const char *result = strchr(c->answer, '>');
        REQUIRE(result != nullptr);
        require_text(c->text, got.data, result + 1);
        REQUIRE(ok && err[0] == '\0');
        free(got.data);
        sc_pkg_resolution_destroy(&found);
    }
    free(copy);
    remove_tree(dir);
}

static void check(const char *dir, FILE *queries, FILE *answers, const Case *c) {
    fprintf(queries, "%s.\n", c->text);
    fprintf(answers, "%s\n", c->answer);
    require_result(dir, c);
}

/* ==== Limits ==== */

/* `count` packages, where each needs the next. */
static void check_chain(const char *dir, FILE *queries, FILE *answers, size_t count, const char *message) {
    Blob text = {}, answer = {};
    FILE *in = open_memstream(&text.data, &text.size), *out = open_memstream(&answer.data, &answer.size);
    REQUIRE(in != nullptr && out != nullptr);
    fputs("r|n000|*|0|pure\n", in);
    for (size_t i = 0; i < count; ++i) {
        fprintf(in, "p|n%03zu|0\nv|1.0.0|-\n", i);
        if (i + 1 < count) fprintf(in, "d|n%03zu|*\n", i + 1);
        if (message == nullptr || i + 1 < count) fprintf(out, "n%03zu ", i);
    }
    fputs(message == nullptr ? ">" : "> !packages", out);
    for (size_t i = 0; message == nullptr && i < count; ++i) fprintf(out, " n%03zu=1.0.0", i);
    REQUIRE(fclose(in) == 0 && fclose(out) == 0);
    check(dir, queries, answers, &(Case){ text.data, answer.data, message });
    free(text.data);
    free(answer.data);
}

/* Every pair of the `a` versions of a package but the last and the `b` versions of
 * the next fails, which takes (a - 1) * (b + 1) steps back. The last of `a` is good. */
static void check_steps(const char *dir, FILE *queries, FILE *answers, size_t a, size_t b, const char *message) {
    Blob text = {};
    FILE *in = open_memstream(&text.data, &text.size);
    REQUIRE(in != nullptr);
    fputs("r|a|*|0|pure\np|a|0\n", in);
    for (size_t i = a; i-- > 0;) fprintf(in, "v|1.%zu.0|-\n%s", i, i > 0 ? "d|b|*\n" : "");
    fputs("p|b|0\n", in);
    for (size_t i = b; i-- > 0;) fprintf(in, "v|1.%zu.0|-\nd|c|=9.9.9\n", i);
    fputs("p|c|0\nv|1.0.0|-\n", in);
    REQUIRE(fclose(in) == 0);
    check(dir, queries, answers, &(Case){ text.data, message == nullptr ? "a b c > a=1.0.0" : "a b c > !backtracks", message });
    free(text.data);
}

/* A conflict between the first requirement on a package and the last of `count`. */
static void check_compared(const char *dir, FILE *queries, FILE *answers, size_t count, const char *answer, const char *message) {
    Blob text = {};
    FILE *in = open_memstream(&text.data, &text.size);
    REQUIRE(in != nullptr);
    fputs("r|a|^1|0|pure\n", in);
    for (size_t i = 2; i < count; ++i) fputs("r|a|*|0|pure\n", in);
    fputs("r|a|^2|0|pure\np|a|0\nv|2.0.0|-\nv|1.0.0|-\n", in);
    REQUIRE(fclose(in) == 0);
    check(dir, queries, answers, &(Case){ text.data, answer, message });
    free(text.data);
}

/* A message longer than the 511 bytes that resolve.c keeps of it. */
static void check_long(const char *dir, FILE *queries, FILE *answers) {
    static constexpr size_t KEPT = 511;
    char wants[2][300], text[1024], answer[1024], message[1024];
    for (size_t i = 0; i < 2; ++i) {
        int n = snprintf(wants[i], sizeof wants[i], "^%zu", i + 1);
        for (size_t k = 0; k < 25; ++k) n += snprintf(wants[i] + n, sizeof wants[i] - (size_t)n, ", >=1.0.0");
    }
    snprintf(text, sizeof text, "r|a|%s|0|pure\nr|a|%s|0|pure\np|a|0\nv|2.0.0|-\nv|1.0.0|-\n", wants[0], wants[1]);
    snprintf(answer, sizeof answer, "a > !conflict a '%s' '%s'", wants[0], wants[1]);
    int n = snprintf(message, sizeof message, "unsatisfiable version conflict for package 'a': 'root' requires '%s' and 'root' requires '%s'",
                     wants[0], wants[1]);
    REQUIRE(n > (int)KEPT && (size_t)n < sizeof message);
    message[KEPT] = '\0';
    check(dir, queries, answers, &(Case){ text, answer, message });
}

ResolveCounts selfhost_resolve_cases(const char *dir, FILE *queries, FILE *answers) {
    ResolveCounts counts = {};
    for (size_t i = 0; i < LENGTH(CASES); ++i) {
        check(dir, queries, answers, &CASES[i]);
        if (CASES[i].message == nullptr) ++counts.solved;
        else ++counts.failed;
    }
    check_chain(dir, queries, answers, 256, nullptr);
    check_chain(dir, queries, answers, 257, "registry package count exceeds limit (256)");
    check_steps(dir, queries, answers, 64, 64, nullptr);
    check_steps(dir, queries, answers, 65, 63, "dependency solver exceeded backtrack limit (4096)");
    check_compared(dir, queries, answers, 64, "a > !conflict a '^1' '^2'",
                   "unsatisfiable version conflict for package 'a': 'root' requires '^1' and 'root' requires '^2'");
    check_compared(dir, queries, answers, 65, "a > !nothing", "unable to satisfy registry dependency constraints");
    check_long(dir, queries, answers);
    counts.limits = 4;
    return counts;
}
