#define _POSIX_C_SOURCE 200809L

#include "test_process.h"

#include <stdlib.h>
#include <string.h>

enum { SLOTS = 8, FIELDS = 2, LOANS = 4 };
typedef struct Place { unsigned slot, field; } Place;
typedef struct Loan { Place place; bool live, exclusive; unsigned parent; } Loan;
typedef struct Machine {
    unsigned value[SLOTS][FIELDS];
    Loan loans[LOANS];
    FILE *trace;
} Machine;

static bool same_place(Place left, Place right) {
    return left.slot == right.slot && left.field == right.field;
}

static bool suspended(const Machine *state, unsigned index) {
    for (unsigned i = 0; i < LOANS; ++i) {
        if (state->loans[i].live && state->loans[i].parent == index) return true;
    }
    return false;
}

static bool borrow(Machine *state, unsigned index, Place place, bool exclusive, unsigned parent) {
    if (state->loans[index].live || state->value[place.slot][place.field] == 0) return false;
    if (parent != LOANS) {
        if (!state->loans[parent].live || suspended(state, parent) ||
            !same_place(place, state->loans[parent].place) ||
            (exclusive && !state->loans[parent].exclusive)) return false;
    }
    for (unsigned i = 0; i < LOANS; ++i) {
        const Loan loan = state->loans[i];
        if (i != parent && loan.live && !suspended(state, i) && same_place(loan.place, place) &&
            (exclusive || loan.exclusive)) return false;
    }
    state->loans[index] = (Loan){ place, true, exclusive, parent };
    return true;
}

static bool release(Machine *state, unsigned index) {
    if (!state->loans[index].live || suspended(state, index)) return false;
    state->loans[index].live = false;
    return true;
}

static bool mutate(Machine *state, unsigned index, unsigned value) {
    const Loan loan = state->loans[index];
    if (!loan.live || !loan.exclusive || suspended(state, index) || value == 0) return false;
    state->value[loan.place.slot][loan.place.field] = value;
    return true;
}

static bool exclusively_owned(const Machine *state, Place place) {
    for (size_t i = 0; i < LOANS; ++i) {
        if (state->loans[i].live && same_place(place, state->loans[i].place)) return false;
    }
    return true;
}

static bool move(Machine *state, Place from, Place to, unsigned *old) {
    if (same_place(from, to) || !exclusively_owned(state, from) || !exclusively_owned(state, to) ||
        state->value[from.slot][from.field] == 0) return false;
    *old = state->value[to.slot][to.field];
    state->value[to.slot][to.field] = state->value[from.slot][from.field];
    state->value[from.slot][from.field] = 0;
    return true;
}

static void drop_value(Machine *state, unsigned token) {
    if (token != 0) fprintf(state->trace, "d%u\n", token);
}

static void drop_slot(Machine *state, unsigned slot) {
    for (unsigned field = FIELDS; field > 0; --field) {
        const Place place = { slot, field - 1 };
        REQUIRE(exclusively_owned(state, place));
        drop_value(state, state->value[slot][field - 1]);
        state->value[slot][field - 1] = 0;
    }
}

static void make(Machine *state, unsigned slot, unsigned token) {
    REQUIRE(state->value[slot][0] == 0);
    fprintf(state->trace, "m%u\n", token);
    state->value[slot][0] = token;
}

/* A region and all its ancestors must still be active. The captured epoch
 * of an owning region is invalidated by either reset or exit. */
typedef struct Region { const struct Region *parent; bool active; unsigned epoch, parent_epoch; } Region;
typedef struct RegionRef { const Region *region; unsigned epoch, value; } RegionRef;

static bool live(RegionRef ref) {
    if (ref.epoch != ref.region->epoch) return false;
    for (const Region *r = ref.region; r != nullptr; r = r->parent) {
        if (!r->active || (r->parent != nullptr && r->parent_epoch != r->parent->epoch)) return false;
    }
    return true;
}

static bool can_store(RegionRef ref, const Region *destination) {
    if (!live(ref) || !live((RegionRef){ destination, destination->epoch, 0 })) return false;
    for (const Region *r = destination; r != nullptr; r = r->parent) {
        if (r == ref.region) return true;
    }
    return false;
}

