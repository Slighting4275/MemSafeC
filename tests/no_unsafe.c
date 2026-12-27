#define _POSIX_C_SOURCE 200809L

#include "test_process.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct Rejection {
    const char *diagnostic;
    const char *source;
} Rejection;

static const Rejection REJECTIONS[] = {
    { "SC0242", "typedef int Number; int main(void) { return _Generic(0, int: 1, Number: 2); }\n" },
    { "SC0242", "typedef int Row[3]; int main(void) {"
      " return _Generic(0, const Row: 1, const int[3]: 2, default: 0); }\n" },
    { "SC0242", "int main(void) { return _Generic(0, default: 1, default: 2); }\n" },
    { "SC0243", "int main(void) { return _Generic(0, double: 1); }\n" },
    { "SC0244", "int main(void) { return _Generic(0, void: 1, default: 0); }\n" },
    { "SC0244", "int main(void) { return _Generic(0, auto *: 1, default: 0); }\n" },
    { "SC0244", "struct Pending { char bytes[_Generic(0, struct Pending: 4, default: 1)]; };\n" },
    { "SC0302", "[[sc::drop(clean)]] struct Token { int value; };"
      " void clean(struct Token *t) { (void)t; } void consume(struct Token t) { (void)t; }"
      " int main(void) { struct Token t = {5};"
      " _Generic(0, int: consume(t), default: 0); return t.value; }\n" },
    { "SC0203", "int main(void) { return _Generic(0, int: 0, default: (int *)1); }\n" },
    { "SC0226", "extern int foreign(void);"
      " int main(void) { return _Generic(0, int: 0, default: foreign()); }\n" },
    { "SC0225", "int main(void) { char bytes[1] = {};"
      " return (int)_Generic(0, int: sc_write_stdout)(&bytes[0], 2); }\n" },
    { "SC0241", "int main(void) { __unsafe { return 0; } }\n" },
    { "SC0241", "__unsafe int main(void) { return 0; }\n" },
    { "SC0241", "__unsafe extern int f(void); int main(void) { return 0; }\n" },
    { "SC0241", "#define BLOCK __unsafe\nint main(void) { BLOCK { return 0; } }\n" },
    { "SC0241", "#define CAT(a,b) a ## b\nint main(void) { CAT(__un,safe) { return 0; } }\n" },
    { "SC0029", "#define ADD(a,b) ((a)+(b))\nint main(void) { return ADD(1); }\n" },
    { "SC0029", "#define CAT(a,b) a ## b\nint main(void) { return CAT(+, *); }\n" },
    { "SC0029", "#define CALL(a,a) (a)\nint main(void) { return 0; }\n" },
    { "SC0124", "int main(void) { int n = 0; switch (n) { case _Generic(n, int: n++): return 1; } return 0; }\n" },
    { "SC0124", "int main(void) { unsigned n = 0; switch (n) {"
      " case _Generic(n, unsigned: -1): return 1; case 4294967295U: return 2; } return 0; }\n" },
    { "SC0124", "int main(int argc, char **argv) { (void)argv; switch (argc) {"
      " case _Generic(argc, int: 1): if (argc != 1) return 1; default: return 0; } }\n" },
    { "SC0504", "enum K { A, B }; [[sc::tagged_by(tag)]] struct V { enum K tag;"
      " union { [[sc::when(A)]] int a; [[sc::when(B)]] int b; }; };"
      " static int read(const struct V *v) { switch (v->tag) { case A:"
      " case _Generic(v->tag, enum K: B): return v->b; } return 0; }"
      " int main(void) { struct V v = { .tag = A, .a = 1 }; return read(&v); }\n" },
    { "SC0233", "struct Opaque; int main(void) { struct Opaque x; return 0; }\n" },
    { "SC0233", "struct Opaque; int main(void) { arena A {"
      " struct Opaque *p = arena_alloc(A, struct Opaque); (void)p; } return 0; }\n" },
    { "SC0233", "struct Later; static int early(void) { return (int)sizeof(struct Later); }"
      " struct Later { int value; }; int main(void) { return early(); }\n" },
    { "SC0233", "struct X { int n; }; int main(void) { struct X; return (int)sizeof(struct X); }\n" },
    { "SC0227", "struct X; union X; int main(void) { return 0; }\n" },
    { "SC0226", "[[sc::ffi_contract(\"safe\")]] extern int f(void); int main(void) { return f(); }\n" },
    { "SC0226", "int main(void) { (void)malloc(1); return 0; }\n" },
    { "SC0226", "int main(void) { (void)puts(\"hello\"); return 0; }\n" },
    { "SC0225", "int main(void) { (void)sc_alloc_pages(1); return 0; }\n" },
    { "SC0214", "int main(void) { int i = 0; void *v = &i; double *p = v; return 0; }\n" },
    { "SC0202", "int main(void) { int i = 0; int *p = &i; p |= 1; return 0; }\n" },
    { "SC0202", "int main(void) { int i = 0; int *p = ~&i; return 0; }\n" },
    { "SC0214", "int main(int argc, char **argv) { int i = 0; int *p = argc ? &i : 1; return 0; }\n" },
    { "SC0214", "struct Box { int *ref; }; int main(void) { arena A { struct Box *b = arena_alloc(A, struct Box); return 0; } }\n" },
    { "SC0225", "#include \"safec23.h\"\n"
      "int main(void) { uint8_t bytes[4] = {}; const uint8_t[_Slice] view = bytes[1..3];"
      " return (int)sc_write_stdout(&view[0], view.len + 1); }\n" },
    { "SC0406", "#include \"safec23.h\"\n"
      "struct Buffer { uint8_t bytes[2]; };\n"
      "int main(void) { arena A { struct Buffer *b = arena_alloc(A, struct Buffer);"
      " const uint8_t[_Slice] view = b->bytes[0..2]; arena reset A;"
      " return (int)sc_write_stdout(&view[0], view.len); } }\n" },
    { "SC0406", "#include \"safec23.h\"\n"
      "struct Buffer { uint8_t bytes[2]; };\n"
      "int main(void) { arena A { struct Buffer *b = arena_alloc(A, struct Buffer);"
      " const uint8_t[_Slice] view = b->bytes[0..2]; arena free A;"
      " return (int)sc_write_stdout(&view[0], view.len); } }\n" },
    { "SC0406", "#include \"safec23.h\"\n"
      "struct Buffer { uint8_t bytes[2]; };\n"
      "int main(void) { uint8_t out[2] = {}; arena A { struct Buffer *b = arena_alloc(A, struct Buffer);"
      " const uint8_t[_Slice] view = b->bytes[0..2]; arena reset A;"
      " sc_memcpy(out, &view[0], view.len); } return 0; }\n" },
    { "SC0406", "#include \"safec23.h\"\n"
      "struct Buffer { uint8_t bytes[2]; };\n"
      "int main(void) { arena A { struct Buffer *b = arena_alloc(A, struct Buffer);"
      " uint8_t[_Slice] view = b->bytes[0..2]; arena reset A;"
      " sc_memset(&view[0], 'K', view.len); } return 0; }\n" },
    { "SC0406", "#include \"safec23.h\"\n"
      "struct Buffer { uint8_t bytes[2]; };\n"
      "int main(void) { const uint8_t expected[2] = {}; arena A { struct Buffer *b = arena_alloc(A, struct Buffer);"
      " const uint8_t[_Slice] view = b->bytes[0..2]; arena reset A;"
      " return sc_memcmp(expected, &view[0], view.len); } }\n" },
    { "SC0302", "[[sc::drop(clean)]] struct Token { int value; };"
      " void clean(struct Token *t) { (void)t; } void consume(struct Token t) { (void)t; }"
      " int main(void) { struct Token t = {42}; consume(t); return t.value; }\n" },
    { "SC0221", "[[sc::drop(clean)]] struct Token { int value; };"
      " void clean(struct Token *t) { (void)t; }"
      " int main(int argc, char **argv) { if (argc > 1) goto out; struct Token t = {42}; out: return 0; }\n" },
    { "SC0401", "void copy(int[_Slice] dst, const int[_Slice] src) { dst[0] = src[0]; }"
      " int main(void) { int values[4] = {}; copy(values[1..4], values[0..3]); return 0; }\n" },
    { "SC0203", "int main(void) { float values[4] = {}; int *p = (int *)&values[0]; return *p; }\n" },
    { "SC0209", "struct Word { int value; }; int main(void) {"
      " struct Word word = sc_bit_cast(struct Word, 7); return word.value; }\n" },
    { "SC0209", "struct Word { int value; }; int main(void) {"
      " struct Word word = {7}; return sc_bit_cast(int, word); }\n" },
    { "SC0209", "const float word = sc_bit_cast(float, 0x3f800000U);"
      " int main(void) { return word == 1.0f ? 0 : 1; }\n" },
    { "SC0209", "int main(void) { static const float word = sc_bit_cast(float, 0x3f800000U);"
      " return word == 1.0f ? 0 : 1; }\n" },
    { "SC0219", "int main(void) { return (int)alignof(void); }\n" },
    { "SC0206", "int main(void) { return (int)alignof(int[0]); }\n" },
    { "SC0129", "int main(void) { return (int)alignof(_BitInt(0)); }\n" },
    { "SC0129", "int main(void) { return (int)alignof(_BitInt(1)); }\n" },
    { "SC0129", "int main(void) { return (int)alignof(_BitInt(4294967298)); }\n" },
    { "SC0219", "static void handler(void) {} int main(void) { return (int)_Alignof(typeof(handler)); }\n" },
    /* `auto` outside a variable's own type, or at file scope without a usable constant, once crashed the checker. */
    { "SC0207", "auto g = 5; int main(void) { return g; }\n" },
    { "SC0207", "static auto g = 5; int main(void) { return g; }\n" },
    { "SC0214", "static const auto g; int main(void) { return 0; }\n" },
    { "SC0214", "static const int a = 3; static const auto g = &a; int main(void) { return *g; }\n" },
    { "SC0214", "static const auto g = nullptr; int main(void) { return 0; }\n" },
    { "SC0214", "static const auto g = {1}; int main(void) { return 0; }\n" },
    { "SC0214", "static int f(void) { return 1; } static const auto g = f(); int main(void) { return g; }\n" },
    { "SC0214", "static const int a[2] = {1, 2}; static const auto g = a[0]; int main(void) { return g; }\n" },
    { "SC0212", "static const auto g = g; int main(void) { return 0; }\n" },
    { "SC0228", "static const auto a[2] = {1, 2}; int main(void) { return 0; }\n" },
    { "SC0228", "static const auto *p = nullptr; int main(void) { return 0; }\n" },
    { "SC0228", "static const auto[_Slice] s = \"abc\"; int main(void) { return 0; }\n" },
    { "SC0228", "int main(void) { auto[_Slice] s = \"abc\"; return 0; }\n" },
    { "SC0228", "static int f(auto x) { return 0; } int main(void) { return 0; }\n" },
    { "SC0228", "static auto f(void) { return 0; } int main(void) { return 0; }\n" },
    { "SC0228", "int main(void) { return (auto)5; }\n" },
    { "SC0228", "int main(void) { return sc_bit_cast(auto, 5); }\n" },
    { "SC0219", "struct Pending { unsigned value : alignof(struct Pending); };\n" },
    { "SC0110", "int main(void) { int value = 0; return (int)alignof(value++); }\n" },
    { "SC0206", "int main(void) { int values[2 - 2]; return 0; }\n" },
    { "SC0206", "int main(void) { int values[2 - 3]; return 0; }\n" },
    { "SC0206", "int main(int argc, char **argv) { int values[argc + 1]; return 0; }\n" },
    { "SC0206", "int main(void) { const int n = 4; int values[n]; return 0; }\n" },
    { "SC0206", "enum E { N = 4 }; int main(void) { int N = 3; int values[1 ? 2 : N]; return 0; }\n" },
    { "SC0206", "int main(void) { int values[(2147483647 + 2) * 2 + 3]; return 0; }\n" },
    { "SC0206", "int main(void) { int values[(9223372036854775807LL + 5) * 2 + 3]; return 0; }\n" },
    { "SC0206", "int main(void) { int values[1 + (1 << 31) * 2]; return 0; }\n" },
    { "SC0206", "int main(void) { int values[2 + 1 / 0]; return 0; }\n" },
    { "SC0206", "int main(void) { int values[1ULL << 62]; return 0; }\n" },
    { "SC0206", "int main(void) { int values[1024 * 1024][1024 + 1]; return 0; }\n" },
    { "SC0206", "struct Huge { char a[1ULL << 30]; char b[1ULL << 30]; };\n" },
    { "SC0105", "int main(void) { char values[18446744073709551617ULL]; return 0; }\n" },
    { "SC0601", "int main(void) { int values[2 + 3] = {}; return values[5]; }\n" },
    { "SC0224", "struct S { unsigned bit : 1; }; int main(void) { struct S s = {}; int a[sizeof(s.bit)]; return 0; }\n" },
};

