#define _POSIX_C_SOURCE 200809L

#include "test_process.h"

#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>

typedef enum IntType { I8, U8, I32, U32 } IntType;
typedef struct Value { uint32_t bits; IntType type; } Value;
typedef enum Outcome { VALUE, DIV_ZERO, OVERFLOW } Outcome;
typedef struct ResultValue { Value value; Outcome outcome; } ResultValue;

typedef enum Op { CONSTANT, SLOT, CAST, ADD, SUB, MUL, DIV, REM, LT, CHOOSE } Op;
typedef struct Expr {
    Op op;
    IntType type;
    uint32_t bits;
    const struct Expr *a, *b, *c;
} Expr;

static int64_t mathematical(Value value) {
    if (value.type == I8 && value.bits >= 128) return (int64_t)value.bits - 256;
    if (value.type == I32 && value.bits > INT32_MAX) return (int64_t)value.bits - INT64_C(4294967296);
    return value.bits;
}

static Value convert(int64_t value, IntType type) {
    uint32_t bits = (uint32_t)value;
    if (type == I8 || type == U8) bits %= 256;
    return (Value){ bits, type };
}

static ResultValue binary(Op op, Value left, Value right, bool trap_overflow) {
    const IntType type = left.type == U32 || right.type == U32 ? U32 : I32;
    int64_t a = mathematical(convert(mathematical(left), type));
    int64_t b = mathematical(convert(mathematical(right), type));
    if ((op == DIV || op == REM) && b == 0) return (ResultValue){ .outcome = DIV_ZERO };
    if ((op == DIV || op == REM) && type == I32 && a == INT32_MIN && b == -1)
        return (ResultValue){ .outcome = OVERFLOW };
    if (type == U32 && op == MUL) {
        const uint32_t product = (uint32_t)((uint64_t)a * (uint64_t)b);
        return (ResultValue){ { product, U32 }, VALUE };
    }
    int64_t result;
    switch (op) {
        case ADD: result = a + b; break;
        case SUB: result = a - b; break;
        case MUL: result = a * b; break;
        case DIV: result = a / b; break;
        case REM: result = a % b; break;
        case LT: return (ResultValue){ { a < b, I32 }, VALUE };
        default: abort();
    }
    if (type == I32 && trap_overflow && (result < INT32_MIN || result > INT32_MAX))
        return (ResultValue){ .outcome = OVERFLOW };
    return (ResultValue){ convert(result, type), VALUE };
}

static ResultValue expression(const Expr *e, const Value slots[3], bool trap_overflow) {
    if (e->op == CONSTANT) return (ResultValue){ { e->bits, e->type }, VALUE };
    if (e->op == SLOT) return (ResultValue){ slots[e->bits], VALUE };
    ResultValue left = expression(e->a, slots, trap_overflow);
    if (left.outcome != VALUE) return left;
    if (e->op == CAST) return (ResultValue){ convert(mathematical(left.value), e->type), VALUE };
    if (e->op == CHOOSE) {
        ResultValue selected = expression(left.value.bits != 0 ? e->b : e->c, slots, trap_overflow);
        if (selected.outcome == VALUE) selected.value = convert(mathematical(selected.value), e->type);
        return selected;
    }
    ResultValue right = expression(e->b, slots, trap_overflow);
    return right.outcome == VALUE ? binary(e->op, left.value, right.value, trap_overflow) : right;
}

typedef enum Command { ASSIGN, BRANCH_ZERO, JUMP, RETURN } Command;
typedef struct Step { Command command; size_t operand; const Expr *expr; } Step;

static ResultValue interpret(const Step *program, size_t count, uint32_t input, bool trap_overflow) {
    Value slots[] = { { input, I32 }, { 0, I32 }, { 0, I32 } };
    size_t pc = 0;
    for (unsigned fuel = 0; fuel < 128; ++fuel) {
        REQUIRE(pc < count);
        const Step step = program[pc++];
        if (step.command == JUMP) {
            pc = step.operand;
            continue;
        }
        ResultValue result = expression(step.expr, slots, trap_overflow);
        if (result.outcome != VALUE || step.command == RETURN) return result;
        if (step.command == BRANCH_ZERO) {
            if (result.value.bits == 0) pc = step.operand;
        } else {
            REQUIRE(step.operand < sizeof slots / sizeof slots[0]);
            slots[step.operand] = convert(mathematical(result.value), slots[step.operand].type);
        }
    }
    fputs("Core 2 fixture exhausted interpreter fuel\n", stderr);
    exit(EXIT_FAILURE);
}

#define E(...) (&(const Expr){ __VA_ARGS__ })
#define C(t, n) E(.op = CONSTANT, .type = t, .bits = n)
#define S(n) E(.op = SLOT, .bits = n)
#define T(t, x) E(.op = CAST, .type = t, .a = x)
#define B(op_, x, y) E(.op = op_, .a = x, .b = y)
#define IF(t, x, y, z) E(.op = CHOOSE, .type = t, .a = x, .b = y, .c = z)
static const Step LOOP[] = {
    { ASSIGN, 1, C(I32, INT32_MAX) },
    { BRANCH_ZERO, 5, B(LT, S(2), S(0)) },
    { ASSIGN, 1, B(ADD, S(1), C(I32, 1)) },
    { ASSIGN, 2, B(ADD, S(2), C(I32, 1)) },
    { JUMP, 1, nullptr },
    { RETURN, 0, S(1) },
};
static const Step DIVISION[] = {
    { RETURN, 0, B(DIV, C(I32, UINT32_C(2147483648)), B(SUB, S(0), C(I32, 1))) },
};
static const Step PROMOTION[] = {
    { RETURN, 0, B(ADD, T(I8, B(ADD, C(I32, 127), S(0))), C(U8, 255)) },
};
static const Step MIXED[] = {
    { RETURN, 0, IF(U32, B(LT, B(SUB, S(0), C(I32, 2)), C(U32, 3)),
                    B(MUL, C(U32, UINT32_MAX), C(U32, 2)), C(I32, UINT32_MAX)) },
};
static const Step ARMS[] = {
    { RETURN, 0, IF(I32, S(0), B(REM, C(I32, UINT32_C(4294967287)), S(0)), C(I32, 42)) },
};
static const Step PRODUCTS[] = {
    { RETURN, 0, B(MUL, C(I32, INT32_MAX), S(0)) },
};

