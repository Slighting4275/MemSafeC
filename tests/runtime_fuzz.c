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

typedef enum ControlScenario {
    TAG_DISPATCH, TAG_FALLTHROUGH, TAG_UNPROVEN_VARIANT,
    ARENA_BRANCH_REFRESH, ARENA_BRANCH_STALE,
    OWNER_BRANCH_CLEANUP, OWNER_BRANCH_OVERWRITE, OWNER_BRANCH_READ,
    SLICE_ASSIGN_VALID, SLICE_ASSIGN_TRAP, SLICE_CALL_VALID, SLICE_CALL_TRAP,
    CONTROL_SCENARIO_COUNT,
} ControlScenario;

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
    const char *extra_flag;
} Backend;

#if defined(__aarch64__)
#define NATIVE_TARGET "--target=aarch64-linux-gnu"
#define NATIVE_TRAP SIGTRAP
#else
#define NATIVE_TARGET "--target=x86_64-linux-gnu"
#define NATIVE_TRAP SIGILL
#endif

static const Backend BACKENDS[] = {
    { "--backend=filcc", "filc", SIGTRAP, "llvm trap intrinsic", nullptr },
    { "--backend=native", "native", NATIVE_TRAP, nullptr, nullptr },
    { "--backend=native", "native-checked", NATIVE_TRAP, nullptr, "--retain-bounds-checks" },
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

static void argument_main(FILE *file) {
    fputs("int main(int argc, char *argv[]) {\n"
          "    if (argc != 2) return 2;\n"
          "    int choice = argv[1][0] - '0';\n", file);
}

static void generate_tagged_switch(FILE *file, ControlScenario scenario, uint64_t *state,
                                   uint64_t round, Oracle *oracle) {
    unsigned first = 1 + draw(state) % 200;
    unsigned second = 201 + draw(state) % 200;
    unsigned choice = round % (scenario == TAG_DISPATCH ? 3 : 2);
    oracle->argument[0] = (char)('0' + choice);
    fputs("enum Kind { FIRST, SECOND, OTHER };\n"
          "[[sc::tagged_by(tag)]] struct Value { enum Kind tag; union {\n"
          "    [[sc::when(FIRST)]] int first; [[sc::when(SECOND)]] int second;\n"
          "}; };\n", file);
    fputs("static void display(const struct Value *value) {\n"
          "    switch (value->tag) {\n"
          "    default: sc_print(\"default\\n\"); break;\n"
          "    case _Generic(value->tag, enum Kind: FIRST):\n", file);
    if (scenario == TAG_DISPATCH) {
        fputs("        sc_print_i64(value->first); break;\n"
              "    case _Generic(value->tag, enum Kind: SECOND):\n"
              "        sc_print_i64(value->second); break;\n", file);
        if (choice == 2) strcpy(oracle->output, "default\n");
        else snprintf(oracle->output, sizeof oracle->output, "%u", choice == 0 ? first : second);
    } else if (scenario == TAG_FALLTHROUGH) {
        fputs("        sc_print_i64(value->first); [[fallthrough]];\n"
              "    case _Generic(value->tag, enum Kind: SECOND):\n"
              "        sc_print(\"joined\\n\"); break;\n", file);
        if (choice == 0) snprintf(oracle->output, sizeof oracle->output, "%ujoined\n", first);
        else strcpy(oracle->output, "joined\n");
    } else {
        if (round % 2 != 0) fputs("        sc_print(\"before\\n\"); [[fallthrough]];\n", file);
        fputs("    case _Generic(value->tag, enum Kind: SECOND):\n"
              "        sc_print_i64(value->second); break;\n", file);
        oracle->outcome = REJECT;
        oracle->diagnostic = "SC0504";
    }
    fputs("    }\n}\n", file);
    argument_main(file);
    fprintf(file, "    struct Value value = { .tag = FIRST, .first = %u };\n"
                  "    if (choice == 1) value = (struct Value){ .tag = SECOND, .second = %u };\n"
                  "    if (choice == 2) value = (struct Value){ .tag = OTHER };\n"
                  "    display(&value);\n    return 0;\n}\n", first, second);
}

static void generate_arena_branch(FILE *file, ControlScenario scenario, uint64_t *state,
                                  uint64_t round, Oracle *oracle) {
    unsigned original = 1 + draw(state) % 100;
    unsigned after_reset = 101 + draw(state) % 100;
    unsigned common = 201 + draw(state) % 100;
    bool reset = round % 2 != 0;
    oracle->argument[0] = reset ? '1' : '0';
    fputs("struct Buffer { int cells[4]; };\n", file);
    argument_main(file);
    fprintf(file, "    arena A {\n"
                  "        struct Buffer *original = arena_alloc(A, struct Buffer);\n"
                  "        original->cells[0] = %u;\n"
                  "        const int[_Slice] view = original->cells[0..4];\n"
                  "        if (choice != 0) {\n            arena reset A;\n", original);
    if (scenario == ARENA_BRANCH_STALE) {
        fputs("        }\n        return view[0];\n    }\n}\n", file);
        oracle->outcome = REJECT;
        oracle->diagnostic = "SC0406";
        return;
    }
    fprintf(file, "            struct Buffer *fresh = arena_alloc(A, struct Buffer);\n"
                  "            fresh->cells[0] = %u;\n"
                  "            view = fresh->cells[0..4];\n"
                  "        }\n"
                  "        sc_print_i64(view[0]);\n"
                  "        struct Buffer *common = arena_alloc(A, struct Buffer);\n"
                  "        common->cells[0] = %u;\n"
                  "        sc_print(\"\\n\"); sc_print_i64(common->cells[0]); sc_print(\"\\n\");\n"
                  "    }\n    return 0;\n}\n", after_reset, common);
    snprintf(oracle->output, sizeof oracle->output, "%u\n%u\n", reset ? after_reset : original, common);
}

static void generate_owner_branch(FILE *file, ControlScenario scenario, uint64_t *state,
                                  uint64_t round, Oracle *oracle) {
    unsigned original = 1 + draw(state) % 100;
    unsigned sibling = 101 + draw(state) % 100;
    unsigned replacement = 201 + draw(state) % 100;
    bool move = round % 2 != 0;
    oracle->argument[0] = move ? '1' : '0';
    fputs("[[sc::drop(clean)]] struct Token { int value; };\n"
          "static void clean(struct Token *t) { sc_print_i64(t->value); sc_print(\"\\n\"); }\n", file);
    argument_main(file);
    fprintf(file, "    struct Token first = {%u};\n"
                  "    struct Token sibling = {%u};\n"
                  "    if (choice != 0) { struct Token moved = first; (void)moved; }\n", original, sibling);
    switch (scenario) {
        case OWNER_BRANCH_READ:
            fputs("    return first.value;\n}\n", file);
            oracle->outcome = REJECT;
            oracle->diagnostic = "SC0302";
            return;
        case OWNER_BRANCH_OVERWRITE:
            fprintf(file, "    sc_print(\"join\\n\");\n"
                          "    first = (struct Token){%u};\n", replacement);
            if (move) snprintf(oracle->output, sizeof oracle->output, "%u\njoin\n%u\n%u\n", original, sibling, replacement);
            else snprintf(oracle->output, sizeof oracle->output, "join\n%u\n%u\n%u\n", original, sibling, replacement);
            break;
        default:
            fputs("    sc_print(\"join\\n\");\n", file);
            if (move) snprintf(oracle->output, sizeof oracle->output, "%u\njoin\n%u\n", original, sibling);
            else snprintf(oracle->output, sizeof oracle->output, "join\n%u\n%u\n", sibling, original);
            break;
    }
    fputs("    return 0;\n}\n", file);
}

static void generate_slice_loop(FILE *file, ControlScenario scenario, uint64_t *state,
                                uint64_t round, Oracle *oracle) {
    bool trap = scenario == SLICE_ASSIGN_TRAP || scenario == SLICE_CALL_TRAP;
    bool call = scenario == SLICE_CALL_VALID || scenario == SLICE_CALL_TRAP;
    bool write = round % 2 != 0;
    bool replace = trap || round % 4 < 2;
    unsigned pivot = 1 + draw(state) % 3;
    unsigned bias = 1 + draw(state) % 100;
    unsigned replacement_bias = 101 + draw(state) % 100;
    unsigned shortened = trap ? pivot : pivot + 1;
    oracle->argument[0] = replace ? '1' : '0';
    fputs("#include <stddef.h>\n", file);
    if (call) {
        fprintf(file, "static void set_view(%sint[_Slice] *out, %sint[_Slice] replacement) {\n"
                      "    *out = replacement;\n}\n", write ? "" : "const ", write ? "" : "const ");
    }
    argument_main(file);
    fprintf(file, "    int original[6] = {}; int replacement[6] = {};\n"
                  "    for (size_t j = 0; j < 6; ++j) {\n"
                  "        original[j] = %u + (int)j; replacement[j] = %u + (int)j;\n"
                  "    }\n"
                  "    %sint[_Slice] view = original[0..6];\n"
                  "    %sint[_Slice] short_view = replacement[0..%u];\n"
                  "    sc_print(\"before\\n\");\n"
                  "    for (size_t i = 0; i < view.len; ++i) {\n"
                  "        if (i == %u && choice != 0) { %s }\n",
                  bias, replacement_bias, write ? "" : "const ", write ? "" : "const ", shortened, pivot,
                  call ? "set_view(&view, short_view);" : "view = short_view;");
    /* The invalid index is still in the backing array. A write-trap case has
     * no later read from this view that could hide a missing write check. */
    if (write) fputs("        view[i] = 400 + (int)i;\n        sc_print_u64(i);\n", file);
    else fputs("        sc_print_i64(view[i]);\n", file);
    fputs("        sc_print(\"\\n\");\n    }\n", file);
    if (write && !trap) {
        fprintf(file, "    sc_print_i64(original[%u]); sc_print(\"\\n\");\n"
                      "    sc_print_i64(replacement[%u]); sc_print(\"\\n\");\n", pivot, pivot);
    }
    fputs("    sc_print(\"after\\n\");\n    return 0;\n}\n", file);
    strcpy(oracle->output, "before\n");
    unsigned completed = replace ? shortened : 6;
    size_t at = strlen(oracle->output);
    for (unsigned i = 0; i < completed; ++i) {
        unsigned value = write ? i : i + (replace && i >= pivot ? replacement_bias : bias);
        at += (size_t)snprintf(oracle->output + at, sizeof oracle->output - at, "%u\n", value);
    }
    if (trap) oracle->outcome = TRAP;
    else if (write) snprintf(oracle->output + at, sizeof oracle->output - at, "%u\n%u\nafter\n",
                             pivot + (replace ? bias : 400), pivot + (replace ? 400 : replacement_bias));
    else strcpy(oracle->output + at, "after\n");
}

static void generate_control(FILE *file, uint64_t seed, uint64_t index, Oracle *oracle) {
    uint64_t state = seed ^ (index * UINT64_C(0xd1342543de82ef95));
    ControlScenario scenario = (ControlScenario)(index % CONTROL_SCENARIO_COUNT);
    uint64_t round = index / CONTROL_SCENARIO_COUNT;
    if (scenario <= TAG_UNPROVEN_VARIANT) generate_tagged_switch(file, scenario, &state, round, oracle);
    else if (scenario <= ARENA_BRANCH_STALE) generate_arena_branch(file, scenario, &state, round, oracle);
    else if (scenario <= OWNER_BRANCH_READ) generate_owner_branch(file, scenario, &state, round, oracle);
    else generate_slice_loop(file, scenario, &state, round, oracle);
}

typedef struct LifetimeCase {
    bool out_parameter, nested, refresh;
    unsigned resets, original, fallback, replacement;
} LifetimeCase;

typedef struct ArenaBorrow {
    unsigned generation, value;
} ArenaBorrow;

enum { STATIC_GENERATION, FIRST_ARENA_GENERATION };

/* Model a concrete path using only generations and values. A conditional
 * store that does not execute leaves the borrow's generation intact. */
static ArenaBorrow lifetime_path(LifetimeCase test, unsigned choice, unsigned *generation) {
    ArenaBorrow view = { *generation, test.original };
    if (test.out_parameter && choice == 0) view = (ArenaBorrow){ STATIC_GENERATION, 0 };
    if (choice < 2) return view;

    *generation += test.resets;
    ArenaBorrow fallback = { *generation, test.fallback };
    ArenaBorrow replacement = { *generation, test.replacement };
    bool replace = choice % 2 != 0;
    if (test.out_parameter) {
        if (test.refresh) view = fallback;
        if (replace) view = replacement;
    } else if (test.refresh) {
        view = replace ? replacement : fallback;
    }
    return view;
}

static void lifetime_oracle(LifetimeCase test, unsigned input, Oracle *oracle) {
    /* Every branch combination is reachable. A stale borrow on any path
     * requires a compile-time diagnostic, regardless of the replay input. */
    ArenaBorrow selected = {};
    for (unsigned choice = 0; choice < 4; ++choice) {
        unsigned generation = FIRST_ARENA_GENERATION;
        ArenaBorrow view = lifetime_path(test, choice, &generation);
        if (view.generation != STATIC_GENERATION && view.generation != generation) {
            oracle->outcome = REJECT;
            oracle->diagnostic = "SC0406";
        }
        if (choice == input) selected = view;
    }
    oracle->argument[0] = (char)('0' + input);
    if (oracle->outcome == COMPLETE) snprintf(oracle->output, sizeof oracle->output, "%u\n", selected.value);
}

static void generate_lifetime(FILE *file, FILE *helper, uint64_t seed, uint64_t index, Oracle *oracle) {
    /* Adjacent cases share the program shape, input, and values. Only the
     * refresh of the saved borrow differs between the two programs. */
    uint64_t pair = index / 2;
    uint64_t state = seed ^ (pair * UINT64_C(0xd1342543de82ef95));
    LifetimeCase test = {
        .out_parameter = pair % 2 != 0,
        .nested = pair / 2 % 2 != 0,
        .refresh = index % 2 == 0,
    };
    test.resets = 1 + draw(&state) % 3;
    test.original = 1 + draw(&state) % 100;
    test.fallback = 101 + draw(&state) % 100;
    test.replacement = 201 + draw(&state) % 100;
    lifetime_oracle(test, pair / 4 % 4, oracle);

    const char *view_type = test.nested ? "struct Holder" : "const int[_Slice]";
    const char *view = test.nested ? "view.inner.values" : "view";
    if (test.nested) {
        fputs("struct View { const int[_Slice] values; };\n"
              "struct Holder { struct View inner; };\n", file);
    }
    if (test.out_parameter) {
        fprintf(file, "static const int stable[1] = {0};\n"
                      "void transfer(%s *out, const int[_Slice] input, bool replace);\n", view_type);
        fprintf(helper, "void transfer(%s *out, const int[_Slice] input, bool replace) {\n"
                        "    if (replace) %s = input[0..1];\n}\n",
                view_type, test.nested ? "out->inner.values" : "*out");
    } else {
        const char *parameters = "const int[_Slice] first, const int[_Slice] second, bool replace";
        fprintf(file, "%s transfer(%s);\n", view_type, parameters);
        fprintf(helper, "%s transfer(%s) {\n"
                        "    const int[_Slice] chosen = first;\n"
                        "    if (replace) chosen = second;\n"
                        "    return %s;\n}\n", view_type, parameters,
                test.nested ? "(struct Holder){{chosen[0..1]}}" : "chosen[0..1]");
    }
    fputs("struct Buffer { int data[3]; };\n", file);
    argument_main(file);
    fprintf(file, "    bool replace = choice %% 2 != 0;\n"
                  "    arena A {\n"
                  "        struct Buffer *old = arena_alloc(A, struct Buffer);\n"
                  "        old->data[0] = %u;\n", test.original);
    if (test.out_parameter) {
        /* The first helper call is the only way the saved borrow can acquire
         * the old arena's generation. The branch that skips it keeps static storage. */
        fprintf(file, "        %s view = %s;\n"
                      "        transfer(&view, old->data[0..2], choice != 0);\n",
                view_type, test.nested ? "{{stable[0..1]}}" : "stable[0..1]");
    } else {
        fprintf(file, "        %s view = transfer(old->data[0..2], old->data[0..2], false);\n", view_type);
    }
    fputs("        if (choice >= 2) {\n", file);
    for (unsigned i = 0; i < test.resets; ++i) fputs("            arena reset A;\n", file);
    fprintf(file, "            struct Buffer *fresh = arena_alloc(A, struct Buffer);\n"
                  "            fresh->data[0] = %u;\n"
                  "            fresh->data[1] = %u;\n", test.fallback, test.replacement);
    if (test.out_parameter) {
        if (test.refresh) fprintf(file, "            %s = fresh->data[0..1];\n", view);
        fputs("            transfer(&view, fresh->data[1..3], replace);\n", file);
    } else {
        fprintf(file, "            %stransfer(fresh->data[0..2], fresh->data[1..3], replace);\n",
                test.refresh ? "view = " : "(void)");
    }
    fprintf(file, "        }\n        sc_print_i64(%s[0]);\n"
                  "        sc_print(\"\\n\");\n"
                  "    }\n    return 0;\n}\n", view);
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
                        const char *source, const char *helper, const char *executable, const char *emitted) {
    Attempt a = {};
    const char *const required[] = { compiler, "build", "--no-review", backend->flag, NATIVE_TARGET,
                                     "-o", executable, source };
    constexpr size_t required_count = sizeof required / sizeof *required;
    const char *command[required_count + 3];
    memcpy(command, required, sizeof required);
    size_t next = required_count;
    if (helper != nullptr) command[next++] = helper;
    if (backend->extra_flag != nullptr) command[next++] = backend->extra_flag;
    command[next] = nullptr;
    a.build = run_command_options(command, (RunOptions){ .seconds = 30, .null_stdin = true });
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
    bool control_flow = argc > 2 && strcmp(argv[2], "--control-flow") == 0;
    bool lifetime = argc > 2 && strcmp(argv[2], "--lifetime") == 0;
    const char *suite = lifetime ? "lifetime" : control_flow ? "control-flow" : "baseline";
    int pos = control_flow || lifetime ? 3 : 2;
    if (argc < 2 || argc > pos + 3 || (argc > pos && !parse_number(argv[pos], &seed)) ||
        (argc > pos + 1 && (!parse_number(argv[pos + 1], &count) || count == 0)) ||
        (argc > pos + 2 && !parse_number(argv[pos + 2], &first)) || first > UINT64_MAX - (count - 1)) {
        fputs("Usage: runtime_fuzz COMPILER [--control-flow|--lifetime] [SEED [COUNT [FIRST_CASE]]]\n", stderr);
        return 2;
    }
    REQUIRE(setrlimit(RLIMIT_CORE, &(struct rlimit){ 0, 0 }) == 0);
    REQUIRE(setenv("SC_BACKEND_WERROR", "1", 1) == 0 && setenv("LC_ALL", "C", 1) == 0);
    char work[] = "build/runtime-fuzz.XXXXXX";
    REQUIRE(mkdtemp(work) != nullptr);
    char source[128], helper[128], report_path[128];
    snprintf(source, sizeof source, "%s/case.sc", work);
    snprintf(helper, sizeof helper, "%s/helper.sc", work);
    snprintf(report_path, sizeof report_path, "%s/replay.txt", work);
    uint64_t counts[3] = {};
    size_t backend_count = control_flow || lifetime ? sizeof BACKENDS / sizeof *BACKENDS : 2;

    for (uint64_t i = 0; i < count; ++i) {
        uint64_t index = first + i;
        Oracle oracle = {};
        FILE *input = fopen(source, "w");
        REQUIRE(input != nullptr);
        if (lifetime) {
            FILE *support = fopen(helper, "w");
            REQUIRE(support != nullptr);
            generate_lifetime(input, support, seed, index, &oracle);
            REQUIRE(!ferror(support) && fclose(support) == 0);
        } else if (control_flow) generate_control(input, seed, index, &oracle);
        else generate(input, (Scenario)(index % SCENARIO_COUNT), seed, index, &oracle);
        REQUIRE(!ferror(input) && fclose(input) == 0);

        Attempt attempts[sizeof BACKENDS / sizeof *BACKENDS] = {};
        bool matched = true;
        for (size_t b = 0; b < backend_count; ++b) {
            char executable[128], emitted[128];
            snprintf(executable, sizeof executable, "%s/%s", work, BACKENDS[b].name);
            snprintf(emitted, sizeof emitted, "%s/%s.c", work, BACKENDS[b].name);
            attempts[b] = exercise(argv[1], &BACKENDS[b], &oracle, source, lifetime ? helper : nullptr,
                                   executable, emitted);
            matched &= attempts[b].match;
        }
        if (!matched) {
            FILE *report = fopen(report_path, "w");
            REQUIRE(report != nullptr);
            static const char *const outcomes[] = { "complete", "trap", "reject" };
            fprintf(report, "suite %s, seed %" PRIu64 ", case %" PRIu64 ", outcome %s, diagnostic %s, input %s\n",
                    suite, seed, index, outcomes[oracle.outcome],
                    oracle.diagnostic == nullptr ? "" : oracle.diagnostic, oracle.argument);
            fprintf(report, "Expected stdout\n%s\n", oracle.output);
            for (size_t b = 0; b < backend_count; ++b) {
                fprintf(report, "\n%s (%s)\n", BACKENDS[b].name, attempts[b].match ? "pass" : "fail");
                record_result(report, "Build", attempts[b].build);
                if (attempts[b].launched) record_result(report, "Run", attempts[b].run);
            }
            REQUIRE(!ferror(report) && fclose(report) == 0);
            fprintf(stderr, "FAIL %s differential fuzz seed %" PRIu64 ", case %" PRIu64 "\nSaved %s",
                    suite, seed, index, source);
            if (lifetime) fprintf(stderr, ", %s", helper);
            fprintf(stderr, " and %s\nReplay: make fuzz-runtime SC_RUNTIME_FUZZ_SUITE=%s SC_RUNTIME_FUZZ_SEED=%" PRIu64
                    " SC_RUNTIME_FUZZ_COUNT=1 SC_RUNTIME_FUZZ_START=%" PRIu64 "\n", report_path, suite, seed, index);
            return 1;
        }

        ++counts[oracle.outcome];
        for (size_t b = 0; b < backend_count; ++b) {
            char executable[128], emitted[128];
            snprintf(executable, sizeof executable, "%s/%s", work, BACKENDS[b].name);
            snprintf(emitted, sizeof emitted, "%s/%s.c", work, BACKENDS[b].name);
            REQUIRE(unlink(executable) == 0 || errno == ENOENT);
            REQUIRE(unlink(emitted) == 0 || errno == ENOENT);
            free_result(attempts[b].build);
            if (attempts[b].launched) free_result(attempts[b].run);
        }
    }
    REQUIRE(!lifetime || unlink(helper) == 0);
    REQUIRE(unlink(source) == 0 && rmdir(work) == 0);
    printf("PASS %s differential fuzz seed %" PRIu64 ", cases %" PRIu64 "..%" PRIu64
           " (%" PRIu64 " completed, %" PRIu64 " trapped, %" PRIu64 " rejected) on %s\n",
           lifetime || control_flow ? suite : "runtime", seed, first, first + count - 1,
           counts[COMPLETE], counts[TRAP], counts[REJECT],
           backend_count == 3 ? "Fil-C, optimized native, and native with retained checks" : "Fil-C and native");
    return 0;
}
