#define _XOPEN_SOURCE 700
#include "test_process.h"
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static const char guard[] = "./build/tests/storage_guard";

static int phase(const char *mode, const char *sentinel) {
    const char *scratch = getenv("MEMSAFEC_SCRATCH");
    REQUIRE(scratch && !chdir(scratch));
    REQUIRE(umask(0077) == 0027);
    if (!strcmp(mode, "empty")) return 0;
    if (!strcmp(mode, "unmarked")) {
        write_file("zero", "");
        return 0;
    }
    REQUIRE(!mkdir("nested", 0700));
    REQUIRE(!symlink(sentinel, "nested/link"));
    write_file("nested/data", "temporary\n");
    write_file(".evidence-retained", "");
    if (!strcmp(mode, "git")) write_file(".git", "protected");
    puts("evidence outside scratch");
    return !strcmp(mode, "failure") ? 17 : 0;
}

int main(int argc, char **argv) {
    if (argc == 3) return phase(argv[1], argv[2]);
    char path[] = "build/tests/guard-test.XXXXXX";
    char base[PATH_MAX], sentinel[PATH_MAX], log[PATH_MAX];
    REQUIRE(mkdtemp(path) && realpath(path, base));
    REQUIRE(snprintf(sentinel, sizeof sentinel, "%s/sentinel", base) < PATH_MAX);
    write_file(sentinel, "preserve");
    umask(0027);
    const struct { const char *mode; int status; } cases[] = {
        {"refused", 125}, {"empty", 0}, {"success", 0}, {"unmarked", 125},
        {"failure", 17}, {"git", 125}
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        const char *mode = cases[i].mode;
        REQUIRE(snprintf(log, sizeof log, "%s/%s", base, mode) < PATH_MAX);
        Result r = run_command((const char *[]){guard, i ? "1" : "99999999", log,
                                               argv[0], mode, sentinel, nullptr});
        REQUIRE(r.status == cases[i].status);
        free_result(r);
        Blob record = read_file(log);
        printf("%s\n%s", mode, record.data);
        char *scratch = strstr(record.data, "scratch=");
        if (i == 0) {
            REQUIRE(!scratch && strstr(record.data, "refused before launch"));
        } else {
            REQUIRE(scratch && strstr(record.data, "sampled_peak_delta="));
            if (i == 2) REQUIRE(strstr(record.data, "evidence outside scratch"));
            scratch += strlen("scratch=");
            scratch[strcspn(scratch, " ")] = 0;
            REQUIRE(!strncmp(scratch, log, strlen(log)) &&
                    !strncmp(scratch + strlen(log), ".scratch.", 9));
            if (cases[i].status == 0) {
                REQUIRE(access(scratch, F_OK) && errno == ENOENT);
            } else {
                char cwd[PATH_MAX];
                REQUIRE(getcwd(cwd, sizeof cwd) && !chdir(scratch));
                if (i == 3) REQUIRE(!unlink("zero"));
                else {
                    if (i == 5) REQUIRE(!unlink(".git"));
                    REQUIRE(!unlink("nested/data") && !unlink("nested/link") &&
                            !rmdir("nested") && !unlink(".evidence-retained"));
                }
                REQUIRE(!chdir(cwd) && !rmdir(scratch));
            }
        }
        free(record.data);
        REQUIRE(!unlink(log));
    }
    Result reuse = run_command((const char *[]){guard, "1", sentinel, argv[0],
                                               "empty", sentinel, nullptr});
    REQUIRE(reuse.status == 125);
    free_result(reuse);
    Blob preserved = read_file(sentinel);
    REQUIRE(!strcmp(preserved.data, "preserve"));
    free(preserved.data);
    REQUIRE(!unlink(sentinel) && !rmdir(base));
    puts("storage guard checks passed");
}
