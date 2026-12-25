/*
 * Static and aggregate initializers and nested subscripts on both backends.
 *
 *   1. Values: constants that refer to earlier constants, integer wraparound,
 *      floating conversions, aggregates and bitfields give the same result on
 *      filcc and on every native target that can run here.
 *   2. Pointers: a string literal or an object's address in static storage is a
 *      real address. The ELF and PE images are decoded to compare the exact
 *      bytes, and the PE image is also run at an address it must be moved from.
 *   3. Rejections: the native backend reports what it cannot evaluate and
 *      writes no program, instead of storing zeros.
 *   4. a[b[c[0]]] parses as subscripts, keeps its bounds checks, and leaves the
 *      `]]` of attribute lists alone.
 *   5. A string literal that fills a character array inside an automatic aggregate
 *      stores its bytes and zeros after them, as Backend A does, and the native
 *      backend rejects the forms it cannot store.
 *   6. A string literal keeps the bytes after an embedded NUL in every position,
 *      compared byte for byte.
 *
 * Usage: static_init_wf_test COMPILER. Outputs go under build/, since /tmp may
 * be mounted noexec. QEMU and Wine runs happen where those tools exist.
 */

#define _XOPEN_SOURCE 700

#include "test_process.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static constexpr size_t PATH_SIZE = 512;
static constexpr unsigned SECONDS = 120;

typedef struct Setup {
    const char *compiler;
    char source[PATH_SIZE];
    char program[PATH_SIZE];
    char generated[PATH_SIZE]; /* The C file that a failed filcc build leaves beside the program. */
    bool has_qemu, has_wine;
} Setup;

static void remove_outputs(const Setup *s) {
    (void)unlink(s->program);
    (void)unlink(s->generated);
}

static Result compile(const Setup *s, const char *backend, const char *option, const char *source) {
    remove_outputs(s);
    return run_command_timeout((const char *const[]){ s->compiler, "build", "--no-review", backend, "-o", s->program,
                                                      source, option, nullptr }, SECONDS);
}

static void require_compiled(const Setup *s, const char *backend, const char *option, const char *source) {
    Result r = compile(s, backend, option, source);
    if (r.status != 0) fprintf(stderr, "%s %s:\n%s", backend, source, r.err.data);
    REQUIRE(r.status == 0);
    free_result(r);
}

typedef struct Target {
    const char *backend;
    const char *option;
    TestRunner runner;
} Target;

static const Target TARGETS[] = {
    { "--backend=filcc", nullptr, TEST_RUN_FILC },
    { "--backend=filcc", "--trap-overflow", TEST_RUN_FILC },
    { "--backend=native", nullptr, TEST_RUN_DIRECT },
    { "--backend=native", "--trap-overflow", TEST_RUN_DIRECT },
    { "--backend=native", "--retain-bounds-checks", TEST_RUN_DIRECT },
    { "--backend=native", "--target=aarch64-linux-gnu", TEST_RUN_QEMU_A64 },
    { "--backend=native", "--target=x86_64-windows-msvc", TEST_RUN_WINE },
};

static bool can_run(const Setup *s, TestRunner runner) {
    return (runner != TEST_RUN_QEMU_A64 || s->has_qemu) && (runner != TEST_RUN_WINE || s->has_wine);
}

static void require_output(const Setup *s, TestRunner runner, const char *expected) {
    Result r = run_target(runner, (const char *const[]){ s->program, nullptr }, (RunOptions){ .seconds = SECONDS });
    if (r.status != 0 || strstr(r.out.data, expected) == nullptr) {
        fprintf(stderr, "status %d, output:\n%s%s", r.status, r.out.data, r.err.data);
    }
    /* Wine writes "\r\n" where Linux writes "\n". */
    size_t n = strlen(expected);
    REQUIRE(r.status == 0 && strncmp(r.out.data, expected, n) == 0 && strspn(r.out.data + n, "\r\n") == r.out.size - n);
    free_result(r);
}

static void test_fixture(const Setup *s, const char *source, const char *expected) {
    for (size_t i = 0; i < sizeof TARGETS / sizeof *TARGETS; ++i) {
        require_compiled(s, TARGETS[i].backend, TARGETS[i].option, source);
        if (can_run(s, TARGETS[i].runner)) require_output(s, TARGETS[i].runner, expected);
    }
    printf("PASS %s: same result on filcc and native\n", source);
}

