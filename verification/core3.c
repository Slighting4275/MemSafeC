#define _POSIX_C_SOURCE 200809L

#include "test_process.h"

#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>

enum { CELLS = 4 };
typedef struct Object {
    uint32_t values[CELLS];
    unsigned initialized;
    bool alive;
} Object;

typedef struct View { size_t start, length; } View;
typedef enum ReadStatus { READ_OK, READ_BOUNDS, READ_UNINITIALIZED, READ_EXPIRED } ReadStatus;
typedef struct Read { uint32_t value; ReadStatus status; } Read;

static Read read_view(const Object *object, View view, size_t index) {
    if (!object->alive) return (Read){ .status = READ_EXPIRED };
    if (view.start > CELLS || view.length > CELLS - view.start || index >= view.length)
        return (Read){ .status = READ_BOUNDS };
    const size_t element = view.start + index;
    if ((object->initialized & (1u << element)) == 0) return (Read){ .status = READ_UNINITIALIZED };
    return (Read){ .value = object->values[element], .status = READ_OK };
}

static const char SOURCE[] =
    "#include <stdint.h>\n"
    "struct Box { uint32_t cells[4]; };\n"
    "static uint32_t probe(uint32_t i) {\n"
    "    arena A {\n"
    "        struct Box *p = arena_alloc(A, struct Box);\n"
    "        p->cells[2u] = 19u;\n"
    "        defer { sc_print(\"outer\\n\"); }\n"
    "        {\n"
    "            defer { sc_print(\"inner\\n\"); }\n"
    "            const uint32_t[_Slice] s = p->cells[1u..3u];\n"
    "            return s[i];\n"
    "        }\n"
    "    }\n"
    "    return 0;\n"
    "}\n"
    "int main(int argc, char **argv) {\n"
    "    (void)argv[0];\n"
    "    sc_print(\"start\\n\");\n"
    "    sc_print_u64(probe((uint32_t)argc - 1u));\n"
    "    sc_print(\"\\n\");\n"
    "    return 23;\n"
    "}\n";

static bool reference(unsigned input, char *trace, size_t capacity) {
    Object object = { .initialized = (1u << CELLS) - 1u, .alive = true };
    object.values[2] = 19;
    const View view = { .start = 1, .length = 2 };
    const Read value = read_view(&object, view, input);
    if (value.status != READ_OK) {
        REQUIRE(value.status == READ_BOUNDS);
        snprintf(trace, capacity, "start\n");
        return false;
    }

    /* The two declarations push outer, then inner. A return captures the
     * scalar value and unwinds the lexical stack before printing that value. */
    const char *const pending[] = { "outer\n", "inner\n" };
    snprintf(trace, capacity, "start\n%s%s%" PRIu32 "\n", pending[1], pending[0], value.value);
    object.alive = false;
    REQUIRE(read_view(&object, view, input).status == READ_EXPIRED);
    return true;
}

int main(int argc, char **argv) {
    REQUIRE(argc == 2);
    REQUIRE(setrlimit(RLIMIT_CORE, &(struct rlimit){ 0, 0 }) == 0);
    const Object uninitialized = { .alive = true };
    REQUIRE(read_view(&uninitialized, (View){0, CELLS}, 1).status == READ_UNINITIALIZED);
    char dir[] = "build/core3.XXXXXX";
    REQUIRE(mkdtemp(dir) != nullptr);
    char source[128];
    snprintf(source, sizeof source, "%s/probe.sc", dir);
    FILE *file = fopen(source, "w");
    REQUIRE(file != nullptr && fputs(SOURCE, file) >= 0 && fclose(file) == 0);
    struct {
        const char *name, *option, *retain;
        TestRunner runner;
    } const backends[] = {
        { "filc", "--backend=filcc", nullptr, TEST_RUN_FILC },
        { "native-checked", "--backend=native", "--retain-bounds-checks", TEST_RUN_DIRECT },
        { "native-optimized", "--backend=native", nullptr, TEST_RUN_DIRECT },
    };
    for (size_t i = 0; i < sizeof backends / sizeof backends[0]; ++i) {
        char executable[128];
        snprintf(executable, sizeof executable, "%s/%s", dir, backends[i].name);
        Result build = run_command_timeout((const char *const[]){
            argv[1], "build", backends[i].option, "-o", executable, source, backends[i].retain, nullptr,
        }, 30);
        if (build.status != 0) fprintf(stderr, "%s%s", build.out.data, build.err.data);
        REQUIRE(build.status == 0);
        free_result(build);
        const char *run[5] = { executable };
        for (unsigned input = 0; input < 4; ++input) {
            char trace[64];
            const bool returns = reference(input, trace, sizeof trace);
            const char *diag = returns ? nullptr : target_trap_message(backends[i].runner);
            Result result = run_target(backends[i].runner, run, (RunOptions){ .seconds = 10, .null_stdin = true });
            if (result.status != (returns ? 23 : target_trap_status(backends[i].runner)) ||
                result.out.size != strlen(trace) || memcmp(result.out.data, trace, result.out.size) != 0 ||
                (diag == nullptr ? result.err.size != 0 : strstr(result.err.data, diag) == nullptr)) {
                fprintf(stderr, "%s input %u expected %s, got status %d\n%s%s", executable, input,
                        trace, result.status, result.out.data, result.err.data);
                return EXIT_FAILURE;
            }
            free_result(result);
            run[input + 1] = "arg";
        }
    }
    puts("PASS Core 3 reference parity: 12 initialized record/slice executions, 6 traps, exact lexical cleanup trace");
}
