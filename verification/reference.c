#define _POSIX_C_SOURCE 200809L

#include "core.h"
#include "certificate.h"
#include "test_process.h"

#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>


typedef struct Expr {
    CoreOp op;
    uint32_t literal;
    const struct Expr *first;
    const struct Expr *second;
    const struct Expr *third;
} Expr;

static CoreResult evaluate(const Expr *expr, const CoreEnv *env) {
    if (expr->op == LITERAL) return core_value(expr->literal);
    if (expr->op == INPUT) return core_value(env->input);

    CoreResult first = evaluate(expr->first, env);
    if (first.outcome != CORE_VALUE) return first;
    if (expr->op == READ) return core_read(env, first.value);
    if (expr->op == IF_ZERO) return evaluate(first.value == 0 ? expr->second : expr->third, env);

    CoreResult second = evaluate(expr->second, env);
    if (second.outcome != CORE_VALUE) return second;
    switch (expr->op) {
        case ADD: return core_add(first.value, second.value);
        case DIVIDE: return core_div(first.value, second.value);
        default: abort();
    }
}

static bool read_word(const char *text, uint32_t *word) {
    if (text[0] == '\0' || text[strspn(text, "0123456789")] != '\0') return false;
    const uintmax_t value = strtoumax(text, nullptr, 10);
    if (value > UINT32_MAX) return false;
    *word = (uint32_t)value;
    return true;
}

typedef struct Parse {
    char **tokens;
    size_t token_count, cursor, used;
    Expr nodes[128];
} Parse;

static const Expr *read_expr(Parse *parse) {
    if (parse->cursor == parse->token_count || parse->used == sizeof parse->nodes / sizeof parse->nodes[0])
        return nullptr;
    const char *token = parse->tokens[parse->cursor++];
    Expr *expr = &parse->nodes[parse->used++];
    if (strcmp(token, "literal") == 0) {
        if (parse->cursor == parse->token_count || !read_word(parse->tokens[parse->cursor++], &expr->literal))
            return nullptr;
        expr->op = LITERAL;
        return expr;
    }
    static const struct {
        const char *name;
        CoreOp op;
        unsigned arity;
    } constructors[] = {
        { "input", INPUT, 0 }, { "add", ADD, 2 }, { "divide", DIVIDE, 2 },
        { "read", READ, 1 }, { "ifzero", IF_ZERO, 3 },
    };
    for (size_t i = 0; i < sizeof constructors / sizeof constructors[0]; ++i) {
        if (strcmp(token, constructors[i].name) != 0) continue;
        expr->op = constructors[i].op;
        const Expr **children[] = { &expr->first, &expr->second, &expr->third };
        for (unsigned child = 0; child < constructors[i].arity; ++child) {
            *children[child] = read_expr(parse);
            if (*children[child] == nullptr) return nullptr;
        }
        return expr;
    }
    return nullptr;
}

static int interpret(int argc, char **argv) {
    if (argc < 5) {
        fputs("usage: reference_validation interpret INPUT CELL0 CELL1 CELL2 EXPRESSION...\n", stderr);
        return 2;
    }

    CoreEnv env;
    if (!read_word(argv[0], &env.input) || !read_word(argv[1], &env.cells[0]) ||
        !read_word(argv[2], &env.cells[1]) || !read_word(argv[3], &env.cells[2])) {
        fputs("expected unsigned 32-bit decimal input and cell values\n", stderr);
        return 2;
    }
    Parse parse = { .tokens = argv + 4, .token_count = (size_t)argc - 4 };
    const Expr *expr = read_expr(&parse);
    if (expr == nullptr || parse.cursor != parse.token_count) {
        fputs("expected a single Core 1 expression of at most 128 nodes\n", stderr);
        return 2;
    }
    CoreResult result = evaluate(expr, &env);
    if (result.outcome == CORE_VALUE) {
        printf("value %" PRIu32 "\n", result.value);
        return 0;
    }
    puts(result.outcome == CORE_BOUNDS ? "trap bounds" : "trap division-by-zero");
    return 1;
}