static void reference(FILE *trace, bool consume) {
    Machine m = { .trace = trace };
    const Place owner = { 0, 0 }, callee = { 1, 0 }, temporary = { 2, 0 };
    unsigned old;
    make(&m, owner.slot, 1);
    if (consume) {
        REQUIRE(move(&m, owner, callee, &old) && old == 0);
        drop_slot(&m, callee.slot);
    }

    make(&m, temporary.slot, 2);
    REQUIRE(move(&m, temporary, owner, &old));
    REQUIRE(m.value[owner.slot][owner.field] == 2);
    drop_value(&m, old); /* The replacement is already visible in its destination. */
    REQUIRE(!move(&m, temporary, callee, &old));

    m.value[temporary.slot][0] = 3;
    m.value[temporary.slot][1] = 4;
    REQUIRE(move(&m, temporary, callee, &old) && old == 0);
    drop_slot(&m, callee.slot);
    drop_slot(&m, temporary.slot);

    make(&m, 3, 5);
    make(&m, 4, 6);
    drop_slot(&m, 4);
    drop_slot(&m, 3);

    const Place left = { 5, 0 }, right = { 5, 1 };
    m.value[5][0] = 7;
    m.value[5][1] = 8;
    REQUIRE(borrow(&m, 0, left, true, LOANS));
    REQUIRE(borrow(&m, 1, right, false, LOANS));
    REQUIRE(borrow(&m, 3, right, false, LOANS));
    REQUIRE(!borrow(&m, 2, right, true, LOANS));
    REQUIRE(!borrow(&m, 2, right, true, 1));
    REQUIRE(borrow(&m, 2, left, true, 0));
    REQUIRE(!mutate(&m, 0, 17));
    REQUIRE(!release(&m, 0) && !move(&m, left, temporary, &old));
    REQUIRE(mutate(&m, 2, 9));
    fprintf(trace, "b%u\n", m.value[right.slot][right.field]);
    REQUIRE(!mutate(&m, 1, 21));
    REQUIRE(release(&m, 1) && release(&m, 2) && release(&m, 3));
    fprintf(trace, "b%u\n", m.value[left.slot][left.field]);
    REQUIRE(release(&m, 0));
    m.value[5][1] = 10; /* The shared loan ended at its last use. */
    fprintf(trace, "b%u\n", m.value[right.slot][right.field]);

    Region outer = { .active = true, .epoch = 1 };
    Region inner = { .parent = &outer, .active = true, .epoch = 1, .parent_epoch = outer.epoch };
    RegionRef a = { &outer, outer.epoch, 11 }, b = { &inner, inner.epoch, 12 };
    REQUIRE(can_store(a, &inner) && !can_store(b, &outer));
    fputs("inner\n", trace);
    ++inner.epoch;
    REQUIRE(!live(b) && live(a));
    b = (RegionRef){ &inner, inner.epoch, 13 };
    REQUIRE(live(b));
    fprintf(trace, "a%u\n", b.value);
    inner.active = false;
    REQUIRE(!live(b));
    fprintf(trace, "a%u\n", a.value);
    fputs("outer\n", trace);
    outer.active = false;
    REQUIRE(!live(a));
    outer.active = true;
    inner.active = true;
    ++outer.epoch;
    REQUIRE(!live(b) && !can_store((RegionRef){ &outer, outer.epoch, 14 }, &inner));

    make(&m, 6, 14);
    make(&m, 7, 15);
    unsigned returned = consume ? m.value[7][0] : 0;
    fputs("return inner\n", trace);
    drop_slot(&m, 7);
    if (!consume) returned = m.value[6][0];
    fputs("return outer\n", trace);
    drop_slot(&m, 6);
    fprintf(trace, "a%u\n", returned);
    for (unsigned id = 20; id <= 21; ++id) {
        make(&m, 7, id);
        fputs("loop scope\n", trace);
        drop_slot(&m, 7);
    }
    drop_slot(&m, owner.slot);
}