static void write_source(const char *path, const char *source) {
    FILE *file = fopen(path, "w");
    REQUIRE(file != nullptr);
    REQUIRE(fputs(source, file) >= 0);
    REQUIRE(fclose(file) == 0);
}

static void require_rejection(const char *const command[], const char *diagnostic, const char *output) {
    Result result = run_command_timeout(command, 30);
    char generated[160];
    snprintf(generated, sizeof generated, "%s.c", output);
    if ((result.status != 1 && result.status != 2) || strstr(result.err.data, diagnostic) == nullptr ||
        access(output, F_OK) == 0 || access(generated, F_OK) == 0) {
        fprintf(stderr, "%s: expected %s and no output file (exit %d)\n%s", command[1], diagnostic,
                result.status, result.err.data);
        free_result(result);
        exit(1);
    }
    free_result(result);
}

static void require_checked_program(const char *compiler, const char *source, const char *output,
                                    const char *include_dir, const char *expected_stdout) {
    const char *const backends[] = { "--backend=filcc", "--backend=native" };
    for (size_t i = 0; i < sizeof backends / sizeof *backends; ++i) {
        Result compiled = run_command_timeout((const char *const[]){ compiler, "build", backends[i],
            "-I", include_dir, "-o", output, source, nullptr }, 30);
        if (compiled.status != 0) fputs(compiled.err.data, stderr);
        REQUIRE(compiled.status == 0);
        free_result(compiled);
        Result run = run_command_timeout((const char *const[]){ output, nullptr }, 10);
        REQUIRE(run.status == 0 && strcmp(run.out.data, expected_stdout) == 0 && run.err.size == 0);
        free_result(run);
        REQUIRE(unlink(output) == 0);
    }
}