/* ------------------------------------------------------------------------- */

static uint64_t read_le(Blob image, size_t offset, size_t size) {
    REQUIRE(offset <= image.size && size <= image.size - offset);
    uint64_t value = 0;
    for (size_t i = size; i > 0; --i) value = value << 8 | (unsigned char)image.data[offset + i - 1];
    return value;
}

typedef struct Section {
    uint64_t address, offset, size;
} Section;

static Section elf_section(Blob image, const char *name) {
    size_t table = read_le(image, 40, 8), count = read_le(image, 60, 2), names = read_le(image, 62, 2);
    uint64_t strings = read_le(image, table + names * 64 + 24, 8);
    for (size_t i = 0; i < count; ++i) {
        size_t header = table + i * 64;
        const char *found = image.data + strings + read_le(image, header, 4);
        if (strcmp(found, name) != 0) continue;
        return (Section){ read_le(image, header + 16, 8), read_le(image, header + 24, 8), read_le(image, header + 32, 8) };
    }
    REQUIRE(!"section exists");
    return (Section){};
}

static constexpr size_t PE_OPTIONAL = 0x80 + 24;
static constexpr size_t PE_SECTIONS = PE_OPTIONAL + 240;

static Section pe_section(Blob image, const char *name) {
    uint64_t base = read_le(image, PE_OPTIONAL + 24, 8);
    size_t count = read_le(image, 0x80 + 6, 2);
    for (size_t i = 0; i < count; ++i) {
        size_t header = PE_SECTIONS + i * 40;
        if (strncmp(image.data + header, name, 8) != 0) continue;
        return (Section){ base + read_le(image, header + 12, 4), read_le(image, header + 20, 4),
                          read_le(image, header + 8, 4) };
    }
    return (Section){};
}

static bool contains(Blob image, const char *bytes, size_t size) {
    for (size_t i = 0; size <= image.size && i <= image.size - size; ++i) {
        if (memcmp(image.data + i, bytes, size) == 0) return true;
    }
    return false;
}

/* The first pointer in .data must be the address of the `size` bytes of `text`. */
static void require_pointer_to(Blob image, Section data, Section constants, const char *text, size_t size) {
    uint64_t pointer = read_le(image, data.offset, 8);
    REQUIRE(pointer >= constants.address && pointer - constants.address <= constants.size - size);
    REQUIRE(memcmp(image.data + constants.offset + (pointer - constants.address), text, size) == 0);
}

static void put_le(Blob image, size_t offset, size_t size, uint64_t value) {
    REQUIRE(offset <= image.size && size <= image.size - offset);
    for (size_t i = 0; i < size; ++i) image.data[offset + i] = (char)(value >> (8 * i));
}

/* Links the image for another base: every pointer that .reloc lists moves with
 * it, and only those may hold an address. Returns how many there are. */
static size_t rebase_pe(Blob image, uint64_t new_base) {
    uint64_t base = read_le(image, PE_OPTIONAL + 24, 8);
    Section relocs = pe_section(image, ".reloc"), data = pe_section(image, ".data");
    REQUIRE(relocs.size > 0 && read_le(image, PE_OPTIONAL + 112 + 5 * 8, 4) == relocs.address - base &&
            read_le(image, PE_OPTIONAL + 112 + 5 * 8 + 4, 4) == relocs.size);
    size_t moved = 0;
    for (uint64_t at = 0; at < relocs.size;) {
        uint64_t page = read_le(image, relocs.offset + at, 4), block = read_le(image, relocs.offset + at + 4, 4);
        REQUIRE(block >= 8 && block % 4 == 0 && block <= relocs.size - at && page % 4096 == 0);
        for (uint64_t entry = 8; entry < block; entry += 2) {
            uint64_t bits = read_le(image, relocs.offset + at + entry, 2);
            if (bits == 0) continue;
            REQUIRE(bits >> 12 == 10);
            uint64_t offset = page + (bits & 4095) - (data.address - base);
            REQUIRE(offset % 8 == 0 && offset < data.size);
            put_le(image, data.offset + offset, 8, read_le(image, data.offset + offset, 8) - base + new_base);
            ++moved;
        }
        at += block;
    }
    put_le(image, PE_OPTIONAL + 24, 8, new_base);
    return moved;
}