static const char SOURCE[] =
    "[[sc::drop(clean)]] struct Ticket { int id; };\n"
    "struct Pair { struct Ticket left; struct Ticket right; };\n"
    "struct Fields { int left; int right; };\n"
    "void print_value(int tag, int n) { if (tag == 0) sc_print(\"d\"); else if (tag == 1) sc_print(\"m\"); else if (tag == 2) sc_print(\"b\"); else sc_print(\"a\"); sc_print_i64(n); sc_print(\"\\n\"); }\n"
    "void clean(struct Ticket *t) { print_value(0, t->id); }\n"
    "struct Ticket make(int n) { print_value(1, n); return (struct Ticket){n}; }\n"
    "struct Pair pair(void) { return (struct Pair){{3}, {4}}; }\n"
    "void use(struct Ticket t) { (void)t.id; }\n"
    "void use_both(struct Ticket a, struct Ticket b) { (void)a.id; (void)b.id; }\n"
    "int nested_exit(int early) {\n"
    "    struct Ticket outer = make(14); defer { sc_print(\"return outer\\n\"); }\n"
    "    { struct Ticket inner = make(15); defer { sc_print(\"return inner\\n\"); }\n"
    "      if (early) return inner.id; }\n"
    "    return outer.id;\n"
    "}\n"
    "void leave_loops(void) {\n"
    "    for (int i = 0; i < 3; ++i) {\n"
    "        struct Ticket item = make(20 + i); defer { sc_print(\"loop scope\\n\"); }\n"
    "        if (i == 0) continue;\n"
    "        break;\n"
    "    }\n"
    "}\n"
    "int main(int argc, char **argv) {\n"
    "    (void)argv[0]; struct Ticket current = make(1);\n"
    "    if (argc == 2) use(current);\n"
    "    current = make(2); use(pair().left); use_both(make(5), make(6));\n"
    "    struct Fields f = {7, 8}; int *left = &f.left; const int *right = &f.right;\n"
    "    int *child = &*left; *child = 9; print_value(2, *right);\n"
    "    print_value(2, *left); f.right = 10; print_value(2, f.right);\n"
    "    arena A { int *a = arena_alloc(A, int); *a = 11; defer { sc_print(\"outer\\n\"); }\n"
    "        arena B { int *b = arena_alloc(B, int); *b = 12;\n"
    "            { defer { sc_print(\"inner\\n\"); } }\n"
    "            arena reset B; int *fresh = arena_alloc(B, int); *fresh = 13; print_value(3, *fresh);\n"
    "        } print_value(3, *a);\n"
    "    } print_value(3, nested_exit(argc == 2)); leave_loops(); return 0;\n"
    "}\n";

typedef struct Backend { const char *name, *option, *first, *second; TestRunner runner; } Backend;

static void build_backend(const char *compiler, const Backend *backend, const char *binary, const char *source) {
    const char *const compile[] = { compiler, "build", backend->option, "-o", binary, source,
                                    backend->first, backend->second, nullptr };
    Result build = run_command_timeout(compile, 30);
    if (build.status != 0) fprintf(stderr, "%s\n%s%s", backend->name, build.out.data, build.err.data);
    REQUIRE(build.status == 0);
    free_result(build);
}

static void build_optimized_c23(const char *compiler, const char *binary, const char *source) {
    char emitted[192];
    const int length = snprintf(emitted, sizeof emitted, "%s.c", binary);
    REQUIRE(length > 0 && (size_t)length < sizeof emitted);
    const char *const emit[] = { compiler, "emit-c", "--no-review", "-o", emitted, source, nullptr };
    Result result = run_command_timeout(emit, 30);
    if (result.status != 0) fprintf(stderr, "%s%s", result.out.data, result.err.data);
    REQUIRE(result.status == 0);
    free_result(result);
    const char *const compile[] = { "/opt/fil/bin/filcc", "-std=c23", "-O3", "-fwrapv",
                                    "-Wall", "-Wextra", "-Werror", "-Iinclude", "-Istdlib",
                                    "-o", binary, emitted, nullptr };
    result = run_command_timeout(compile, 30);
    if (result.status != 0) fprintf(stderr, "%s%s", result.out.data, result.err.data);
    REQUIRE(result.status == 0);
    free_result(result);
}

