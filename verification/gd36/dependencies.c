#include "test_process.h"
#include <stdlib.h>
#include <string.h>

/* Check the actual compile/link recipes. Incidental .new.d files name a
 * temporary target and retain only the last unit of multi-source builds. */
static const char *build;

static Result probe(const char *target, const char *flags, const char *input) {
    return run_command((const char *[]){"env", "-u", "MAKEFLAGS", "-u", "MFLAGS",
        "make", flags, build, target, input ? "-W" : nullptr, input, nullptr});
}

static void require_change(const char *target, const char *path) {
    Result r = probe(target, "-q", path);
    if (r.status != 1) fprintf(stderr, "%s stale after change to %s\n", target, path);
    REQUIRE(r.status == 1);
    free_result(r);
}

/* Only simple project-relative paths occur in the pinned commands. */
static void normalize(char *path) {
    char *up;
    while ((up = strstr(path, "/../"))) {
        char *parent = up;
        while (parent > path && parent[-1] != '/') parent--;
        REQUIRE(parent < up);
        memmove(parent, up + 4, strlen(up + 4) + 1);
    }
    REQUIRE(*path && *path != '/' && !strstr(path, "../"));
}

static void edge(const char *database, const char *target, const char *path) {
    char key[512];
    int len = snprintf(key, sizeof key, "\n%s:", target);
    REQUIRE(len > 0 && (size_t)len < sizeof key);
    for (const char *line = strstr(database, key); line; line = strstr(line + len, key)) {
        const char *stop = strchr(line + len, '\n');
        REQUIRE(stop);
        size_t size = strlen(path);
        for (const char *p = line + len; p < stop; ) {
            p += strspn(p, " \t");
            size_t n = strcspn(p, " \t\n");
            if (n==1 && *p=='|') break;
            if (n == size && !memcmp(p, path, n)) return;
            p += n;
        }
    }
    fprintf(stderr, "missing prerequisite %s of %s\n", path, target);
    exit(1);
}

static unsigned check_list(const char *database, const char *target, char *list) {
    unsigned count = 0;
    const char *delim = " \t\n\\";
    for (char *p = strtok(list, delim); p; p = strtok(nullptr, delim)) {
        normalize(p);
        edge(database, target, p);
        count++;
    }
    REQUIRE(count);
    return count;
}


/* The release object rules either compile src/F.c or preprocess it
 * first into obj-release/F.i. Recompute includes independently of any
 * saved .d contents using the pinned release preprocessing options. */
static void object(const char *database, const char *target, const char *name) {
    edge(database, target, name);
    const char *unit = strstr(name, "/obj-release/");
    REQUIRE(unit);
    char source[512], intermediate[512], key[1100];
    int n = snprintf(source, sizeof source, "src/%s", unit + strlen("/obj-release/"));
    REQUIRE(n > 2 && (size_t)n < sizeof source);
    source[n-1] = 'c';
    size_t length = strlen(name);
    REQUIRE(length && length < sizeof intermediate);
    strcpy(intermediate, name);
    intermediate[length-1] = 'i';
    n = snprintf(key, sizeof key, "\n%s: %s", name, intermediate);
    REQUIRE(n > 0 && (size_t)n < sizeof key);
    const char *input = name;
    if (strstr(database, key)) {
        edge(database, name, intermediate);
        input = intermediate;
    }
    Blob list = command_output((const char *[]) {"/opt/fil/bin/filcc", "-std=c23",
        "-Wall", "-Wextra", "-Werror", "-O2", "-g", "-fdebug-compilation-dir=.",
        "-Isrc", "-Iinclude", "-MM", source, nullptr});
    char *start = strchr(list.data, ':');
    REQUIRE(start);
    check_list(database, input, start + 1);
    free(list.data);
}

static unsigned audit(const char *target) {
    Result db = probe(target, "-qp", nullptr);
    REQUIRE(!db.status);
    Result plan = probe(target, "-Bn", nullptr);
    REQUIRE(!plan.status);
    char match[256];
    int len = snprintf(match, sizeof match, " -o %s.new.", target);
    REQUIRE(len > 0 && (size_t)len < sizeof match);
    char *line = strstr(plan.out.data, match);
    REQUIRE(line && !strstr(line + len, match));
    while (line > plan.out.data && line[-1] != '\n') line--;
    line[strcspn(line, "\n")] = 0;
    const char *args[128] = {"/opt/fil/bin/filcc", "-MM", "-MT", "inputs"};
    char *objects[128];
    size_t n = 4, links = 0, units = 0;
    char *p = strtok(line, " ");
    REQUIRE(p && !strcmp(p, args[0]));
    while ((p = strtok(nullptr, " ")) && strcmp(p, "&&")) {
        if (!strcmp(p, "-o")) {
            REQUIRE(strtok(nullptr, " "));
            continue;
        }
        if (!strcmp(p, "-MP") || !strcmp(p, "-MMD")) continue;
        const char *suffix = strrchr(p, '.');
        if (suffix && !strcmp(suffix, ".o")) {
            REQUIRE(links < sizeof objects / sizeof *objects);
            objects[links++] = p;
            continue;
        }
        if (suffix && !strcmp(suffix, ".c")) units++;
        REQUIRE(n + 1 < sizeof args / sizeof *args);
        args[n++] = p;
    }
    REQUIRE(p && units);
    for (size_t j = 0; j < links; j++) object(db.out.data, target, objects[j]);
    Blob list = command_output(args);
    size_t rows = 0;
    for (p = list.data; (p = strstr(p, "inputs:")); p += 7) {
        memset(p, ' ', 7);
        rows++;
    }
    REQUIRE(rows == units);
    unsigned count = check_list(db.out.data, target, list.data);
    free(list.data);
    free_result(plan);
    free_result(db);
    printf("%s %zu units, %u input checks, %zu linked object chains\n", target, units, count, links);
    return count;
}

int main(int argc, char **argv) {
    REQUIRE(argc > 2);
    build = argv[1];
    for (int i = 2; i < argc; i++) {
        const char *target = argv[i];
        audit(target);
        if (strstr(target, "gd37_check") || strstr(target, "gd38_check") || strstr(target, "gd39_check") || strstr(target, "gd40_check") || strstr(target, "gd41_check") || strstr(target, "gd42_check") || strstr(target, "gd43_check") || strstr(target, "gd44_check")) {
            static const char *const sources[]={
                "src/front/pp.c", "src/front/token.h", "src/front/lex.c", "src/tools/bindgen.c",
                "src/common/intern.c", "src/common/intern.h", "src/common/arena.c", "src/common/arena.h",
                "src/common/span.c", "src/common/span.h", "src/common/diag.c", "src/common/diag.h",
                "verification/gd37/source.sha256"
            };
            for (size_t j=0;j<sizeof sources/sizeof *sources;j++) require_change(target,sources[j]);
        }
        if (strstr(target, "gd34_") && !strstr(target, "gd34_replay") &&
            !strstr(target, "gd34_extract")) require_change(target, "src/tools/bindgen.c");
        if (strstr(target, "gd35_descriptors")) require_change(target, "src/front/token.h");
        if (strstr(target, "gd35_observe") || strstr(target, "gd35_orders") ||
            strstr(target, "gd35_control")) {
            require_change(target, "src/tools/bindgen.c");
            require_change(target, "src/front/pp.c");
            require_change(target, "verification/gd35/physical.h.patch");
            require_change(target, "verification/gd35/subject.inc.patch");
            require_change(target, "verification/gd34/events.h");
        }
    }
}