static void emit_expr(FILE *out, const Expr *expr) {
    switch (expr->op) {
        case LITERAL:
            fprintf(out, "%" PRIu32 "u", expr->literal);
            return;
        case INPUT:
            fputs("input", out);
            return;
        case READ:
            fputs("cells[", out);
            emit_expr(out, expr->first);
            fputc(']', out);
            return;
        case ADD:
        case DIVIDE:
        case IF_ZERO:
            fputc('(', out);
            emit_expr(out, expr->first);
            if (expr->op == IF_ZERO) {
                fputs(" == 0u ? ", out);
                emit_expr(out, expr->second);
                fputs(" : ", out);
                emit_expr(out, expr->third);
            } else {
                fputs(expr->op == ADD ? " + " : " / ", out);
                emit_expr(out, expr->second);
            }
            fputc(')', out);
            return;
    }
    abort();
}

#define NODE(...) (&(const Expr){ __VA_ARGS__ })
#define WORD(n) NODE(.op = LITERAL, .literal = n)
#define ARG NODE(.op = INPUT)
#define SUM(a, b) NODE(.op = ADD, .first = a, .second = b)
#define DIV(a, b) NODE(.op = DIVIDE, .first = a, .second = b)
#define GET(a) NODE(.op = READ, .first = a)
#define IF(a, b, c) NODE(.op = IF_ZERO, .first = a, .second = b, .third = c)

typedef struct Fixture {
    const char *name;
    const Expr *tree;
    CoreResult expected[4];
} Fixture;

#define V(n) { CORE_VALUE, n }
#define B { CORE_BOUNDS, 0 }
#define D { CORE_DIV_ZERO, 0 }
static const Fixture FIXTURES[] = {
    { "wrap", SUM(WORD(UINT32_MAX), ARG), { V(UINT32_MAX), V(0), V(1), V(2) } },
    { "read", GET(ARG), { V(9), V(UINT32_MAX), V(4), B } },
    { "div", DIV(WORD(9), ARG), { D, V(9), V(4), V(3) } },
    { "select", IF(ARG, GET(ARG), DIV(WORD(9), ARG)), { V(9), V(9), V(4), V(3) } },
    { "nest", GET(SUM(ARG, WORD(UINT32_MAX))), { B, V(9), V(UINT32_MAX), V(4) } },
    { "order", SUM(GET(SUM(ARG, WORD(3))), DIV(WORD(9), ARG)), { B, B, B, B } },
    { "condition-trap", IF(GET(SUM(ARG, WORD(2))), ARG, WORD(31)), { V(31), B, B, B } },
    { "skip-invalid", IF(ARG, WORD(42), GET(SUM(ARG, WORD(3)))), { V(42), B, B, B } },
};
#undef V
#undef B
#undef D

static const CoreEnv ENV = { .cells = { 9, UINT32_MAX, 4 } };

static void write_source(const char *path, const Expr *tree) {
    FILE *out = fopen(path, "w");
    REQUIRE(out != nullptr);
    fprintf(out, "#include <stdint.h>\n"
                 "static uint32_t probe(uint32_t input) {\n"
                 "    uint32_t cells[%u] = {", CORE_CELL_COUNT);
    for (size_t i = 0; i < CORE_CELL_COUNT; ++i) {
        fprintf(out, "%s%" PRIu32 "u", i == 0 ? "" : ", ", ENV.cells[i]);
    }
    fputs("};\n    (void)cells[0u];\n    return ", out);
    emit_expr(out, tree);
    fputs(";\n}\n"
          "int main(int argc, char **argv) {\n"
          "    (void)argv[0];\n"
          "    uint32_t input = (uint32_t)argc - 1u;\n"
          "    sc_print(\"start\\n\");\n"
          "    uint32_t result = probe(input);\n"
          "    sc_print_u64(result);\n"
          "    sc_print(\"\\n\");\n"
          "    return 23;\n}\n", out);
    REQUIRE(fclose(out) == 0);
}

typedef struct Backend {
    const char *name;
    const char *options[5];
    TestRunner runner;
    bool emit_then_compile;
} Backend;