static void compare(const char *compiler, const Backend *backend, const char *dir, const char *source,
                    void (*interpret)(FILE *, bool)) {
    char binary[160];
    snprintf(binary, sizeof binary, "%s/%s", dir, backend->name);
    if (backend->option == nullptr) build_optimized_c23(compiler, binary, source);
    else build_backend(compiler, backend, binary, source);
    for (unsigned consume = 0; consume < 2; ++consume) {
        char *trace = nullptr;
        size_t bytes = 0;
        FILE *out = open_memstream(&trace, &bytes);
        REQUIRE(out != nullptr);
        interpret(out, consume != 0);
        REQUIRE(fclose(out) == 0);
        Result run = run_target(backend->runner, (const char *const[]){ binary, consume ? "move" : nullptr, nullptr },
                                (RunOptions){ .seconds = 25, .null_stdin = true });
        if (run.status != 0 || run.out.size != bytes || memcmp(run.out.data, trace, bytes) != 0 || run.err.size != 0) {
            fprintf(stderr, "%s conditional move=%u expected:\n%sactual (status %d):\n%s%s",
                    backend->name, consume, trace, run.status, run.out.data, run.err.data);
            exit(EXIT_FAILURE);
        }
        free(trace);
        free_result(run);
    }
}

/* Separate from the original Core 4 subject, whose hardware artifacts and
 * trace accounting remain intact. The reference tracks optional owner
 * tokens and their observable destruction, independently of runtime flags. */
static const char FLAG_SOURCE[] =
    "[[sc::drop(clean)]] struct Ticket { int id; };\n"
    "void event(bool drop, int n) { if (drop) sc_print(\"d\"); else sc_print(\"m\"); sc_print_i64(n); sc_print(\"\\n\"); }\n"
    "void clean(struct Ticket *t) { event(true, t->id); }\n"
    "struct Ticket make(int n) { event(false, n); return (struct Ticket){n}; }\n"
    "void use(struct Ticket t) { (void)t.id; }\n"
    "void replace(bool choose) {\n"
    "    struct Ticket t; if (choose) t = make(30);\n"
    "    t = make(31); if (choose) use(t);\n"
    "}\n"
    "void iteration(bool choose) {\n"
    "    for (int i = 0; i < 3; ++i) {\n"
    "        struct Ticket item;\n"
    "        if (i != 1) { item = make(40 + i); if (choose) use(item); }\n"
    "        if (i == 0) continue; if (i == 2) break;\n"
    "    }\n"
    "}\n"
    "void early(bool choose) { struct Ticket item; if (choose) item = make(50); if (choose) return; }\n"
    "int main(int argc, char **argv) { (void)argv[0]; bool choose = argc == 2;\n"
    "    replace(choose); iteration(choose); early(choose); return 0;\n"
    "}\n";

static void flag_reference(FILE *trace, bool consume) {
    Machine state = {.trace = trace};
    if (consume) make(&state, 0, 30);
    unsigned old;
    make(&state, 1, 31);
    REQUIRE(move(&state, (Place){1, 0}, (Place){0, 0}, &old));
    drop_value(&state, old);
    if (consume) {
        unsigned captured;
        REQUIRE(move(&state, (Place){0, 0}, (Place){1, 0}, &captured) && captured == 0);
        drop_slot(&state, 1);
    }
    drop_slot(&state, 0);
    for (unsigned i = 0; i < 3; ++i) {
        if (i != 1) {
            make(&state, 0, 40 + i);
            if (consume) {
                unsigned captured;
                REQUIRE(move(&state, (Place){0, 0}, (Place){1, 0}, &captured) && captured == 0);
                drop_slot(&state, 1);
            }
        }
        drop_slot(&state, 0);
    }
    if (consume) make(&state, 0, 50);
    drop_slot(&state, 0);
}

static void check_flag_traces(const char *compiler, const Backend *backends, size_t count) {
    char dir[] = "build/drop-flag-traces.XXXXXX", source[128];
    REQUIRE(mkdtemp(dir) != nullptr);
    snprintf(source, sizeof source, "%s/flags.sc", dir);
    FILE *out = fopen(source, "w");
    REQUIRE(out != nullptr && fputs(FLAG_SOURCE, out) >= 0 && fclose(out) == 0);
    for (unsigned choose = 0; choose < 2; ++choose) {
        char expected[128];
        snprintf(expected, sizeof expected, "%s/%s.stdout", dir, choose ? "consume" : "retain");
        out = fopen(expected, "w");
        REQUIRE(out != nullptr);
        flag_reference(out, choose != 0);
        REQUIRE(!ferror(out) && fclose(out) == 0);
    }
    for (size_t i = 0; i < count; ++i) compare(compiler, &backends[i], dir, source, flag_reference);
    printf("PASS runtime drop flag traces: %zu matching event traces in %s\n", 2 * count, dir);
}