int main(int argc, char **argv) {
    REQUIRE(argc == 2);
    const char *compiler = argv[1];
    char directory[] = "build/no-unsafe.XXXXXX";
    REQUIRE(mkdtemp(directory) != nullptr);
    char source[128], output[128], include_dir[128], source_header[128], runtime_header[128];
    snprintf(source, sizeof source, "%s/probe.sc", directory);
    snprintf(output, sizeof output, "%s/probe", directory);
    snprintf(include_dir, sizeof include_dir, "%s/include", directory);
    REQUIRE(mkdir(include_dir, 0700) == 0);
    snprintf(source_header, sizeof source_header, "%s/include/fixture.h", directory);
    snprintf(runtime_header, sizeof runtime_header, "%s/include/stdio.h", directory);

    const char *const commands[][8] = {
        { compiler, "check", "-o", output, source },
        { compiler, "emit-c", "-o", output, source },
        { compiler, "build", "--backend=cc", "-o", output, source },
        { compiler, "build", "--backend=native", "-o", output, source },
        { compiler, "verify-filc", "-o", output, source },
    };
    for (size_t i = 0; i < sizeof REJECTIONS / sizeof REJECTIONS[0]; ++i) {
        write_source(source, REJECTIONS[i].source);
        for (size_t c = 0; c < sizeof commands / sizeof commands[0]; ++c) {
            require_rejection(commands[c], REJECTIONS[i].diagnostic, output);
        }
    }
    /* Neither backend may get a number from a malformed float literal. */
    static const char *const bad_floats[] = { "1e", "1e+", "1.5'", "1.'5", "1'.5" };
    for (size_t i = 0; i < sizeof bad_floats / sizeof bad_floats[0]; ++i) {
        char program[128];
        snprintf(program, sizeof program, "int main(void) { double d = %s; return d > 100.0 ? 1 : 0; }\n", bad_floats[i]);
        write_source(source, program);
        static const char *const steps[] = { "check", "build" };
        static const char *const targets[] = { "--backend=filcc", "--backend=native" };
        for (size_t s = 0; s < sizeof steps / sizeof steps[0]; ++s) {
            for (size_t b = 0; b < sizeof targets / sizeof targets[0]; ++b) {
                require_rejection((const char *const[]){ compiler, steps[s], targets[b], "-o", output, source, nullptr },
                                  "SC0029", output);
            }
        }
    }
    write_source(source,
        "int main(void) { char a[(1ULL << 30) + 8] = {}; char b[(1ULL << 30) + 8] = {};\n"
        "a[0] = 'A'; b[0] = 'B';\n"
        "return (int)(sc_write_stdout(&a[0], 1) + sc_write_stdout(&b[0], 1)); }\n");
    require_rejection(commands[3], "SC0807", output);
    write_source(source, "const char bytes[(2147483647L + 1L) - 2147483647L] = {};\n");
    const char *const win_bound[] = { compiler, "check", "--target=x86_64-windows-msvc", source, nullptr };
    require_rejection(win_bound, "SC0206", output);
    Result lp64 = run_command_timeout((const char *const[]){
        compiler, "check", "--target=x86_64-linux-gnu", source, nullptr }, 30);
    REQUIRE(lp64.status == 0);
    free_result(lp64);

    write_source(source, "struct Large { char bytes[1ULL << 29]; unsigned flag : 1; };\n");
    Result layout = run_command_timeout((const char *const[]){
        compiler, "check", "--dump-layouts", source, nullptr }, 30);
    REQUIRE(layout.status == 0 && strstr(layout.out.data, "field flag bit=4294967296 width=1") != nullptr);
    free_result(layout);

    static const struct {
        const char *flag;
        int choice;
    } generic_targets[] = {
        { "--target=x86_64-linux-gnu", 1 },
        { "--target=aarch64-linux-gnu", 1 },
        { "--target=x86_64-windows-msvc", 2 },
        { "--target=aarch64-macos", 2 },
        { "--target=x86_64-macos", 2 },
    };
    for (size_t i = 0; i < sizeof generic_targets / sizeof generic_targets[0]; ++i) {
        char program[160];
        snprintf(program, sizeof program,
                 "#include <stdint.h>\nstatic_assert(_Generic((uint64_t)0, unsigned long: 1, "
                 "unsigned long long: 2) == %d);\n", generic_targets[i].choice);
        write_source(source, program);
        Result result = run_command_timeout((const char *const[]){
            compiler, "check", generic_targets[i].flag, source, nullptr }, 30);
        if (result.status != 0) fprintf(stderr, "%s\n%s", generic_targets[i].flag, result.err.data);
        REQUIRE(result.status == 0);
        free_result(result);
    }

    /* Source include paths must reach the checked frontend and stay away from
     * the trusted headers used to compile the emitted C. */
    write_source(source_header, "#define EXPECTED 7\n");
    write_source(runtime_header, "#error The project include path reached the C backend\n");
    write_source(source,
        "#include \"fixture.h\"\n"
        "int main(int argc, char **argv) { arena A { int *p = arena_alloc(A, int); *p = 7;\n"
        "int *_Nullable q = argc ? p : nullptr; if (q == nullptr) return 2; return *q == EXPECTED ? 0 : 1; } }\n");
    require_rejection((const char *const[]){ compiler, "check", source, nullptr }, "SC0025", output);
    const char *const backends[] = { "--backend=cc", "--backend=filcc", "--backend=native" };
    for (size_t i = 0; i < sizeof backends / sizeof backends[0]; ++i) {
        const char *const link[] = { compiler, "build", backends[i], "--link-obj=foreign.o", "-o", output, source, nullptr };
        require_rejection(link, "SC0008", output);
    }

    require_checked_program(compiler, source, output, include_dir, "");
    write_source(source,
        "#include \"safec23.h\"\n"
        "struct Buffer { uint8_t bytes[2]; };\n"
        "int main(void) { arena A {\n"
        "struct Buffer *first = arena_alloc(A, struct Buffer); first->bytes[0] = 'A';\n"
        "arena reset A; struct Buffer *fresh = arena_alloc(A, struct Buffer);\n"
        "fresh->bytes[0] = 'O'; fresh->bytes[1] = 'K';\n"
        "const uint8_t[_Slice] view = fresh->bytes[0..2];\n"
        "int status = sc_write_stdout(&view[0], view.len) == 2 ? 0 : 1; arena free A; return status; } }\n");
    require_checked_program(compiler, source, output, include_dir, "OK");
    write_source(source,
        "#include \"safec23.h\"\n"
        "struct Buffer { uint8_t bytes[2]; };\n"
        "int main(void) { arena A {\n"
        "struct Buffer *first = arena_alloc(A, struct Buffer);\n"
        "uint8_t[_Slice] view = first->bytes[0..2]; view[0] = 'A';\n"
        "arena reset A; struct Buffer *fresh = arena_alloc(A, struct Buffer);\n"
        "view = fresh->bytes[0..2]; sc_memset(&view[0], 'K', view.len);\n"
        "uint8_t out[2] = {}; sc_memcpy(out, &view[0], view.len);\n"
        "const uint8_t expected[2] = {'K', 'K'};\n"
        "return out[0] == 'K' && out[1] == 'K' && sc_memcmp(expected, &view[0], view.len) == 0 ? 0 : 1; } }\n");
    require_checked_program(compiler, source, output, include_dir, "");
    write_source(source,
        "#include \"safec23.h\"\n"
        "struct Buffer { uint8_t bytes[24]; };\n"
        "static struct Buffer buffer(uint8_t first) { struct Buffer value = {}; value.bytes[0] = first; return value; }\n"
        "int main(void) { uint8_t bytes[2] = {}; uint8_t[_Slice] view = bytes[0..2];\n"
        "sc_memcpy(&view[0], buffer('K').bytes, view.len);\n"
        "return view[0] == 'K' && view[1] == 0 && sc_memcmp(buffer('K').bytes, &view[0], view.len) == 0 ? 0 : 1; }\n");
    require_checked_program(compiler, source, output, include_dir, "");
    write_source(source,
        "[[sc::drop(clean)]] struct Token { int value; };\n"
        "void clean(struct Token *t) { sc_print_i64(t->value); }\n"
        "void consume(struct Token t) { (void)t; }\n"
        "int main(void) { struct Token first = {1}; consume(first);\n"
        "{ struct Token second = {2}; goto done; }\n"
        "done: return 0; }\n");
    require_checked_program(compiler, source, output, include_dir, "12");
    write_source(source,
        "#include <stdint.h>\n"
        "int main(int argc, char **argv) { (void)argv; uint32_t one_bits = 0x3f800000U; uint32_t payload = 0x7f800123U;\n"
        "float first = sc_bit_cast(float, one_bits); float values[2] = {};\n"
        "values[0] = sc_bit_cast(float, payload); values[1] = sc_bit_cast(float, one_bits);\n"
        "int32_t negative = sc_bit_cast(int32_t, 0xffffffffU);\n"
        "return first == 1.0f && values[1] == 1.0f && negative < 0 &&"
        " sc_bit_cast(uint32_t, sc_bit_cast(float, values[0])) == payload &&"
        " sc_bit_cast(uint32_t, argc == 1 ? first : 0.0f) == one_bits ? 0 : 1; }\n");
    require_checked_program(compiler, source, output, include_dir, "");
    write_source(source,
        "#include <stddef.h>\n#include <stdint.h>\n"
        "struct Layout { char tag; uint64_t value; };\n"
        "struct Flags { unsigned value : alignof(uint32_t); };\n"
        "const size_t global_align = alignof(uint32_t);\n"
        "static_assert(alignof(struct Layout) == 8);\n"
        "static_assert(_Alignof(uint32_t[3]) == 4);\n"
        "static_assert(alignof(struct Layout *) == 8);\n"
        "static_assert(alignof(unsigned long[_Slice]) == 8);\n"
        "int main(void) { uint8_t bytes[8] = {}; size_t i = alignof(uint32_t);\n"
        "static const size_t offsets[2] = {alignof(uint32_t), alignof(uint64_t) - 1};\n"
        "static const auto align = alignof(uint64_t);\n"
        "static const bool ready = (bool)alignof(char);\n"
        "struct Flags flags = {15}; bytes[i] = 42;\n"
        "return bytes[4] == 42 && alignof(char) == 1 && flags.value == 15 &&\n"
        "global_align == 4 && offsets[0] == 4 && offsets[1] == 7 && align == 8 && ready ? 0 : 1; }\n");
    require_checked_program(compiler, source, output, include_dir, "");
    write_source(source,
        "#include <stdint.h>\n"
        "enum Level : uint8_t { LOW = 4, HIGH = 9 };\n"
        "static const auto g = 5;\n"
        "const auto wide = -5000000000;\n"
        "static const auto big = 4000000000U;\n"
        "static const auto narrow = (uint8_t)200;\n"
        "static const auto ready = true;\n"
        "static const auto single = 2.5F;\n"
        "static const auto real = -2.5;\n"
        "static const auto level = HIGH;\n"
        "static const enum Level typed_level = HIGH;\n"
        "static constexpr auto COUNT = 6;\n"
        "static const auto twice = COUNT * 2;\n"
        "static const auto next = twice + g;\n"
        "static const auto text = \"abc\";\n"
        "typedef uint8_t Row[COUNT];\n"
        "struct Sized { uint8_t rows[COUNT]; uint8_t word[sizeof(COUNT)]; };\n"
        "static_assert(sizeof(g) == 4 && sizeof(wide) == 8 && sizeof(big) == 4 && sizeof(narrow) == 1 &&\n"
        "              sizeof(ready) == 1 && sizeof(single) == 4 && sizeof(real) == 8);\n"
        "static_assert(_Generic(text, const char *: 1, default: 0) && sizeof(next) == 4);\n"
        "static_assert(_Generic(g, int: 1, default: 0) && _Generic(big, unsigned: 1, default: 0));\n"
        "int main(void) { constexpr auto LOCAL = 3; uint8_t bytes[LOCAL] = {};\n"
        "return g == 5 && wide == -5000000000 && big / 1000000000U == 4 && narrow == 200 && ready &&\n"
        "single * 2.0F == 5.0F && real * 2.0 == -5.0 && level == HIGH && typed_level == HIGH && twice == 12 &&\n"
        "next == 17 && *text == 97 &&\n"
        "sizeof(Row) == 6 && sizeof(struct Sized) == 10 && sizeof(bytes) == 3 ? 0 : 1; }\n");
    require_checked_program(compiler, source, output, include_dir, "");
    write_source(source,
        "#include <stdint.h>\n"
        "enum Limits { ROWS = 2 };\n"
        "enum Mask : unsigned { HIGH = 4294967295U };\n"
        "const uint32_t seed = 1;\n"
        "constexpr unsigned WIDTH = sizeof(seed) + 1;\n"
        "typedef uint8_t Row[WIDTH];\n"
        "struct Matrix { Row rows[ROWS + 1]; };\n"
        "const uint8_t input[1 + 2] = {1, 2, 3};\n"
        "static_assert(sizeof(struct Matrix) == 15);\n"
        "static_assert(sizeof(uint8_t[010]) == 8);\n"
        "static_assert(sizeof(uint8_t[1 ? 4 : 1 / 0]) == 4);\n"
        "static_assert(sizeof(uint8_t[sizeof(\"x\")]) == 2);\n"
        "static_assert(sizeof(uint8_t[(HIGH > 0) + 1]) == 2);\n"
        "int main(void) { constexpr int count = 2; uint8_t bytes[count * alignof(uint64_t)] = {}; struct Matrix m = {};\n"
        "m.rows[2][4] = input[2]; bytes[15] = m.rows[2][4];\n"
        "uint32_t ref = 0; uint8_t scratch[sizeof(ref)] = {};\n"
        "constexpr unsigned text_width = sizeof(\"x\"); uint8_t text[text_width] = {};\n"
        "constexpr unsigned wide_sum = sizeof(1 + 1ULL); uint8_t wide[wide_sum] = {};\n"
        "constexpr unsigned long long wrapped = 0xffffffff + 2; uint8_t small[wrapped] = {};\n"
        "constexpr int n = {3}; uint8_t boxed[n] = {};\n"
        "scratch[3] = 7; return sizeof(bytes) == 16 && bytes[15] == 3 && scratch[3] == 7 &&\n"
        "sizeof(text) == text_width && text_width == 2 && sizeof(boxed) == 3 &&\n"
        "sizeof(wide) == wide_sum && wide_sum == 8 && sizeof(small) == wrapped && wrapped == 1 ? 0 : 1; }\n");
    require_checked_program(compiler, source, output, include_dir, "");
    write_source(source,
        "static_assert(_Generic(1 ? 1.0f : 2.0f, float: 1, default: 0));\n"
        "static_assert(sizeof(1 ? 1.0f : 2.0f) == sizeof(float));\n"
        "static double probe(int choice, int n, float f) { return (choice ? n : f) + 0.0; }\n"
        "static double mixed(int n, float f) { return (n + f) + 0.0; }\n"
        "static double large(unsigned long long n, float f) { return (n + f) + 0.0; }\n"
        "static int equal(int n, float f) { return n == f; }\n"
        "int main(void) { return probe(1, 16777217, 3.0f) == 16777216.0 &&\n"
        "probe(0, 16777217, 3.0f) == 3.0 && mixed(16777217, 1.0f) == 16777216.0 &&\n"
        "large(9223372036854775809ULL, 0.0f) == 9223372036854775808.0 &&\n"
        "equal(16777217, 16777216.0f) ? 0 : 1; }\n");
    require_checked_program(compiler, source, output, include_dir, "");
    write_source(source,
        "struct Table { int unused; unsigned flags : 3; int grid[2][2]; int tail; };\n"
        "static const struct Table stored = {.flags = 3, {1, 2, 3, 4}, 9};\n"
        "int main(void) { struct Table local = {.flags = 5, {{6, 7}, {8}}, 11};\n"
        "return stored.unused == 0 && stored.flags == 3 && stored.grid[1][1] == 4 && stored.tail == 9 &&\n"
        "local.unused == 0 && local.flags == 5 && local.grid[0][1] == 7 &&\n"
        "local.grid[1][0] == 8 && local.grid[1][1] == 0 && local.tail == 11 ? 0 : 1; }\n");
    require_checked_program(compiler, source, output, include_dir, "");
    write_source(source,
        "typedef int Number;\n"
        "static int pick_int(int value) { return value + 1; }\n"
        "static int pick_other(int value) { return value + 2; }\n"
        "int main(void) { const Number n = 4; int x = 1; int y = 2; int effect = 0;\n"
        "const int *const p = &n; const int data[2] = {};\n"
        "_Generic(n, Number: x, default: y) = 8;\n"
        "int chosen = _Generic(effect++, int: _Generic(p, const int *: 1, int *: 2), default: 3);\n"
        "return _Generic(n, Number: pick_int, default: pick_other)(n) == 5 && x == 8 && y == 2 &&\n"
        "chosen == 1 && effect == 0 && _Generic(data, const int *: 1, default: 0) ? 0 : 1; }\n");
    require_checked_program(compiler, source, output, include_dir, "");
    write_source(source,
        "[[sc::drop(clean)]] struct Token { int value; };\n"
        "void clean(struct Token *t) { sc_print_i64(t->value); }\n"
        "void consume(struct Token t) { (void)t; }\n"
        "int main(void) { struct Token t = {5};\n"
        "_Generic(0, int: 0, default: consume(t));\n"
        "_Generic(consume(t), int: 9, default: 0);\n"
        "sc_print_i64(t.value);\n"
        "_Generic(0, int: consume(t), default: 0);\n"
        "return 0; }\n");
    require_checked_program(compiler, source, output, include_dir, "55");
    write_source(source,
        "#include <stdint.h>\n"
        "#define FLOAT_CHOICE _Generic(0.25f, float: 2, double: 3, default: 0)\n"
        "static_assert(FLOAT_CHOICE == 2);\n"
        "static_assert(_Generic(0.25f + 0.5, double: 3, default: 0) == 3);\n"
        "static_assert(_Generic(1L, long: 4, long long: 5) == 4);\n"
        "static_assert(_Generic(1 + 2LL, long: 4, long long: 5) == 5);\n"
        "static_assert(_Generic((typeof(1 + 2LL))1, long: 4, long long: 5) == 5);\n"
        "static_assert(_Generic(1 == 1, int: 1, bool: 0));\n"
        "static_assert(_Generic('A', int: 1, char: 0));\n"
        "static_assert(_Generic(1.0f + 1, float: 1, double: 0));\n"
        "static_assert(sizeof(_Generic(0, int: 1.0f + 1)) == sizeof(float));\n"
        "static_assert(_Generic((uint8_t)2 << 1, int: 1, default: 0));\n"
        "static_assert(_Generic(1UL + 2LL, unsigned long long: 1, default: 0));\n"
        "struct Bits { unsigned width : _Generic(0.5f, float: 3, default: 5); };\n"
        "typedef int Row[3];\n"
        "typedef int *IntPtr;\n"
        "int main(int argc, char *argv[]) { const Row row = {}; const int rows[2][3] = {};\n"
        "int n = 0; uint8_t bytes[_Generic(n, int: 2, default: 3)] = {'O', 'K'};\n"
        "_Generic(argc++, int: 0, default: 1);\n"
        "_Generic(0, int: 0, typeof(&argc): 1);\n"
        "if (!_Generic(rows, const Row *: 1, default: 0)) return 2;\n"
        "IntPtr restrict p = &n; IntPtr restrict *pp = &p;\n"
        "int *volatile vp = &n; int *volatile *vpp = &vp;\n"
        "if (!_Generic(pp, int *restrict *: 1, int **: 0) ||\n"
        "    !_Generic(vpp, int *volatile *: 1, int **: 0) ||\n"
        "    !_Generic(p, int *: 1, int *restrict: 0)) return 2;\n"
        "struct Bits field = {}; unsigned field_input = 15; field.width = field_input;\n"
        "if (_Generic(row, const int *: 0, default: 1) || field.width != 7) return 2;\n"
        "if (!_Generic(+field.width, int: 1, unsigned: 0)) return 2;\n"
        "if (_Generic(0.25f, float: 0.25f, default: 0.0) != 0.25) return 2;\n"
        "if (!_Generic(0, int: 1e39f > 1.0f)) return 2;\n"
        "const char *name = _Generic(0, int: argv, default: argv)[0];\n"
        "if (argc != 1 || name[0] == 0) return 3;\n"
        "const char *word = \"OK\";\n"
        "_Generic(0, int: 0, typeof(word = \"bad\"): 1);\n"
        "_Generic(0, int: 0, char[sizeof(word = \"bad\")]: 1);\n"
        "sc_print(word);\n"
        "return _Generic(n, int: sc_write_stdout, default: sc_read_stdin)(&bytes[0], sizeof(bytes)) == 2 ? 0 : 1; }\n");
    require_checked_program(compiler, source, output, include_dir, "OKOK");
    write_source(source,
        "#define ADD(a, b) ((a) + (b))\n"
        "#define ALIAS ADD\n"
        "#define ZERO() 0\n"
        "#define EMPTY()\n"
        "#define TEXT(x) #x\n"
        "#define EXPANDED_TEXT(x) TEXT(x)\n"
        "#define CAT(a, b) a ## b\n"
        "#define SUM(a, ...) ((a) __VA_OPT__(+ (__VA_ARGS__)))\n"
        "#define HEADER() \"fixture.h\"\n"
        "#include HEADER()\n"
        "#if ADD\n"
        "#define CHOSEN 0\n"
        "#elif defined(ADD) && ADD(2, 3) == 5 && (1 || (1 / 0))\n"
        "#define CHOSEN EXPECTED\n"
        "#else\n"
        "#define CHOSEN 1\n"
        "#endif\n"
        "int main(void) { int CAT(to, tal) = ALIAS\n"
        "(ADD(1, 2), SUM(3, 4));\n"
        "sc_print(TEXT(hello /* space */ world));\n"
        "sc_print(EXPANDED_TEXT(CAT(5,y)));\n"
        "sc_print(EXPANDED_TEXT(a EMPTY()b));\n"
        "return CHOSEN == 7 && total == 10 && SUM(5) == 5 && ZERO() == 0 ? 0 : 1; }\n");
    require_checked_program(compiler, source, output, include_dir, "hello world5ya b");
    write_source(source,
        "struct Link; struct Link; union Opaque;\n"
        "typedef struct Link Link;\n"
        "static int ready(const Link *link);\n"
        "static int absent(union Opaque *_Nullable opaque) { return opaque == nullptr; }\n"
        "struct Value { int value; };\n"
        "struct Link { struct Value data; Link *_Nullable next; };\n"
        "static int ready(const Link *link) { return link->data.value; }\n"
        "int main(void) { Link end = {{9}, nullptr};\n"
        "{ struct Link; struct Link; struct Link *_Nullable p = nullptr;\n"
        "  if (p != nullptr) return 1; }\n"
        "if (sizeof(struct Link) != sizeof(Link)) return 2;\n"
        "return ready(&end) == 9 && absent(nullptr) ? 0 : 1; }\n");
    require_checked_program(compiler, source, output, include_dir, "");
    write_source(source,
        "enum Number { FOUR = 4 };\n"
        "int main(void) { int effect = 0; unsigned value = -1;\n"
        "switch (value) { default: return 1;\n"
        "case _Generic(effect++, int: -1, default: FOUR): break; }\n"
        "unsigned char small = 1; switch (small) { case _Generic(small, unsigned char: -1): return 3;\n"
        "case 1: effect += 2; [[fallthrough]]; case 2: effect += 3; break; default: return 4; }\n"
        "switch (FOUR) { case _Generic(effect, int: FOUR): return effect == 5 ? 0 : 5; default: return 2; } }\n");
    require_checked_program(compiler, source, output, include_dir, "");
    char generated[160];
    snprintf(generated, sizeof generated, "%s.c", output);
    REQUIRE(access(generated, F_OK) != 0); /* The C passed to filcc is private to the build. */
    REQUIRE(unlink(source) == 0);
    REQUIRE(unlink(source_header) == 0);
    REQUIRE(unlink(runtime_header) == 0);
    REQUIRE(rmdir(include_dir) == 0);
    REQUIRE(rmdir(directory) == 0);
    puts("PASS checked builds reject unsafe code, expired views, invalid I/O extents, moves and jumps");
    return 0;
}