static void write_image(const char *path, Blob image) {
    FILE *file = fopen(path, "wb");
    REQUIRE(file != nullptr);
    REQUIRE(fwrite(image.data, 1, image.size, file) == image.size);
    REQUIRE(fclose(file) == 0);
}

static void test_images(const Setup *s) {
    static const char SOURCE[] = "exact static \xc3\xa9\\0 text"; /* As the program spells it. */
    static const char TEXT[] = "exact static \xc3\xa9\0 text";
    static const char *const DECLARATIONS[] = {
        "static const char *const s = \"%s\";\nint main(void) { return *s == 'e' ? 0 : 1; }\n",
        "static const auto s = \"%s\";\nint main(void) { return *s == 'e' ? 0 : 1; }\n",
        "int main(void) { static const char *const s = \"%s\"; return *s == 'e' ? 0 : 1; }\n",
        "int main(void) { static const auto s = \"%s\"; return *s == 'e' ? 0 : 1; }\n",
    };
    for (size_t i = 0; i < sizeof DECLARATIONS / sizeof *DECLARATIONS; ++i) {
        const char *hole = strstr(DECLARATIONS[i], "%s");
        char program[256];
        int n = snprintf(program, sizeof program, "%.*s%s%s", (int)(hole - DECLARATIONS[i]), DECLARATIONS[i], SOURCE,
                         hole + 2);
        REQUIRE(n > 0 && (size_t)n < sizeof program);
        write_file(s->source, program);
        static const char *const ELF[] = { "--target=x86_64-linux-gnu", "--target=aarch64-linux-gnu" };
        for (size_t t = 0; t < 2; ++t) {
            require_compiled(s, "--backend=native", ELF[t], s->source);
            Blob image = read_file(s->program);
            require_pointer_to(image, elf_section(image, ".data"), elf_section(image, ".rodata"), TEXT, sizeof TEXT);
            free(image.data);
        }
        require_compiled(s, "--backend=native", "--target=x86_64-windows-msvc", s->source);
        Blob image = read_file(s->program);
        require_pointer_to(image, pe_section(image, ".data"), pe_section(image, ".rdata"), TEXT, sizeof TEXT);
        REQUIRE(rebase_pe(image, 0x150000000) == 1);
        require_pointer_to(image, pe_section(image, ".data"), pe_section(image, ".rdata"), TEXT, sizeof TEXT);
        free(image.data);
    }

    /* Without pointers there is nothing to move, and no section for it. */
    write_file(s->source, "int main(void) { static const int a[2] = {1, 2}; return a[0] == 1 ? 0 : 1; }\n");
    require_compiled(s, "--backend=native", "--target=x86_64-windows-msvc", s->source);
    Blob plain = read_file(s->program);
    REQUIRE(pe_section(plain, ".data").size > 0 && pe_section(plain, ".reloc").size == 0);
    free(plain.data);

    /* Windows maps KUSER_SHARED_DATA at 0x7ffe0000, so this image cannot load at
     * its base and its pointers are right only if the loader moves them. */
    require_compiled(s, "--backend=native", "--target=x86_64-windows-msvc", "tests/static_init/pointers.sc");
    Blob moved = read_file(s->program);
    REQUIRE(rebase_pe(moved, 0x7ffe0000) == 13);
    write_image(s->program, moved);
    free(moved.data);
    if (s->has_wine) require_output(s, TEST_RUN_WINE, "static pointers ok");
    puts("PASS string pointers: exact bytes in ELF x86-64, ELF AArch64 and PE images, and base relocations");
}

/* ------------------------------------------------------------------------- */

typedef struct Rejection {
    const char *filcc; /* Expected code, or nullptr if Backend A may accept it. */
    const char *native;
    const char *program;
} Rejection;

