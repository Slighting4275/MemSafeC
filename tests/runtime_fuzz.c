#define _POSIX_C_SOURCE 200809L

#include "test_process.h"

#include <errno.h>
#include <inttypes.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>

typedef enum Outcome { COMPLETE, TRAP, REJECT } Outcome;
typedef enum Scenario {
    SLICE_READ, SLICE_READ_PAST_END, SLICE_WRITE, SLICE_WRITE_PAST_END,
    ARENA_RESET_REUSE, ARENA_FREE_REUSE, ARENA_RESET_STALE, ARENA_FREE_STALE,
    OWNED_CLEANUP, OWNED_MOVE_READ, OWNED_SKIP_INIT,
    ARRAY_READ_LAST, ARRAY_READ_PAST_END, ARRAY_WRITE_LAST, ARRAY_WRITE_PAST_END,
    SCENARIO_COUNT,
} Scenario;

typedef struct Oracle {
    Outcome outcome;
    const char *diagnostic;
    char output[80];
    char argument[2];
} Oracle;

typedef struct Backend {
    const char *flag;
    const char *name;
    int trap;
    const char *trap_message;
} Backend;

#if defined(__aarch64__)
#define NATIVE_TARGET "--target=aarch64-linux-gnu"
#define NATIVE_TRAP SIGTRAP
#else
#define NATIVE_TARGET "--target=x86_64-linux-gnu"
#define NATIVE_TRAP SIGILL
#endif

static const Backend BACKENDS[] = {
    { "--backend=filcc", "filc", SIGTRAP, "llvm trap intrinsic" },
    { "--backend=native", "native", NATIVE_TRAP, nullptr },
};

