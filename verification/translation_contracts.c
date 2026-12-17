#define _POSIX_C_SOURCE 200809L
#include "test_process.h"

#include <stdlib.h>
#include <unistd.h>

enum { ACCEPT = 0, REJECT = 1, UNSUPPORTED = 2 };

typedef struct Case {
    const char *name, *before, *after;
    int status;
} Case;

#define HEADER "tv-lir-v1 x86_64-linux-gnu first-fold "
static const char memory[] =
    HEADER "1 10\n"
    "ARG 1 0 0\nSLOT 2 2 0\nCONST 3 8 0\nADD 4 2 3\nCOPY 5 4 0\n"
    "CONST 6 4294967296 0\nSTORE 2 6 0\nSTORE 5 6 0\nSTORE 5 1 0\n"
    "LOAD 7 2 0\nLOAD 8 4 0\nSUB 9 8 7\nRET 9\n";
static const char arithmetic[] =
    HEADER "1 8\n"
    "ARG 1 0 0\nCONST 2 4294967296 0\nCONST 3 32 0\n"
    "MUL 4 1 2\nMUL 5 2 1\nSUB 6 4 5\nSHR 7 2 3\nRET 7\n";
static const char equivalent[] =
    HEADER "1 7\n"
    "ARG 1 0 0\nCONST 2 1 0\nCONST 3 32 0\nSHL 4 2 3\n"
    "SUB 5 1 4\nCOPY 6 5 0\nRET 6\n";
static const char trap[] = HEADER "1 1\nTRAP\n";
static const char return_one[] = HEADER "1 2\nCONST 1 1 0\nRET 1\n";
static const char invalid[] = HEADER "1 2\nTRAP\nCONST 1 1 0\n";
static const char unsupported[] = "unsupported\n";

static const Case cases[] = {
    { "disjoint stores, last write, address copy and shift", memory, equivalent, ACCEPT },
    { "word wrap, dual scaling and fixed unsigned shift", arithmetic, return_one, ACCEPT },
    { "private update before trap is unobservable", HEADER "1 3\n"
        "SLOT 1 1 0\nARG 2 0 0\nSTORE 1 2 0\nTRAP\n", trap, ACCEPT },
    { "one-past capability without dereference", HEADER "1 4\n"
        "SLOT 1 1 0\nCONST 2 8 0\nADD 3 1 2\nTRAP\n", trap, ACCEPT },
    { "return versus trap", trap, return_one, REJECT },
    { "argument domain mismatch", trap, HEADER "0 1\nTRAP\n", REJECT },
    { "uninitialized local read", HEADER "1 3\nSLOT 1 1 0\nLOAD 2 1 0\nTRAP\n", trap, REJECT },
    { "one-past dereference", HEADER "1 5\nSLOT 1 1 0\nCONST 2 8 0\n"
        "ADD 3 1 2\nLOAD 4 3 0\nTRAP\n", trap, REJECT },
    { "misaligned local store", HEADER "1 4\nSLOT 1 2 0\nCONST 2 1 0\n"
        "ADD 3 1 2\nSTORE 3 2 0\nTRAP\n", trap, REJECT },
    { "symbolic local offset", HEADER "1 4\nSLOT 1 1 0\nARG 2 0 0\n"
        "ADD 3 1 2\nTRAP\n", trap, UNSUPPORTED },
    { "out-of-range shift amount", HEADER "1 4\nARG 1 0 0\nCONST 2 64 0\n"
        "SHL 3 1 2\nRET 3\n", trap, UNSUPPORTED },
    { "operation following terminal", invalid, trap, REJECT },
    { "input invalid takes precedence over output unsupported", invalid, unsupported, REJECT },
    { "output invalid takes precedence over input unsupported", unsupported, invalid, REJECT },
    { "full Word64 literal", HEADER "1 3\nCONST 1 18446744073709551615 0\nRET 1\n",
      HEADER "1 3\nCONST 2 18446744073709551615 0\nRET 2\n", ACCEPT },
    { "one past the decimal Word64 maximum", HEADER "1 2\nCONST 1 18446744073709551616 0\nRET 1\n", trap, REJECT },
    { "decimal leading zero", HEADER "1 2\nCONST 1 01 0\nRET 1\n", return_one, REJECT },
    { "header tag must be a complete token", "tv-lir-v1x86_64-linux-gnu first-fold 1 1\nTRAP\n", trap, REJECT },
    { "separator bytes remain valid", HEADER "1\t2\n \tCONST\t1 1\t0 \r\n\tRET 1 \r\n", return_one, ACCEPT },
};
#undef HEADER

static void put(const char *path, const char *input) {
    FILE *file = fopen(path, "wb");
    REQUIRE(file != nullptr && fputs(input, file) >= 0 && fclose(file) == 0);
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    char directory[] = "build/translation-contracts.XXXXXX";
    REQUIRE(mkdtemp(directory) != nullptr);
    char before[sizeof directory + sizeof "/before.lir"], after[sizeof directory + sizeof "/after.lir"];
    REQUIRE(snprintf(before, sizeof before, "%s/before.lir", directory) > 0);
    REQUIRE(snprintf(after, sizeof after, "%s/after.lir", directory) > 0);
    const char *const command[] = { argv[1], before, after, nullptr };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        put(before, cases[i].before);
        put(after, cases[i].after);
        Result result = run_command_timeout(command, 10);
        if (result.status != cases[i].status)
            fprintf(stderr, "%s: expected %d, received %d\n%s%s", cases[i].name, cases[i].status,
                    result.status, result.out.data, result.err.data);
        REQUIRE(result.status == cases[i].status);
        free_result(result);
    }
    REQUIRE(unlink(before) == 0 && unlink(after) == 0 && rmdir(directory) == 0);
    printf("PASS %zu executable validator contract cases\n", sizeof cases / sizeof cases[0]);
}