static const Rejection REJECTIONS[] = {
    { "SC0801", "SC0802", "static int f(void) { return 4; }\nstatic const int x = f();\nint main(void) { return x; }\n" },
    { "SC0801", "SC0802", "static int f(void) { return 4; }\nint main(void) { static const int x = f(); return x; }\n" },
    { "SC0801", "SC0802", "int main(int argc, char **argv) { (void)argv; static const int x = argc; return x; }\n" },
    { "SC0801", "SC0802", "static const int x = 7 / 0;\nint main(void) { return x; }\n" },
    { "SC0801", "SC0802", "static const int x = 1 << 32;\nint main(void) { return x; }\n" },
    { "SC0801", "SC0802", "static const int x = 2147483647 + 1;\nint main(void) { return x; }\n" },
    { "SC0801", "SC0802", "#include <stdint.h>\nstatic const uint8_t x = 300.0;\nint main(void) { return x; }\n" },
    { "SC0801", "SC0802", "struct S { char name[3]; };\nstatic const struct S x = { \"abcd\" };\nint main(void) { return x.name[0]; }\n" },
    { "SC0801", "SC0802", "static int f(void) { return 4; }\nstruct S { int a; int b; };\n"
                          "static const struct S x = { 1, f() };\nint main(void) { return x.b; }\n" },
    { "SC0801", "SC0802", "static const int a[2] = {1, 2};\nstatic const int *const x = &a[2];\nint main(void) { return *x; }\n" },
    /* The array took the raw bytes of the literal, whatever its element type. */
    { "SC0801", "SC0802", "struct S { _BitInt(8) b[4]; };\nstatic const struct S x = { \"ab\" };\nint main(void) { return x.b[0] == 0 ? 0 : 1; }\n" },
    { "SC0801", "SC0802", "struct S { char b[4][1]; };\nstatic const struct S x = { \"ab\" };\nint main(void) { return x.b[0][0]; }\n" },
    /* In automatic storage every string literal was a silent array of zeros. */
    { "SC0801", "SC0802", "struct S { char name[3]; };\nint main(void) { struct S x = { \"abcd\" }; return x.name[0]; }\n" },
    { "SC0801", "SC0802", "struct S { char name[3]; };\nint main(void) { return ((struct S){ .name = \"abcd\" }).name[0]; }\n" },
    { "SC0801", "SC0802", "#include <stdint.h>\nstruct S { uint16_t u[4]; };\nint main(void) { struct S x = { \"ab\" }; return x.u[0]; }\n" },
    { "SC0801", "SC0802", "enum E : unsigned char { A, B };\nstruct S { enum E e[4]; };\n"
                          "int main(void) { struct S x = { \"ab\" }; return x.e[0] == A ? 0 : 1; }\n" },
    { nullptr, "SC0802", "struct S { bool b[4]; };\nint main(void) { struct S x = { \"ab\" }; return x.b[0] ? 0 : 1; }\n" },
    /* This copied the slice's pointer into the array. */
    { "SC0801", "SC0802", "#include <stdint.h>\nstruct S { uint8_t b[4]; };\n"
                          "int main(void) { struct S x = { sc_bytes(\"ab\") }; return x.b[0]; }\n" },
    /* Backend A folds these reads of constant objects as an extension. */
    { nullptr, "SC0802", "static const int a[2] = {1, 2};\nstatic const int x = a[1];\nint main(void) { return x == 2 ? 0 : 1; }\n" },
    { nullptr, "SC0802", "static const char *const a = \"a\";\nstatic const char *const x = a;\nint main(void) { return *x == 'a' ? 0 : 1; }\n" },
    { nullptr, "SC0802", "struct S { int a; };\nstatic const struct S a = {3};\nstatic const struct S x = a;\n"
                         "int main(void) { return x.a == 3 ? 0 : 1; }\n" },
    /* A slice in static storage was a silent zero length. */
    { "SC0214", "SC0214", "#include <stdint.h>\n#include <stddef.h>\nstatic const uint8_t a[3] = {1, 2, 3};\n"
                          "static const uint8_t[_Slice] x = a[0..3];\nint main(void) { return x.len == 3 ? 0 : 1; }\n" },
    { "SC0214", "SC0214", "#include <stdint.h>\n#include <stddef.h>\nint main(void) { static const uint8_t a[3] = {1, 2, 3};\n"
                          "static const uint8_t[_Slice] x = a[0..3]; return x.len == 3 ? 0 : 1; }\n" },
    { "SC0214", "SC0214", "#include <stdint.h>\n#include <stddef.h>\nstruct S { const uint8_t[_Slice] s; };\n"
                          "static const uint8_t a[3] = {1, 2, 3};\nstatic const struct S x = { a[0..3] };\n"
                          "int main(void) { return x.s.len == 3 ? 0 : 1; }\n" },
    /* A mutable slice is not Sync, which stays the first thing to report. */
    { "SC0702", "SC0702", "static const int m = 0;\n[[sc::guarded_by(m)]] static int a[2] = {1, 2};\n"
                          "struct S { int s[_Slice]; };\nstatic const struct S x = { a[0..2] };\nint main(void) { return 0; }\n" },
    { "SC0214", "SC0214", "#include <stdint.h>\n#include <stddef.h>\nstatic const uint8_t[_Slice] x = \"abc\";\n"
                          "int main(void) { return x.len == 3 ? 0 : 1; }\n" },
};