/* SplitMix64 lets each case be reproduced independently of earlier cases. */
static uint64_t draw(uint64_t *state) {
    uint64_t x = (*state += UINT64_C(0x9e3779b97f4a7c15));
    x = (x ^ (x >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    x = (x ^ (x >> 27)) * UINT64_C(0x94d049bb133111eb);
    return x ^ (x >> 31);
}

static void generate_slice(FILE *file, Scenario scenario, uint64_t state, bool edge, Oracle *oracle) {
    unsigned start = 1 + draw(&state) % 3;
    unsigned extent = 1 + draw(&state) % 6;
    unsigned bias = draw(&state) % 200;
    unsigned value = 300 + draw(&state) % 500;
    bool outside = scenario == SLICE_READ_PAST_END || scenario == SLICE_WRITE_PAST_END;
    bool write = scenario == SLICE_WRITE || scenario == SLICE_WRITE_PAST_END;
    unsigned index = outside ? extent : extent - 1;
    if (!edge) index = outside ? extent + draw(&state) % (9 - extent) : draw(&state) % extent;
    oracle->argument[0] = (char)('0' + index);
    fprintf(file,
        "#include <stddef.h>\n"
        "int main(int argc, char *argv[]) {\n"
        "    if (argc != 2) return 2;\n"
        "    size_t index = (size_t)(argv[1][0] - '0');\n"
        "    int data[12] = {};\n"
        "    for (size_t i = 0; i < 12; ++i) data[i] = %u + (int)i;\n"
        "    sc_print(\"before\\n\");\n"
        "    {\n        %sint[_Slice] view = data[%u..%u];\n",
        bias, write ? "" : "const ", start, start + extent);
    if (write && outside) {
        /* A later read could supply its own trap and mask a missed write check. */
        fprintf(file, "        view[index] = %u;\n    }\n", value);
    } else if (write) {
        fprintf(file,
            "        view[index] = %u;\n        sc_print_i64(view[index]);\n    }\n"
            "    if (data[%u] != %u || data[%u] != %u) return 3;\n",
            value, start - 1, bias + start - 1, start + extent, bias + start + extent);
    } else {
        fputs("        sc_print_i64(view[index]);\n    }\n", file);
    }
    fputs("    sc_print(\"\\nafter\\n\");\n    return 0;\n}\n", file);

    /* Invalid indices still point into the initialized backing array. A
     * missing logical slice check cannot pass just by hitting unmapped memory. */
    if (outside) {
        oracle->outcome = TRAP;
        strcpy(oracle->output, "before\n");
    } else {
        snprintf(oracle->output, sizeof oracle->output, "before\n%u\nafter\n",
                 write ? value : bias + start + index);
    }
}

static void generate_arena(FILE *file, Scenario scenario, uint64_t state, Oracle *oracle) {
    unsigned index = draw(&state) % 8;
    unsigned old = 1 + draw(&state) % 200;
    unsigned fresh = 201 + draw(&state) % 55;
    bool reset = scenario == ARENA_RESET_REUSE || scenario == ARENA_RESET_STALE;
    bool stale = scenario == ARENA_RESET_STALE || scenario == ARENA_FREE_STALE;
    fprintf(file,
        "#include <stdint.h>\n"
        "struct Buffer { uint8_t bytes[8]; };\n"
        "int main(void) {\n"
        "    arena A {\n"
        "        struct Buffer *old = arena_alloc(A, struct Buffer);\n"
        "        old->bytes[%u] = %u;\n"
        "        const uint8_t[_Slice] view = old->bytes[%u..%u];\n"
        "        sc_print_u64(view[0]);\n        sc_print(\"\\n\");\n"
        "        arena %s A;\n", index, old, index, index + 1, reset ? "reset" : "free");
    if (stale) {
        fputs("        return view[0];\n    }\n}\n", file);
        oracle->outcome = REJECT;
        oracle->diagnostic = "SC0406";
    } else {
        if (!reset) fputs("        arena B {\n", file);
        fprintf(file,
            "            struct Buffer *fresh = arena_alloc(%s, struct Buffer);\n"
            "            if (fresh->bytes[%u] != 0) return 4;\n"
            "            fresh->bytes[%u] = %u;\n"
            "            sc_print_u64(fresh->bytes[%u]);\n"
            "            sc_print(\"\\n\");\n", reset ? "A" : "B", index, index, fresh, index);
        if (!reset) fputs("        }\n", file);
        fputs("    }\n    return 0;\n}\n", file);
        snprintf(oracle->output, sizeof oracle->output, "%u\n%u\n", old, fresh);
    }
}

static void generate_array(FILE *file, Scenario scenario, uint64_t state, Oracle *oracle) {
    unsigned pairs = 1 + draw(&state) % 4;
    unsigned extent = 2 * pairs + 1;
    unsigned bias = 1 + draw(&state) % 200;
    unsigned value = 300 + draw(&state) % 500;
    bool outside = scenario == ARRAY_READ_PAST_END || scenario == ARRAY_WRITE_PAST_END;
    bool write = scenario == ARRAY_WRITE_LAST || scenario == ARRAY_WRITE_PAST_END;
    unsigned index = outside ? extent : extent - 1;
    oracle->argument[0] = (char)('0' + index);
    fprintf(file,
        "#include <stddef.h>\n"
        "struct Buffer { int data[sizeof(char) + 2 * %u]; int sentinel; };\n"
        "int main(int argc, char *argv[]) {\n"
        "    if (argc != 2) return 2;\n"
        "    size_t index = (size_t)(argv[1][0] - '0');\n"
        "    struct Buffer buffer = {};\n"
        "    buffer.sentinel = 1234;\n"
        "    for (size_t i = 0; i < %u; ++i) buffer.data[i] = %u + (int)i;\n"
        "    sc_print(\"before\\n\");\n", pairs, extent, bias);
    /* The first invalid index reaches the sentinel in the same record.
     * Omit the follow-up read for writes that must trap. */
    if (write) fprintf(file, "    buffer.data[index] = %u;\n", value);
    if (!write || !outside) fputs("    sc_print_i64(buffer.data[index]);\n", file);
    fputs("    if (buffer.sentinel != 1234) return 3;\n"
          "    sc_print(\"\\nafter\\n\");\n    return 0;\n}\n", file);
    if (outside) {
        oracle->outcome = TRAP;
        strcpy(oracle->output, "before\n");
    } else {
        snprintf(oracle->output, sizeof oracle->output, "before\n%u\nafter\n", write ? value : bias + index);
    }
}

static void generate_owner(FILE *file, Scenario scenario, uint64_t state, Oracle *oracle) {
    unsigned first = 1 + draw(&state) % 200;
    unsigned second = 201 + draw(&state) % 200;
    fputs(
        "[[sc::drop(clean)]] struct Token { int value; };\n"
        "static void clean(struct Token *t) { sc_print_i64(t->value); sc_print(\"\\n\"); }\n"
        "int main(void) {\n", file);
    if (scenario == OWNED_SKIP_INIT) {
        fprintf(file, "    goto done;\n    struct Token first = {%u};\ndone:\n    return 0;\n}\n", first);
        oracle->outcome = REJECT;
        oracle->diagnostic = "SC0221";
        return;
    }

    fprintf(file, "    {\n        struct Token first = {%u};\n        struct Token moved = first;\n", first);
    if (scenario == OWNED_MOVE_READ) {
        fputs("        return first.value;\n    }\n}\n", file);
        oracle->outcome = REJECT;
        oracle->diagnostic = "SC0302";
    } else {
        fprintf(file,
            "        { struct Token next = {%u}; goto done; }\n"
            "    }\ndone:\n    sc_print(\"done\\n\");\n    return 0;\n}\n", second);
        snprintf(oracle->output, sizeof oracle->output, "%u\n%u\ndone\n", second, first);
    }
}

static void generate(FILE *file, Scenario scenario, uint64_t seed, uint64_t index, Oracle *oracle) {
    uint64_t state = seed ^ (index * UINT64_C(0xd1342543de82ef95));
    if (scenario <= SLICE_WRITE_PAST_END) generate_slice(file, scenario, state, index / SCENARIO_COUNT % 2 == 0, oracle);
    else if (scenario <= ARENA_FREE_STALE) generate_arena(file, scenario, state, oracle);
    else if (scenario <= OWNED_SKIP_INIT) generate_owner(file, scenario, state, oracle);
    else generate_array(file, scenario, state, oracle);
}

static bool same_output(Blob got, const char *expected) {
    return got.size == strlen(expected) && memcmp(got.data, expected, got.size) == 0;
}

typedef struct Attempt {
    Result build, run;
    bool launched;
    bool match;
} Attempt;

static Attempt exercise(const char *compiler, const Backend *backend, const Oracle *oracle,
                        const char *source, const char *executable, const char *emitted) {
    Attempt a = {};
    a.build = run_command_options((const char *const[]){ compiler, "build", "--no-review", backend->flag,
        NATIVE_TARGET, "-o", executable, source, nullptr }, (RunOptions){ .seconds = 30, .null_stdin = true });
    if (oracle->outcome == REJECT) {
        char expected[32];
        snprintf(expected, sizeof expected, "error[%s]:", oracle->diagnostic);
        const char *first_error = strstr(a.build.err.data, "error[");
        a.match = a.build.status == 1 && first_error != nullptr &&
            strncmp(first_error, expected, strlen(expected)) == 0 &&
            access(executable, F_OK) != 0 && access(emitted, F_OK) != 0;
        return a;
    }
    if (a.build.status != 0 || a.build.err.size != 0) return a;
    a.launched = true;
    const char *argument = oracle->argument[0] != '\0' ? oracle->argument : nullptr;
    a.run = run_command_options((const char *const[]){ executable, argument, nullptr },
                                (RunOptions){ .seconds = 5, .null_stdin = true });
    if (oracle->outcome == TRAP) {
        a.match = a.run.status == -backend->trap && same_output(a.run.out, oracle->output) &&
            (backend->trap_message == nullptr ? a.run.err.size == 0 :
             strstr(a.run.err.data, backend->trap_message) != nullptr);
    } else {
        a.match = a.run.status == 0 && a.run.err.size == 0 && same_output(a.run.out, oracle->output);
    }
    return a;
}

static void record_result(FILE *report, const char *label, Result result) {
    fprintf(report, "%s status %d\nstdout (%zu bytes)\n", label, result.status, result.out.size);
    fwrite(result.out.data, 1, result.out.size, report);
    fprintf(report, "\nstderr (%zu bytes)\n", result.err.size);
    fwrite(result.err.data, 1, result.err.size, report);
    fputs("\n", report);
}

static bool parse_number(const char *text, uint64_t *value) {
    if (text[0] < '0' || text[0] > '9') return false;
    char *end;
    errno = 0;
    uintmax_t number = strtoumax(text, &end, 10);
    if (errno != 0 || *end != '\0' || number > UINT64_MAX) return false;
    *value = (uint64_t)number;
    return true;
}

int main(int argc, char **argv) {
    uint64_t seed = 0, count = 132, first = 0;
    if (argc < 2 || argc > 5 || (argc > 2 && !parse_number(argv[2], &seed)) ||
        (argc > 3 && (!parse_number(argv[3], &count) || count == 0)) ||
        (argc > 4 && !parse_number(argv[4], &first)) || first > UINT64_MAX - (count - 1)) {
        fputs("Usage: runtime_fuzz COMPILER [SEED [COUNT [FIRST_CASE]]]\n", stderr);
        return 2;
    }
    REQUIRE(setrlimit(RLIMIT_CORE, &(struct rlimit){ 0, 0 }) == 0);
    REQUIRE(setenv("SC_BACKEND_WERROR", "1", 1) == 0 && setenv("LC_ALL", "C", 1) == 0);
    char work[] = "build/runtime-fuzz.XXXXXX";
    REQUIRE(mkdtemp(work) != nullptr);
    char source[128], report_path[128];
    snprintf(source, sizeof source, "%s/case.sc", work);
    snprintf(report_path, sizeof report_path, "%s/replay.txt", work);
    uint64_t counts[3] = {};

    for (uint64_t i = 0; i < count; ++i) {
        uint64_t index = first + i;
        Oracle oracle = {};
        FILE *input = fopen(source, "w");
        REQUIRE(input != nullptr);
        generate(input, (Scenario)(index % SCENARIO_COUNT), seed, index, &oracle);
        REQUIRE(!ferror(input) && fclose(input) == 0);

        Attempt attempts[sizeof BACKENDS / sizeof *BACKENDS] = {};
        bool matched = true;
        for (size_t b = 0; b < sizeof BACKENDS / sizeof *BACKENDS; ++b) {
            char executable[128], emitted[128];
            snprintf(executable, sizeof executable, "%s/%s", work, BACKENDS[b].name);
            snprintf(emitted, sizeof emitted, "%s/%s.c", work, BACKENDS[b].name);
            attempts[b] = exercise(argv[1], &BACKENDS[b], &oracle, source, executable, emitted);
            matched &= attempts[b].match;
        }
        if (!matched) {
            FILE *report = fopen(report_path, "w");
            REQUIRE(report != nullptr);
            static const char *const outcomes[] = { "complete", "trap", "reject" };
            fprintf(report, "seed %" PRIu64 ", case %" PRIu64 ", outcome %s, diagnostic %s, input %s\n",
                    seed, index, outcomes[oracle.outcome], oracle.diagnostic == nullptr ? "" : oracle.diagnostic,
                    oracle.argument);
            fprintf(report, "Expected stdout\n%s\n", oracle.output);
            for (size_t b = 0; b < sizeof BACKENDS / sizeof *BACKENDS; ++b) {
                fprintf(report, "\n%s (%s)\n", BACKENDS[b].name, attempts[b].match ? "pass" : "fail");
                record_result(report, "Build", attempts[b].build);
                if (attempts[b].launched) record_result(report, "Run", attempts[b].run);
            }
            REQUIRE(!ferror(report) && fclose(report) == 0);
            fprintf(stderr, "FAIL runtime differential fuzz seed %" PRIu64 ", case %" PRIu64
                    "\nSaved %s and %s\nReplay: make fuzz-runtime SC_RUNTIME_FUZZ_SEED=%" PRIu64
                    " SC_RUNTIME_FUZZ_COUNT=1 SC_RUNTIME_FUZZ_START=%" PRIu64 "\n",
                    seed, index, source, report_path, seed, index);
            return 1;
        }

        ++counts[oracle.outcome];
        for (size_t b = 0; b < sizeof BACKENDS / sizeof *BACKENDS; ++b) {
            char executable[128], emitted[128];
            snprintf(executable, sizeof executable, "%s/%s", work, BACKENDS[b].name);
            snprintf(emitted, sizeof emitted, "%s/%s.c", work, BACKENDS[b].name);
            REQUIRE(unlink(executable) == 0 || errno == ENOENT);
            REQUIRE(unlink(emitted) == 0 || errno == ENOENT);
            free_result(attempts[b].build);
            if (attempts[b].launched) free_result(attempts[b].run);
        }
    }
    REQUIRE(unlink(source) == 0 && rmdir(work) == 0);
    printf("PASS runtime differential fuzz seed %" PRIu64 ", cases %" PRIu64 "..%" PRIu64
           " (%" PRIu64 " completed, %" PRIu64 " trapped, %" PRIu64 " rejected) on Fil-C and native\n",
           seed, first, first + count - 1, counts[COMPLETE], counts[TRAP], counts[REJECT]);
    return 0;
}