typedef struct Fixture {
    const char *name, *body;
    const Step *program;
    size_t instructions;
} Fixture;
#define FIX(id, text, p) { id, text, p, sizeof p / sizeof p[0] }
static const Fixture FIXTURES[] = {
    FIX("loop", "int32_t value = 2147483647; int32_t i = 0;"
        "while (i < n) { value = value + 1; i = i + 1; } return (uint32_t)value;", LOOP),
    FIX("division", "return (uint32_t)((-2147483647 - 1) / (n - 1));", DIVISION),
    FIX("promotion", "int8_t x = (int8_t)(127 + n); uint8_t y = 255; return (uint32_t)(x + y);", PROMOTION),
    FIX("mixed", "return n - 2 < 3u ? 4294967295u * 2u : -1;", MIXED),
    FIX("arms", "return (uint32_t)(n ? -9 % n : 42);", ARMS),
    FIX("products", "return (uint32_t)(2147483647 * n);", PRODUCTS),
};

typedef struct Backend { const char *name, *option; TestRunner runner; bool retain; } Backend;
static const Backend BACKENDS[] = {
    { "filc", "--backend=filcc", TEST_RUN_FILC, false },
    { "native-retained", "--backend=native", TEST_RUN_DIRECT, true },
    { "native-optimized", "--backend=native", TEST_RUN_DIRECT, false },
};

int main(int argc, char **argv) {
    REQUIRE(argc == 2);
    REQUIRE(setrlimit(RLIMIT_CORE, &(struct rlimit){ 0, 0 }) == 0);
    char dir[] = "build/core2.XXXXXX";
    REQUIRE(mkdtemp(dir) != nullptr);
    size_t cases = 0, traps = 0;
    for (size_t f = 0; f < sizeof FIXTURES / sizeof FIXTURES[0]; ++f) {
        const Fixture fixture = FIXTURES[f];
        char source[128];
        snprintf(source, sizeof source, "%s/%s.sc", dir, fixture.name);
        FILE *file = fopen(source, "w");
        REQUIRE(file != nullptr);
        fprintf(file, "#include <stdint.h>\nstatic uint32_t probe(int32_t n) { %s }\n"
                "int main(int argc, char **argv) { (void)argv[0]; sc_print(\"start\\n\");"
                "sc_print_u64(probe(argc - 1)); sc_print(\"\\n\"); return 23; }\n", fixture.body);
        REQUIRE(!ferror(file) && fclose(file) == 0);
        for (unsigned mode = 0; mode < 2; ++mode) {
            for (size_t b = 0; b < sizeof BACKENDS / sizeof BACKENDS[0]; ++b) {
                const Backend backend = BACKENDS[b];
                char binary_path[128];
                snprintf(binary_path, sizeof binary_path, "%s/%s-%s-%u", dir, fixture.name, backend.name, mode);
                const char *build[9] = { argv[1], "build", backend.option, "-o", binary_path, source };
                size_t next = 6;
                if (backend.retain) build[next++] = "--retain-bounds-checks";
                if (mode != 0) build[next++] = "--trap-overflow";
                Result compiled = run_command_timeout(build, 30);
                if (compiled.status != 0) fprintf(stderr, "%s: %s%s", source, compiled.out.data, compiled.err.data);
                REQUIRE(compiled.status == 0);
                free_result(compiled);
                const char *run[5] = { binary_path };
                for (uint32_t input = 0; input < 4; ++input) {
                    ResultValue expected = interpret(fixture.program, fixture.instructions, input, mode != 0);
                    Result observed = run_target(backend.runner, run, (RunOptions){ .seconds = 10, .null_stdin = true });
                    char output[64] = "start\n";
                    bool ok = expected.outcome == VALUE;
                    if (ok) snprintf(output, sizeof output, "start\n%" PRIu32 "\n",
                                     (uint32_t)mathematical(expected.value));
                    const char *message = ok ? nullptr : target_trap_message(backend.runner);
                    if (observed.status != (ok ? 23 : target_trap_status(backend.runner)) ||
                        observed.out.size != strlen(output) || memcmp(observed.out.data, output, observed.out.size) != 0 ||
                        (message == nullptr ? observed.err.size != 0 : strstr(observed.err.data, message) == nullptr)) {
                        fprintf(stderr, "%s input=%" PRIu32 ": expected %soutcome %d, got status %d\n%s%s",
                                binary_path, input, output, expected.outcome, observed.status,
                                observed.out.data, observed.err.data);
                        exit(EXIT_FAILURE);
                    }
                    free_result(observed);
                    ++cases;
                    traps += !ok;
                    run[input + 1] = "arg";
                }
            }
        }
    }
    printf("PASS Core 2 reference parity: %zu executions, %zu expected traps, fixtures in %s\n", cases, traps, dir);
}