static void require_rejected(const Setup *s, const char *backend, const char *option, const char *code) {
    Result r = compile(s, backend, option, s->source);
    char expected[32];
    snprintf(expected, sizeof expected, "error[%s]", code);
    if (r.status == 0 || strstr(r.err.data, expected) == nullptr) {
        Blob program = read_file(s->source);
        fprintf(stderr, "%s: expected %s for:\n%s\ngot status %d:\n%s", backend, code, program.data, r.status, r.err.data);
    }
    REQUIRE(r.status == 1 && strstr(r.err.data, expected) != nullptr && access(s->program, F_OK) != 0);
    free_result(r);
}

/* What tests/static_init/embedded_nul.sc writes, in order. */
static const char NUL_BYTES[] =
    "ab\0cd" "ef\0gh\0" "\0" "\0\0x" "y\0001;" "z\0\0"
    "wx\0yz\0\0\0" "op\0qr\0\0\0" "st\0uv\0\0\0"
    "AB\0CD";

static void require_bytes(const Setup *s, const Target *t, const char *source, const char *expected, size_t size) {
    require_compiled(s, t->backend, t->option, source);
    if (!can_run(s, t->runner)) return;
    Result r = run_target(t->runner, (const char *const[]){ s->program, nullptr }, (RunOptions){ .seconds = SECONDS });
    if (r.status != 0 || r.out.size != size || memcmp(r.out.data, expected, size) != 0) {
        fprintf(stderr, "%s %s %s: status %d, expected %zu bytes, got %zu:", source, t->backend,
                t->option != nullptr ? t->option : "", r.status, size, r.out.size);
        for (size_t i = 0; i < r.out.size; ++i) fprintf(stderr, " %02x", (unsigned)(unsigned char)r.out.data[i]);
        fprintf(stderr, "\n%s", r.err.data);
    }
    REQUIRE(r.status == 0 && r.out.size == size && memcmp(r.out.data, expected, size) == 0);
    free_result(r);
}

static void test_embedded_nul(const Setup *s) {
    static const char *const BACKENDS[] = { "--backend=filcc", "--backend=native" };
    write_file(s->source, "int main(void) { return sc_write_stdout(\"ab\\0cd\", 5) == 5 ? 0 : 1; }\n");
    for (size_t i = 0; i < sizeof TARGETS / sizeof *TARGETS; ++i) {
        require_bytes(s, &TARGETS[i], s->source, "ab\0cd", 5);
        require_bytes(s, &TARGETS[i], "tests/static_init/embedded_nul.sc", NUL_BYTES, sizeof NUL_BYTES - 1);
    }
    /* The literal's extent is its 5 bytes and its own NUL. */
    write_file(s->source, "int main(void) { return sc_write_stdout(\"ab\\0cd\", 7) == 7 ? 0 : 1; }\n");
    for (size_t i = 0; i < 2; ++i) require_rejected(s, BACKENDS[i], nullptr, "SC0225");

    /* Checked code cannot read past the first NUL behind a `const char *`, so
     * look for the whole literal in the program. */
    static const char *const POINTERS[] = {
        "int main(void) { const char *s = \"head\\0tail\"; return *s == 'h' ? 0 : 1; }\n",
        "struct S { const char *s; };\nint main(void) { struct S x = { \"head\\0tail\" }; return *x.s == 'h' ? 0 : 1; }\n",
        "static int f(const char *s) { return *s; }\nint main(void) { return f(\"head\\0tail\") == 'h' ? 0 : 1; }\n",
        "int main(int argc, char **argv) { (void)argv; const char *s = argc > 9 ? \"x\" : \"head\\0tail\"; return *s == 'h' ? 0 : 1; }\n",
    };
    static const char *const LINKED[] = { "--target=x86_64-linux-gnu", "--target=aarch64-linux-gnu",
        "--target=x86_64-windows-msvc", "--target=x86_64-macos", "--target=aarch64-macos" };
    for (size_t i = 0; i < sizeof POINTERS / sizeof *POINTERS; ++i) {
        write_file(s->source, POINTERS[i]);
        for (size_t t = 0; t < sizeof LINKED / sizeof *LINKED; ++t) {
            require_compiled(s, "--backend=native", LINKED[t], s->source);
            Blob image = read_file(s->program);
            REQUIRE(contains(image, "head\0tail", sizeof "head\0tail"));
            free(image.data);
        }
    }
    printf("PASS embedded NULs: %zu exact bytes on filcc and native, whole literals behind pointers on 5 targets\n",
           sizeof NUL_BYTES - 1);
}