static const Backend BACKENDS[] = {
    { "filc", { "verify-filc" }, TEST_RUN_FILC, false },
    { "c23-filc-O3", { "emit-c" }, TEST_RUN_FILC, true },
    { "native-retained", { "build", "--backend=native", "--retain-bounds-checks" }, TEST_RUN_DIRECT, false },
    { "native-optimized", { "build", "--backend=native" }, TEST_RUN_DIRECT, false },
};

static const Backend CROSS_BACKENDS[] = {
    { "linux-aarch64-qemu", { "build", "--backend=native", "--target=aarch64-linux-gnu",
                             "--static-syscall" }, TEST_RUN_QEMU_A64, false },
    { "windows-x64-wine", { "build", "--backend=native", "--target=x86_64-windows-msvc" },
                         TEST_RUN_WINE, false },
};

static void require_build(const char *const command[], const Backend *backend, const Fixture *fixture) {
    Result compiled = run_command_timeout(command, 60);
    if (compiled.status != 0) {
        fprintf(stderr, "%s %s compilation failed (%d)\n%s%s", fixture->name, backend->name,
                compiled.status, compiled.out.data, compiled.err.data);
        exit(EXIT_FAILURE);
    }
    free_result(compiled);
}

static void check_backend(const char *compiler, const char *dir, const char *source,
                          const Backend *backend, const Fixture *fixture) {
    char executable[256];
    int length = snprintf(executable, sizeof executable, "%s/%s-%s%s", dir, fixture->name,
                          backend->name, backend->runner == TEST_RUN_WINE ? ".exe" : "");
    REQUIRE(length > 0 && (size_t)length < sizeof executable);
    char emitted[sizeof executable + 2];
    snprintf(emitted, sizeof emitted, "%s.c", executable);
    const char *build[12] = { compiler, backend->options[0] };
    size_t next = 2;
    for (size_t i = 1; i < sizeof backend->options / sizeof backend->options[0] &&
                       backend->options[i] != nullptr; ++i) build[next++] = backend->options[i];
    build[next++] = "--no-review";
    build[next++] = "-o";
    build[next++] = backend->emit_then_compile ? emitted : executable;
    build[next] = source;
    require_build(build, backend, fixture);
    if (backend->emit_then_compile) {
        const char *const compile[] = {
            "/opt/fil/bin/filcc", "-std=c23", "-O3", "-fwrapv", "-Wall", "-Wextra", "-Werror",
            "-Iinclude", "-Istdlib", "-o", executable, emitted, nullptr,
        };
        require_build(compile, backend, fixture);
    }

    const char *argv[5] = { executable };
    for (uint32_t input = 0; input < 4; ++input) {
        CoreEnv env = ENV;
        env.input = input;
        CoreResult result = evaluate(fixture->tree, &env);
        REQUIRE(result.outcome == fixture->expected[input].outcome);
        REQUIRE(result.value == fixture->expected[input].value);
        Result actual = run_target(backend->runner, argv, (RunOptions){ .seconds = 30, .null_stdin = true });
        char expected[64] = "start\n";
        bool returns = result.outcome == CORE_VALUE;
        int status = returns ? 23 : target_trap_status(backend->runner);
        if (returns) snprintf(expected, sizeof expected, "start\n%" PRIu32 "\n", result.value);
        const char *diagnostic = returns ? nullptr : target_trap_message(backend->runner);
        bool stderr_ok = diagnostic == nullptr ? actual.err.size == 0
                                               : strstr(actual.err.data, diagnostic) != nullptr;
        if (actual.status != status || actual.out.size != strlen(expected) ||
            memcmp(actual.out.data, expected, actual.out.size) != 0 || !stderr_ok) {
            fprintf(stderr, "%s %s input=%" PRIu32 " expected status=%d stdout=%sactual status=%d stdout=%sstderr=%s",
                    fixture->name, backend->name, input, status, expected, actual.status,
                    actual.out.data, actual.err.data);
            exit(EXIT_FAILURE);
        }
        free_result(actual);
        argv[input + 1] = "arg";
    }
}