static void prepare(const char *compiler) {
    const Backend targets[] = {
        { "core4-linux-arm64", "--backend=native", "--target=aarch64-linux-gnu", "--static-syscall", TEST_RUN_DIRECT },
        { "core4-windows.exe", "--backend=native", "--target=x86_64-windows-msvc", nullptr, TEST_RUN_DIRECT },
        { "core4-macos-intel", "--backend=native", "--target=x86_64-macos", nullptr, TEST_RUN_DIRECT },
        { "core4-macos-arm64", "--backend=native", "--target=aarch64-macos", nullptr, TEST_RUN_DIRECT },
    };
    char dir[] = "build/hardware-probes.XXXXXX", source[128], path[128];
    REQUIRE(mkdtemp(dir) != nullptr);
    snprintf(source, sizeof source, "%s/ownership.sc", dir);
    FILE *out = fopen(source, "w");
    REQUIRE(out != nullptr && fputs(SOURCE, out) >= 0 && fclose(out) == 0);
    for (size_t n = 0; n < sizeof targets / sizeof targets[0]; ++n) {
        snprintf(path, sizeof path, "%s/%s", dir, targets[n].name);
        build_backend(compiler, &targets[n], path, source);
    }
    for (unsigned n = 0; n < 2; ++n) {
        snprintf(path, sizeof path, "%s/%s.stdout", dir, n ? "move" : "retain");
        out = fopen(path, "w");
        REQUIRE(out != nullptr);
        reference(out, n != 0);
        REQUIRE(!ferror(out) && fclose(out) == 0);
    }
    printf("Prepared four platform probes and expected traces in %s\n", dir);
}

int main(int argc, char **argv) {
    REQUIRE(argc == 2 || argc == 3);
    if (argc == 3 && strcmp(argv[2], "--prepare") == 0) {
        prepare(argv[1]);
        return 0;
    }
    REQUIRE(argc == 2 || strcmp(argv[2], "--cross") == 0 || strcmp(argv[2], "--drop-flags") == 0);
    const Backend local[] = {
        { "filc", "--backend=filcc", nullptr, nullptr, TEST_RUN_FILC },
        { "c23-filc-O3", nullptr, nullptr, nullptr, TEST_RUN_FILC },
        { "native-retained", "--backend=native", "--retain-bounds-checks", nullptr, TEST_RUN_DIRECT },
        { "native-optimized", "--backend=native", nullptr, nullptr, TEST_RUN_DIRECT },
    };
    const Backend cross[] = {
        { "core4-linux-arm64", "--backend=native", "--target=aarch64-linux-gnu", "--static-syscall", TEST_RUN_QEMU_A64 },
        { "core4-windows.exe", "--backend=native", "--target=x86_64-windows-msvc", nullptr, TEST_RUN_WINE },
    };
    if (argc == 3 && strcmp(argv[2], "--drop-flags") == 0) {
        check_flag_traces(argv[1], local, sizeof local / sizeof local[0]);
        return 0;
    }
    const Backend *backends = argc == 3 ? cross : local;
    const size_t count = argc == 3 ? sizeof cross / sizeof cross[0] : sizeof local / sizeof local[0];
    char dir[] = "build/core4.XXXXXX";
    REQUIRE(mkdtemp(dir) != nullptr);
    char source[128];
    snprintf(source, sizeof source, "%s/ownership.sc", dir);
    FILE *out = fopen(source, "w");
    REQUIRE(out != nullptr && fputs(SOURCE, out) >= 0 && fclose(out) == 0);
    for (size_t i = 0; i < count; ++i) compare(argv[1], &backends[i], dir, source, reference);
    printf("PASS Core 4 ownership and cleanup: %zu matching event traces in %s\n", 2 * count, dir);
}