static void test_rejections(const Setup *s) {
    for (size_t i = 0; i < sizeof REJECTIONS / sizeof *REJECTIONS; ++i) {
        const Rejection *c = &REJECTIONS[i];
        write_file(s->source, c->program);
        if (c->filcc != nullptr) {
            require_rejected(s, "--backend=filcc", nullptr, c->filcc);
        } else {
            require_compiled(s, "--backend=filcc", nullptr, s->source);
            require_output(s, TEST_RUN_FILC, "");
        }
        require_rejected(s, "--backend=native", nullptr, c->native);
        require_rejected(s, "--backend=native", "--target=aarch64-linux-gnu", c->native);
        require_rejected(s, "--backend=native", "--target=x86_64-windows-msvc", c->native);
    }

    /* The Mach-O linker writes no rebase fixups; numbers need none. */
    static const char *const MACOS[] = { "--target=aarch64-macos", "--target=x86_64-macos" };
    static const char *const POINTERS[] = {
        "static const char *const s = \"abc\";\nint main(void) { return *s; }\n",
        "int main(void) { static const auto s = \"abc\"; return *s; }\n",
        "static const int a = 1;\nstatic const int *const s = &a;\nint main(void) { return *s; }\n",
    };
    for (size_t t = 0; t < 2; ++t) {
        for (size_t i = 0; i < sizeof POINTERS / sizeof *POINTERS; ++i) {
            write_file(s->source, POINTERS[i]);
            require_rejected(s, "--backend=native", MACOS[t], "SC0802");
        }
        require_compiled(s, "--backend=native", MACOS[t], "tests/static_init/values.sc");
    }
    printf("PASS static initializer rejections: %zu programs, and pointers on macOS targets\n",
           sizeof REJECTIONS / sizeof *REJECTIONS);
}

/* ------------------------------------------------------------------------- */