/* Only cross-reference fixtures run in parallel. One writer per fixture,
 * distinct Wine servers and scratch directories, separate failure streams.
 * Each of the four inputs still gets its own isolated target launch. */
static void check_partition(const char *compiler,const char *dir,const Backend *backends,
                            size_t backend_count,size_t start,size_t stride) {
    for (size_t i=start;i<sizeof FIXTURES/sizeof FIXTURES[0];i+=stride) {
        const Fixture *fixture=&FIXTURES[i];
        char source[256];
        int length=snprintf(source,sizeof source,"%s/%s.sc",dir,fixture->name);
        REQUIRE(length>0 && (size_t)length<sizeof source);
        write_source(source,fixture->tree);
        for (size_t b=0;b<backend_count;b++) check_backend(compiler,dir,source,&backends[b],fixture);
    }
}

static void cross_partitions(const char *compiler,const char *dir,size_t backend_count) {
    enum { WORKERS=3 };
    pid_t children[WORKERS];
    FILE *logs[WORKERS];
    char *root=getcwd(nullptr,0);
    REQUIRE(root && fflush(nullptr)==0);
    for (unsigned i=0;i<WORKERS;i++) {
        logs[i]=tmpfile();
        REQUIRE(logs[i]);
        children[i]=fork();
        REQUIRE(children[i]>=0);
        if (!children[i]) {
            REQUIRE(dup2(fileno(logs[i]),STDERR_FILENO)>=0);
            char prefix[4096],tmp[4096];
            int n=snprintf(prefix,sizeof prefix,"%s/%s/wine-%u",root,dir,i);
            int m=snprintf(tmp,sizeof tmp,"%s/%s/tmp-%u",root,dir,i);
            REQUIRE(n>0 && (size_t)n<sizeof prefix && m>0 && (size_t)m<sizeof tmp);
            REQUIRE(mkdir(prefix,0700)==0 && mkdir(tmp,0700)==0);
            REQUIRE(setenv("WINEPREFIX",prefix,1)==0 && setenv("TMPDIR",tmp,1)==0);
            check_partition(compiler,dir,CROSS_BACKENDS,backend_count,i,WORKERS);
            _exit(0);
        }
    }
    free(root);
    bool passed=true;
    for (unsigned i=0;i<WORKERS;i++) {
        int status;
        pid_t waited;
        do waited=waitpid(children[i],&status,0); while (waited<0 && errno==EINTR);
        REQUIRE(waited==children[i]);
        if (!WIFEXITED(status) || WEXITSTATUS(status)!=0) passed=false;
        REQUIRE(fseek(logs[i],0,SEEK_SET)==0);
        int ch;
        while ((ch=fgetc(logs[i]))!=EOF) REQUIRE(fputc(ch,stderr)!=EOF);
        REQUIRE(!ferror(logs[i]) && fclose(logs[i])==0);
    }
    REQUIRE(passed);
}
int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "interpret") == 0) return interpret(argc - 2, argv + 2);
    REQUIRE(argc == 2 || (argc == 3 && strcmp(argv[2], "--cross") == 0));
    const Backend *backends = argc == 3 ? CROSS_BACKENDS : BACKENDS;
    const size_t backend_count = argc == 3 ? sizeof CROSS_BACKENDS / sizeof CROSS_BACKENDS[0]
                                          : sizeof BACKENDS / sizeof BACKENDS[0];
    REQUIRE(setrlimit(RLIMIT_CORE, &(struct rlimit){ 0, 0 }) == 0);
    char dir[] = "build/reference.XXXXXX";
    REQUIRE(mkdtemp(dir) != nullptr);
    printf("Reference sources and executables in %s\n", dir);
    if (argc==3) cross_partitions(argv[1],dir,backend_count);
    else check_partition(argv[1],dir,backends,backend_count,0,1);
    printf("PASS reference parity: %zu programs x 4 inputs x %zu backend configurations\n",
           sizeof FIXTURES / sizeof FIXTURES[0], backend_count);
}