static void test_subscript_traps(const Setup *s) {
    /* `i` and `j` are not known at compile time; b[2] is outside a. */
    static const char *const READS[] = {
        "a[b[i[0]]]", "sa[sb[i[0]]]", "sa[b[i[0]]]", "a[sb[i[0]]]", "a[b[i[1]]]", "sa[sb[i[1]]]", "a[b[c[i[0]]]]",
    };
    static const Target TRAPS[] = {
        { "--backend=filcc", nullptr, TEST_RUN_FILC },
        { "--backend=native", nullptr, TEST_RUN_DIRECT },
        { "--backend=native", "--target=aarch64-linux-gnu", TEST_RUN_QEMU_A64 },
    };
    for (size_t i = 0; i < sizeof READS / sizeof *READS; ++i) {
        char program[1024];
        int n = snprintf(program, sizeof program,
            "#include <stddef.h>\n"
            "int main(int argc, char **argv) { (void)argv;\n"
            "int a[3] = {10, 20, 30}; size_t b[3] = {2, 0, 7}; size_t c[3] = {0, 1, 2};\n"
            "size_t i[2] = {(size_t)argc + 1, (size_t)argc + 2};\n"
            "int[_Slice] sa = a[0..3]; size_t[_Slice] sb = b[0..3];\n"
            "if (sa.len == 0 || sb.len == 0 || c[0] != 0 || i[1] == 0) return 3;\n"
            "sc_print(\"before\"); return %s; }\n", READS[i]);
        REQUIRE(n > 0 && (size_t)n < sizeof program);
        write_file(s->source, program);
        for (size_t t = 0; t < sizeof TRAPS / sizeof *TRAPS; ++t) {
            require_compiled(s, TRAPS[t].backend, TRAPS[t].option, s->source);
            if (!can_run(s, TRAPS[t].runner)) continue;
            Result r = run_target(TRAPS[t].runner, (const char *const[]){ s->program, nullptr },
                                  (RunOptions){ .seconds = SECONDS });
            REQUIRE(r.status == target_trap_status(TRAPS[t].runner) && strcmp(r.out.data, "before") == 0);
            free_result(r);
        }
    }

    static const char *const MALFORMED[] = {
        "int main(void) { int a[2] = {}; int b[2] = {}; return a[b[0]; }\n",
        "int main(void) { int a[2] = {}; return a[0]]; }\n",
        "int main(void) { int a[2] = {}; return (a[0]]); }\n",
        "int main(void) { int a[2] = {}; return a[[0]]; }\n",
        "[[nodiscard] ] int f(void) { return 0; }\nint main(void) { return f(); }\n",
    };
    for (size_t i = 0; i < sizeof MALFORMED / sizeof *MALFORMED; ++i) {
        write_file(s->source, MALFORMED[i]);
        require_rejected(s, "--backend=native", nullptr, "SC0110");
    }
    printf("PASS nested subscripts: %zu out-of-bounds reads trap on both backends, stray brackets rejected\n",
           sizeof READS / sizeof *READS);
}

int main(int argc, char **argv) {
    REQUIRE(argc == 2);
    const char *slash = strrchr(argv[1], '/');
    REQUIRE(slash != nullptr);
    char work[PATH_SIZE];
    int n = snprintf(work, sizeof work, "%.*s/static-init.XXXXXX", (int)(slash - argv[1]), argv[1]);
    REQUIRE(n > 0 && (size_t)n < sizeof work - 16);
    REQUIRE(mkdtemp(work) != nullptr);

    Setup s = {
        .compiler = argv[1],
        .has_qemu = access("/usr/bin/qemu-aarch64", X_OK) == 0,
        .has_wine = access("/usr/bin/wine", X_OK) == 0 && access("/usr/bin/firejail", X_OK) == 0,
    };
    REQUIRE(snprintf(s.source, sizeof s.source, "%s/probe.sc", work) < (int)sizeof s.source);
    REQUIRE(snprintf(s.program, sizeof s.program, "%s/probe.exe", work) < (int)sizeof s.program);
    REQUIRE(snprintf(s.generated, sizeof s.generated, "%s/probe.exe.c", work) < (int)sizeof s.generated);

    /* Never the user's ~/.wine; `make test` uses the same private prefix. */
    if (s.has_wine && getenv("WINEPREFIX") == nullptr) {
        char build[PATH_SIZE], prefix[PATH_SIZE + 16];
        REQUIRE(snprintf(build, sizeof build, "%.*s", (int)(slash - argv[1]), argv[1]) < (int)sizeof build);
        char *root = realpath(build, nullptr);
        REQUIRE(root != nullptr && snprintf(prefix, sizeof prefix, "%s/wine-legacy", root) < (int)sizeof prefix);
        REQUIRE(setenv("WINEPREFIX", prefix, 1) == 0);
        free(root);
    }

    test_fixture(&s, "tests/static_init/values.sc", "static values ok");
    test_fixture(&s, "tests/static_init/pointers.sc", "static pointers ok");
    test_fixture(&s, "tests/static_init/subscripts.sc", "nested subscripts ok");
    test_fixture(&s, "tests/static_init/automatic_strings.sc", "automatic strings ok");
    test_embedded_nul(&s);
    test_images(&s);
    test_rejections(&s);
    test_subscript_traps(&s);

    remove_outputs(&s);
    REQUIRE(unlink(s.source) == 0 && rmdir(work) == 0);
    printf("PASS [static_init_wf_test] static values, string pointers, fail-closed initializers & nested subscripts "
           "(filcc + native x86-64%s%s)\n", s.has_qemu ? ", AArch64" : "", s.has_wine ? ", Win64" : "");
    return 0;
}
