#define _POSIX_C_SOURCE 200809L

#include "filcc_workflows.h"

#include <ctype.h>
#include <elf.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <regex.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

typedef struct Section {
    Elf64_Shdr header;
    Blob data;
} Section;

typedef struct Frame {
    uint64_t start, end;
    const char *row;
} Frame;

typedef struct Frames {
    Blob dump;
    Frame entries[512];
    size_t count;
} Frames;

static const char variables[] = "tests/m11b/variables.sc";
static const char unwind[] = "tests/m11a/unwind.sc";
static const char caller[] = "tests/m11c/caller.sc";
static const char checks[] = "tests/m11c/checks.sc";
static const TestBackend isas[] = { BACKEND_SSE2, BACKEND_AVX2, BACKEND_NEON };
static const char *const isa_names[] = { "sse2", "avx2", "neon" };

static bool has(Blob text, const char *str) { return strstr(text.data, str) != nullptr; }
static bool matches(const char *text, const char *pattern) {
    regex_t regex;
    REQUIRE(regcomp(&regex, pattern, REG_EXTENDED | REG_NEWLINE | REG_NOSUB) == 0);
    int result = regexec(&regex, text, 0, nullptr, 0);
    regfree(&regex);
    return result == 0;
}

static const void *image_at(Blob image, uint64_t off, uint64_t size) {
    REQUIRE(off <= image.size && size <= image.size - off);
    return image.data + off;
}

static Elf64_Ehdr elf_header(Blob image) {
    Elf64_Ehdr head;
    memcpy(&head, image_at(image, 0, sizeof head), sizeof head);
    REQUIRE(memcmp(head.e_ident, ELFMAG, SELFMAG) == 0 && head.e_ident[EI_CLASS] == ELFCLASS64 &&
            head.e_ident[EI_DATA] == ELFDATA2LSB && head.e_shentsize == sizeof(Elf64_Shdr));
    return head;
}

static Elf64_Shdr section_header(Blob image, Elf64_Ehdr head, unsigned index) {
    Elf64_Shdr sh;
    REQUIRE(index < head.e_shnum);
    memcpy(&sh, image_at(image, head.e_shoff + (uint64_t)index * head.e_shentsize, sizeof sh), sizeof sh);
    return sh;
}

static Section section(Blob image, const char *name) {
    Elf64_Ehdr head = elf_header(image);
    Elf64_Shdr names = section_header(image, head, head.e_shstrndx);
    const char *strings = image_at(image, names.sh_offset, names.sh_size);
    for (unsigned i = 0; i < head.e_shnum; ++i) {
        Elf64_Shdr sh = section_header(image, head, i);
        REQUIRE(sh.sh_name < names.sh_size);
        REQUIRE(memchr(strings + sh.sh_name, '\0', names.sh_size - sh.sh_name) != nullptr);
        if (strcmp(strings + sh.sh_name, name) == 0) {
            REQUIRE(sh.sh_type == SHT_PROGBITS && sh.sh_size != 0);
            return (Section){ sh, { (char *)image_at(image, sh.sh_offset, sh.sh_size), sh.sh_size } };
        }
    }
    return (Section){};
}

static void sections_equal(Blob a, Blob b, const char *name) {
    Section x = section(a, name), y = section(b, name);
    REQUIRE(x.data.size != 0 && x.header.sh_addr == y.header.sh_addr &&
            x.header.sh_flags == y.header.sh_flags && blob_equal(x.data, y.data));
}

static Blob verify_dwarf(const char *binary, Blob image) {
    static const char *const names[] = { ".debug_info", ".debug_abbrev", ".debug_line", ".debug_str",
        ".debug_rnglists", ".debug_loclists" };
    for (size_t i = 0; i < 6; ++i) {
        Section dwarf = section(image, names[i]);
        REQUIRE(dwarf.data.size != 0 && dwarf.header.sh_addr == 0 && dwarf.header.sh_flags == 0 &&
                dwarf.header.sh_link == 0 && dwarf.header.sh_info == 0 && dwarf.header.sh_addralign == 1);
    }
    Blob dump = command_output((const char *const[]){ "readelf", "--debug-dump=info,abbrev,line,str,loc,ranges",
        binary, nullptr });
    static const char *const required[] = { "DW_TAG_compile_unit", "DW_AT_stmt_list", "DW_AT_low_pc",
        "DW_AT_high_pc", "DW_TAG_subprogram", "DW_OP_call_frame_cfa", "DW_TAG_formal_parameter",
        "DW_TAG_variable", "DW_TAG_base_type", "DW_TAG_structure_type" };
    for (size_t i = 0; i < sizeof required / sizeof required[0]; ++i) REQUIRE(has(dump, required[i]));
    Section info = section(image, ".debug_info"), line = section(image, ".debug_line");
    REQUIRE(info.data.size >= 12 && !memcmp(info.data.data + 4, "\x05\0\x01\x08\0\0\0\0", 8));
    REQUIRE(line.data.size >= 12 && !memcmp(line.data.data + 4, "\x05\0\x08\0", 4));
    REQUIRE(section(image, ".debug_ranges").data.size == 0 && section(image, ".debug_loc").data.size == 0);
    if (tool_available("llvm-dwarfdump")) {
        Blob verify = command_output((const char *const[]){ "llvm-dwarfdump", "--verify", binary, nullptr });
        REQUIRE(has(verify, "No errors.") && !has(verify, "warning:"));
        free(verify.data);
    }
    return dump;
}

static void same_debug_code(const char *plain, const char *debug) {
    Blob a = read_file(plain), b = read_file(debug);
    REQUIRE(section(a, ".debug_info").data.size == 0);
    sections_equal(a, b, ".text");
    sections_equal(a, b, ".eh_frame");
    free(a.data);
    free(b.data);
}

static size_t count_word(const char *text, const char *value) {
    size_t n = 0, len = strlen(value);
    for (const char *p = strstr(text, value); p != nullptr; p = strstr(p + len, value)) ++n;
    return n;
}

static Frames read_frames(const char *binary, Blob image, bool arm) {
    Section frame = section(image, ".eh_frame");
    REQUIRE(frame.data.size >= 4 && frame.header.sh_flags == SHF_ALLOC && frame.header.sh_addr % 8 == 0);
    unsigned char terminator[4] = {};
    REQUIRE(memcmp(frame.data.data + frame.data.size - 4, terminator, 4) == 0);
    Elf64_Ehdr head = elf_header(image);
    REQUIRE(head.e_phentsize == sizeof(Elf64_Phdr));
    unsigned loads = 0;
    Elf64_Phdr final = {};
    uint64_t page = arm ? 0x10000 : 0x1000;
    for (unsigned i = 0; i < head.e_phnum; ++i) {
        Elf64_Phdr ph;
        memcpy(&ph, image_at(image, head.e_phoff + (uint64_t)i * head.e_phentsize, sizeof ph), sizeof ph);
        if (ph.p_type != PT_LOAD) continue;
        if (loads != 0) REQUIRE(final.p_memsz != 0 &&
            (final.p_vaddr + final.p_memsz - 1) / page < frame.header.sh_addr / page);
        ++loads;
        final = ph;
    }
    REQUIRE(loads > 1 && final.p_vaddr == frame.header.sh_addr && final.p_memsz == frame.data.size &&
            final.p_flags == PF_R && final.p_vaddr % page == final.p_offset % page);
    Blob raw = command_output((const char *const[]){ "readelf", "--debug-dump=frames", binary, nullptr });
    REQUIRE(matches(raw.data, "^00000000 [0-9a-f]+ 00000000 CIE$") &&
            has(raw, arm ? "Return address column: 30" : "Return address column: 16") &&
            has(raw, "ZERO terminator"));
    Frames frames = { .dump = command_output((const char *const[]){ "readelf", "--debug-dump=frames-interp", binary, nullptr }) };
    for (const char *p = frames.dump.data; *p != '\0'; ) {
        uint64_t lo, hi;
        const char *next = strchr(p, '\n');
        if (isxdigit((unsigned char)*p) &&
            sscanf(p, "%*x %*x %*x FDE cie=00000000 pc=%" SCNx64 "..%" SCNx64, &lo, &hi) == 2) {
            REQUIRE(next != nullptr && lo < hi && frames.count < sizeof frames.entries / sizeof frames.entries[0]);
            if (frames.count != 0) REQUIRE(frames.entries[frames.count - 1].end <= lo);
            frames.entries[frames.count++] = (Frame){ lo, hi, next + 1 };
        }
        if (next == nullptr) break;
        p = next + 1;
    }
    REQUIRE(frames.count != 0 && frames.count == count_word(raw.data, " FDE "));
    free(raw.data);
    if (tool_available("llvm-dwarfdump")) {
        Blob dump = command_output((const char *const[]){ "llvm-dwarfdump", "--eh-frame", binary, nullptr });
        REQUIRE(has(dump, ".eh_frame contents:") && count_word(dump.data, " FDE ") == frames.count);
        free(dump.data);
    }
    return frames;
}

static bool frame_matches(const Frames *frames, uint64_t start, uint64_t end) {
    size_t found = 0;
    for (size_t i = 0; i < frames->count; ++i)
        found += frames->entries[i].start == start && frames->entries[i].end == end;
    return found == 1;
}

static void verify_subprogram_ranges(Blob dwarf, const Frames *frames, Section text) {
    size_t count = 0;
    bool procedure = false, low = false;
    uint64_t start = 0;
    char *state;
    for (char *row = strtok_r(dwarf.data, "\n", &state); row != nullptr; row = strtok_r(nullptr, "\n", &state)) {
        const char *p = row + strspn(row, " \t");
        const char *die = *p == '<' ? strchr(p, '>') : nullptr;
        if (die != nullptr && die[1] == '<') {
            REQUIRE(!low);
            procedure = strstr(p, "(DW_TAG_subprogram)") != nullptr;
        }
        if (!procedure) continue;
        const char *colon = strchr(p, ':');
        uint64_t number;
        if (colon == nullptr || sscanf(colon + 1, " 0x%" SCNx64, &number) != 1) continue;
        if (strstr(p, "DW_AT_low_pc") != nullptr) { start = number; low = true; }
        if (strstr(p, "DW_AT_high_pc") != nullptr) {
            REQUIRE(low && frame_matches(frames, start, start + number));
            low = false;
            ++count;
        }
    }
    REQUIRE(!low && count + 1 == frames->count && frames->entries[0].start == text.header.sh_addr &&
            frames->entries[frames->count - 1].end == text.header.sh_addr + text.data.size);
}

static void source_location(Path out, const char *source, const char *marker) {
    FILE *file = fopen(source, "r");
    REQUIRE(file != nullptr);
    char *row = nullptr;
    size_t cap = 0;
    unsigned lineno = 0, match = 0;
    while (getline(&row, &cap, file) >= 0) {
        ++lineno;
        if (strstr(row, marker) != nullptr) {
            REQUIRE(match == 0);
            match = lineno;
        }
    }
    free(row);
    REQUIRE(fclose(file) == 0 && match != 0);
    path_format(out, "%s:%u", source, match);
}

typedef struct Debugger {
    const char *gdb, *emulator;
    bool remote, avx;
} Debugger;

static Debugger debugger(bool arm, bool avx) {
    return (Debugger){ arm && tool_available("gdb-multiarch") ? "gdb-multiarch" : "gdb",
                       arm ? "qemu-aarch64" : "qemu-x86_64", arm || (avx && !native_avx2()), avx };
}

static Result debug_result(Debugger *d, const char *binary, const char *const inferior[],
                           const char *native_run, const char *const setup[], const char *const after[]) {
    Path work = "/tmp/safec23-gdb.XXXXXX", socket_path, connection;
    pid_t guest = 0;
    if (d->remote) {
        REQUIRE(tool_available(d->emulator) && mkdtemp(work) != nullptr);
        path_format(socket_path, "%s/socket", work);
        path_format(connection, "target remote %s", socket_path);
        Args guest_args = {};
        add_arg(&guest_args, d->emulator);
        if (d->avx) append_args(&guest_args, (const char *const[]){ "-cpu", "max", nullptr });
        append_args(&guest_args, (const char *const[]){ "-g", socket_path, binary, nullptr });
        append_args(&guest_args, inferior);
        guest = fork();
        REQUIRE(guest >= 0);
        if (guest == 0) {
            int null = open("/dev/null", O_RDWR);
            if (null < 0 || dup2(null, 1) < 0 || dup2(null, 2) < 0) _exit(126);
            close(null);
            execvp(guest_args.items[0], (char *const *)guest_args.items);
            _exit(127);
        }
        struct stat info;
        bool ready = false;
        for (unsigned tries = 0; tries < 100; ++tries) {
            if (stat(socket_path, &info) == 0 && S_ISSOCK(info.st_mode)) { ready = true; break; }
            nanosleep(&(struct timespec){ .tv_nsec = 50000000 }, nullptr);
        }
        if (!ready) kill(guest, SIGKILL);
        REQUIRE(ready);
    }
    Args args = {};
    append_args(&args, (const char *const[]){ "timeout", "-k", "5", "30", d->gdb, "-q", "-nx", "--batch",
        "-iex", "set debuginfod enabled off", "-ex", "set disable-randomization off", nullptr });
    if (guest != 0) append_args(&args, (const char *const[]){ "-ex", connection, nullptr });
    append_args(&args, setup);
    append_args(&args, (const char *const[]){ "-ex", guest != 0 ? "continue" : native_run, nullptr });
    append_args(&args, after);
    add_arg(&args, binary);
    Result r = run_command(args.items);
    if (guest != 0) {
        kill(guest, SIGKILL);
        while (waitpid(guest, nullptr, 0) < 0 && errno == EINTR) {}
        if (unlink(socket_path) < 0) REQUIRE(errno == ENOENT);
        REQUIRE(rmdir(work) == 0);
    } else if (has(r.err, "ptrace: Operation not permitted") || has(r.out, "ptrace: Operation not permitted")) {
        free_result(r);
        d->remote = true;
        return debug_result(d, binary, inferior, native_run, setup, after);
    }
    return r;
}

static void add_break(Args *args, Path command, const char *location) {
    path_format(command, "tbreak %s", location);
    append_args(args, (const char *const[]){ "-ex", command, nullptr });
}

static void check_gdb_status(const char *name, Result r) {
    if (r.status != 0 || r.err.size != 0) {
        fprintf(stderr, "FAIL %s GDB exited %d\n%s%s", name, r.status, r.out.data, r.err.data);
        exit(1);
    }
}

static size_t m11b_lines(const char *binary, const char *probe, const char *target, uint64_t text_pc) {
    Blob table = command_output((const char *const[]){ "llvm-dwarfdump", "--debug-line", binary, nullptr });
    Blob located = command_output((const char *const[]){ probe, target, nullptr });
    char names[32][64] = {};
    unsigned last_file = 0;
    char *state;
    /* Keep LLVM's original rows for address lookup, including repeated PCs. */
    char *file_table = strdup(table.data);
    REQUIRE(file_table != nullptr);
    for (char *p = strtok_r(file_table, "\n", &state); p != nullptr; p = strtok_r(nullptr, "\n", &state)) {
        unsigned file;
        char raw[256];
        if (sscanf(p, "file_names[ %u]", &file) == 1) {
            REQUIRE(file < 32);
            last_file = file;
        } else if (sscanf(p, " name: \"%255[^\"]", raw) == 1) {
            const char *name = strrchr(raw, '/');
            name = name == nullptr ? raw : name + 1;
            REQUIRE(strlen(name) < sizeof names[0]);
            strcpy(names[last_file], name);
        }
    }
    free(file_table);
    size_t count = 0;
    for (char *p = strtok_r(located.data, "\n", &state); p != nullptr; p = strtok_r(nullptr, "\n", &state)) {
        uint64_t start;
        unsigned line, column;
        char filename[64];
        if (sscanf(p, "location %" SCNx64 " %*x %63[^:]:%u:%u", &start, filename, &line, &column) != 4) continue;
        Path key;
        path_format(key, "\n0x%016" PRIx64, text_pc + start);
        const char *row = strstr(table.data, key);
        while (row != nullptr) {
            const char *end = strchr(row + 1, '\n');
            const char *seq = strstr(row + 1, "end_sequence");
            if (seq == nullptr || (end != nullptr && seq > end)) break;
            row = strstr(row + 1, key);
        }
        unsigned actual_line = 0, actual_column = 0, actual_file = 0;
        REQUIRE(row != nullptr && sscanf(row + strlen(key), "%u %u %u", &actual_line, &actual_column, &actual_file) == 3);
        REQUIRE(actual_file < 32 && strcmp(names[actual_file], filename) == 0 &&
                actual_line == line && actual_column == column);
        ++count;
    }
    free(table.data);
    free(located.data);
    REQUIRE(count > 100);
    return count;
}

static void m11b_debugger(TestBackend isa, const char *var_image, const char *unwind_image) {
    Debugger d = debugger(isa == BACKEND_NEON, false);
    if (!tool_available(d.gdb) || (d.remote && !tool_available(d.emulator))) return;
    Path file, stop, message;
    source_location(file, variables, "DWARF_BREAK");
    path_format(stop, "break %s", file);
    const char *colon = strrchr(file, ':');
    REQUIRE(colon != nullptr);
    path_format(message, "file %s, line %s", variables, colon + 1);
    const char *const setup[] = { "-ex", stop, nullptr };
    const char *const after[] = { "-ex", "print scalar", "-ex", "print narrow", "-ex", "print view",
        "-ex", "print view.ptr[0]", "-ex", "print input", "-ex", "print inner", "-ex", "continue", nullptr };
    Result result = debug_result(&d, var_image, nullptr, "run", setup, after);
    check_gdb_status("M11b variables", result);
    REQUIRE(has(result.out, message) && has(result.out, "exited normally"));
    static const char *const values[] = { "^[$]1 = 41$", "^[$]2 = 41$",
        "^[$]3 = [{]ptr = 0x[0-9a-f]+, len = 4[}]$", "^[$]4 = 20$",
        "^[$]5 = [{]ptr = 0x[0-9a-f]+, len = 5[}]$", "^[$]6 = 42$" };
    for (size_t i = 0; i < sizeof values / sizeof values[0]; ++i) REQUIRE(matches(result.out.data, values[i]));
    free_result(result);
    Result trap = debug_result(&d, unwind_image, (const char *const[]){ "trap", nullptr }, "run trap",
                               nullptr, (const char *const[]){ "-ex", "bt", nullptr });
    check_gdb_status("M11b unwind", trap);
    /* GDB can expand an included file against the DWARF compilation directory. */
    REQUIRE(has(trap.out, "Program received signal SIG") &&
            matches(trap.out.data, "^#0  read_at \\(\\) at (/[^\n]+/)?tests/m11a/leaf\\.inc:2$") &&
            has(trap.out, "#1  forward () at tests/m11a/unwind.sc:14") &&
            has(trap.out, "#2  recurse") && has(trap.out, " in main "));
    free_result(trap);
    printf("PASS [M11b] GDB %s source breakpoint, values and inline trap\n", d.remote ? d.emulator : "native x86-64");
}

/* Drop on overwrite (ADR 0002) adds the `_sc_old` temporary and a destructor
 * call after each store: with -g the code stays byte-identical and the DWARF
 * verifies, on each ISA. */
static char overwrite_source[] =
    "#include <stdint.h>\n"
    "[[sc::drop(tok_drop)]] struct Tok { int64_t v; };\n"
    "static void tok_drop(struct Tok *t) { sc_print_i64(t->v); sc_print(\"\\n\"); }\n"
    "struct Box { struct Tok t; };\n"
    "static void put(struct Box *b, int64_t v) { b->t = (struct Tok){ .v = v }; }\n"
    "int main(int argc, char **argv) {\n"
    "    (void)argv;\n"
    "    struct Tok t = { .v = argc };\n"
    "    for (int32_t i = 0; i < 3; i++) { t = (struct Tok){ .v = 10 + i }; }\n"
    "    t = t;\n"
    "    struct Box b = { .t = { .v = 20 } };\n"
    "    put(&b, 21);\n"
    "    return 0;\n"
    "}\n";

static void overwrite_debug(const char *work) {
    Path source;
    path_format(source, "%s/overwrite.sc", work);
    put_blob(source, (Blob){ .data = overwrite_source, .size = sizeof overwrite_source - 1 });
    for (size_t i = 0; i < 3; ++i) {
        Path plain, debug;
        path_format(plain, "%s/%s-overwrite", work, isa_names[i]);
        path_format(debug, "%s-g", plain);
        build_test(isas[i], plain, (const char *const[]){ source, nullptr }, nullptr);
        build_test(isas[i], debug, (const char *const[]){ source, nullptr }, (const char *const[]){ "-g", nullptr });
        same_debug_code(plain, debug);
        Blob image = read_file(debug);
        Blob dwarf = verify_dwarf(debug, image);
        REQUIRE(has(dwarf, "_sc_old"));
        free(dwarf.data);
        free(image.data);
        printf("PASS [M11b] %s: an overwrite drop keeps .text/.eh_frame identical under -g\n", isa_names[i]);
    }
}

static void m11b(const char *probe) {
    const char *work = "build/tests/m11b";
    make_dir(work);
    Path test;
    path_format(test, "%s/backend-a", work);
    command_ok((const char *const[]){ compiler, "build", "--backend=cc", "-g", "-o", test, variables, nullptr });
    command_ok((const char *const[]){ test, nullptr });
    Blob c = read_file(test);
    REQUIRE(section(c, ".debug_info").data.size != 0);
    free(c.data);
    static const char *const bad[][4] = {
        { "check" }, { "emit-c" }, { "verify-filc" },
        { "build", "--backend=native", "--target=x86_64-windows-msvc" },
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        path_format(test, "%s/rejected", work);
        Args args = {};
        add_arg(&args, compiler);
        append_args(&args, bad[i]);
        append_args(&args, (const char *const[]){ "-g", "-o", test, variables, nullptr });
        require_result("unsupported -g", run_command(args.items), 2, "", "SC0013");
        REQUIRE(access(test, F_OK) != 0);
    }
    for (size_t i = 0; i < 3; ++i) {
        Path plain, images[2];
        const char *const source[] = { variables, unwind };
        for (size_t j = 0; j < 2; ++j) {
            path_format(plain, "%s/%s-%zu", work, isa_names[i], j);
            path_format(images[j], "%s-g", plain);
            build_test(isas[i], plain, (const char *const[]){ source[j], nullptr }, nullptr);
            build_test(isas[i], images[j], (const char *const[]){ source[j], nullptr }, (const char *const[]){ "-g", nullptr });
            same_debug_code(plain, images[j]);
            Blob image = read_file(images[j]);
            Blob dwarf = verify_dwarf(images[j], image);
            if (j == 0)
                REQUIRE(has(dwarf, "DW_OP_fbreg") && has(dwarf, "DW_OP_reg") && has(dwarf, "DW_OP_piece") &&
                        has(dwarf, "DW_TAG_lexical_block"));
            else {
                REQUIRE(has(dwarf, "DW_TAG_inlined_subroutine") && has(dwarf, "DW_AT_abstract_origin") &&
                        has(dwarf, "DW_AT_call_file") && has(dwarf, "DW_AT_call_line"));
                if (i != 1 && tool_available("llvm-dwarfdump")) {
                    size_t n = m11b_lines(images[j], probe, i == 2 ? "aarch64-linux-gnu" : "x86_64-linux-gnu",
                                           section(image, ".text").header.sh_addr);
                    printf("PASS [M11b] %s: %zu exact line/column rows\n", isa_names[i], n);
                }
            }
            free(dwarf.data);
            free(image.data);
        }
        printf("PASS [M11b] %s: 2 .text/.eh_frame byte-identical pairs and clean DWARF reads\n", isa_names[i]);
        if (i != 1) m11b_debugger(isas[i], images[0], images[1]);
    }
    overwrite_debug(work);
}

typedef struct LocationFunction {
    char name[32], span[64];
    uint64_t start, end;
} LocationFunction;

typedef struct Locations {
    LocationFunction function[32];
    size_t count;
    uint64_t normal, trap;
} Locations;

static Locations check_locations(const char *probe, const char *target, Section code, bool arm) {
    Blob raw = command_output((const char *const[]){ probe, target, nullptr });
    Locations out = {};
    bool vector = false, scalar = false, trapped = false, nested = false;
    uint64_t previous_end = 0;
    char *state;
    for (char *p = strtok_r(raw.data, "\n", &state); p != nullptr; p = strtok_r(nullptr, "\n", &state)) {
        if (strncmp(p, "function ", 9) == 0) {
            REQUIRE(out.count < sizeof out.function / sizeof out.function[0]);
            LocationFunction *f = &out.function[out.count++];
            REQUIRE(sscanf(p, "function %31s %" SCNx64 " %" SCNx64 " %63s", f->name, &f->start, &f->end, f->span) == 4);
            continue;
        }
        uint64_t lo, hi;
        char span[192];
        if (sscanf(p, "location %" SCNx64 " %" SCNx64 " %191[^\n]", &lo, &hi, span) != 3) continue;
        REQUIRE(lo >= previous_end && lo < hi && hi <= code.data.size);
        previous_end = hi;
        const uint8_t *bytes = (const uint8_t *)code.data.data + lo;
        size_t size = (size_t)(hi - lo);
        if (strcmp(span, "unwind.sc:8:26") == 0) {
            if (arm && size >= 4) {
                uint32_t op = (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
                              ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
                vector |= (op & 0xffc00000U) == 0x3dc00000U;
                scalar |= (op & 0xffe00c00U) == 0xb8600800U;
            } else if (!arm) {
                size_t i = (bytes[0] & 0xf0U) == 0x40U;
                scalar |= size > i && bytes[i] == 0x8b;
                if (size > 1 && bytes[0] == 0xf3) {
                    i = 1 + ((bytes[1] & 0xf0U) == 0x40U);
                    vector |= size > i + 1 && bytes[i] == 0x0f && bytes[i + 1] == 0x6f;
                }
            }
        }
        if (strcmp(span, "leaf.inc:2:12 read_at unwind.sc:14:12 forward unwind.sc:18:28") == 0) {
            if (!nested) out.normal = lo;
            nested = true;
            if (size == (arm ? 4u : 2u) && memcmp(bytes, arm ? "\0\0\x20\xd4" : "\x0f\x0b", size) == 0) {
                REQUIRE(!trapped);
                trapped = true;
                out.trap = lo;
            }
        }
    }
    REQUIRE(vector && scalar && trapped && nested);
    free(raw.data);
    return out;
}

static const LocationFunction *function_at(const Locations *locations, const char *name) {
    for (size_t i = 0; i < locations->count; ++i)
        if (strcmp(locations->function[i].name, name) == 0) return &locations->function[i];
    REQUIRE(false);
}

static void rule_checks(const Frames *frames, uint64_t pc, const Locations *locations, bool arm) {
    REQUIRE(frames->count == locations->count + 1 && frames->entries[0].start == pc);
    const char *trampoline = strchr(frames->entries[0].row, '\n');
    REQUIRE(trampoline != nullptr);
    const char *trampoline_end = strchr(trampoline + 1, '\n');
    REQUIRE(trampoline_end != nullptr);
    while (trampoline_end > trampoline + 1 && isblank((unsigned char)trampoline_end[-1])) --trampoline_end;
    REQUIRE(trampoline_end > trampoline + 2 && trampoline_end[-1] == 'u' &&
            isblank((unsigned char)trampoline_end[-2]));
    for (size_t i = 0; i < locations->count; ++i)
        REQUIRE(frame_matches(frames, pc + locations->function[i].start, pc + locations->function[i].end));
    const LocationFunction *recurse = function_at(locations, "recurse");
    const Frame *frame = nullptr;
    for (size_t i = 0; i < frames->count; ++i)
        if (frames->entries[i].start == pc + recurse->start) frame = &frames->entries[i];
    REQUIRE(frame != nullptr);
    char columns[256];
    REQUIRE(sscanf(frame->row, "%255[^\n]", columns) == 1);
    char *state;
    size_t field = 0, saved = 99, fp = 99, ra = 99;
    for (char *token = strtok_r(columns, " \t", &state); token != nullptr; token = strtok_r(nullptr, " \t", &state)) {
        if (strcmp(token, arm ? "x19" : "rbx") == 0) saved = field;
        if (strcmp(token, arm ? "x29" : "rbp") == 0) fp = field;
        if (strcmp(token, "ra") == 0) ra = field;
        ++field;
    }
    REQUIRE(saved < field && fp < field && ra < field && field <= 32);
    const char *row = strchr(frame->row, '\n');
    size_t restored = 0;
    bool spilled = false, trap_valid = false, have_first = false, have_second = false, have_entry = false;
    const char *entry_rule = arm ? "sp+0" : "rsp+8";
    while (row != nullptr && row[1] != '\n') {
        ++row;
        char copy[256];
        int read = 0;
        if (sscanf(row, "%255[^\n]%n", copy, &read) != 1) break;
        row += read;
        char *tokens[32], *save;
        size_t n = 0;
        for (char *t = strtok_r(copy, " \t", &save); t != nullptr && n < 32; t = strtok_r(nullptr, " \t", &save))
            tokens[n++] = t;
        if (n != field) break;
        uint64_t at = strtoull(tokens[0], nullptr, 16) - pc;
        if (at == recurse->start) { REQUIRE(strcmp(tokens[1], entry_rule) == 0); have_entry = true; }
        if (at == recurse->start + (arm ? 4 : 1)) {
            REQUIRE(strcmp(tokens[1], arm ? "sp+16" : "rsp+16") == 0 && strcmp(tokens[fp], "c-16") == 0);
            have_first = true;
        }
        if (at == recurse->start + (arm ? 8 : 4)) {
            REQUIRE(strcmp(tokens[1], arm ? "x29+16" : "rbp+16") == 0);
            have_second = true;
        }
        if (strcmp(tokens[1], entry_rule) == 0) {
            REQUIRE(strcmp(tokens[fp], "s") == 0 && strcmp(tokens[saved], "s") == 0);
            ++restored;
        }
        spilled |= strcmp(tokens[saved], "c-24") == 0;
        if (at <= locations->trap)
            trap_valid = strcmp(tokens[1], arm ? "x29+16" : "rbp+16") == 0 &&
                         strcmp(tokens[fp], "c-16") == 0 && strcmp(tokens[saved], "c-24") == 0 &&
                         strcmp(tokens[ra], "c-8") == 0;
    }
    REQUIRE(have_entry && have_first && have_second && restored >= 3 && spilled && trap_valid);
}

static void m11a(const char *probe) {
    const char *work = "build/tests/m11a";
    make_dir(work);
    for (size_t arch = 0; arch < 2; ++arch) {
        bool arm = arch != 0;
        Path image;
        path_format(image, "%s/%s", work, arm ? "aarch64" : "x86_64");
        build_test(arm ? BACKEND_NEON : BACKEND_SSE2, image, (const char *const[]){ unwind, nullptr }, nullptr);
        Blob exe = read_file(image);
        Section code = section(exe, ".text");
        Locations l = check_locations(probe, arm ? "aarch64-linux-gnu" : "x86_64-linux-gnu", code, arm);
        REQUIRE(strcmp(function_at(&l, "read_at")->span, "leaf.inc:1:1") == 0 &&
                strcmp(function_at(&l, "recurse")->span, "unwind.sc:17:1") == 0);
        Frames frames = read_frames(image, exe, arm);
        rule_checks(&frames, code.header.sh_addr, &l, arm);
        free(frames.dump.data);
        Debugger d = debugger(arm, false);
        if (tool_available(d.gdb) && (!d.remote || tool_available(d.emulator))) {
            const LocationFunction *recurse = function_at(&l, "recurse"), *main = function_at(&l, "main");
            for (unsigned trap = 0; trap < 2; ++trap) {
                uint64_t base = code.header.sh_addr, pc = base + (trap ? l.trap : l.normal);
                Path stop;
                path_format(stop, "tbreak *0x%" PRIx64, pc);
                Args setup = {}, after = {};
                if (!trap) append_args(&setup, (const char *const[]){ "-ex", stop, nullptr });
                append_args(&setup, (const char *const[]){ "-ex", "set debug frame 1", nullptr });
                append_args(&after, (const char *const[]){ "-ex", "bt", nullptr });
                Result r = debug_result(&d, image, (const char *const[]){ trap ? "trap" : nullptr, nullptr },
                                        trap ? "run trap" : "run", setup.items, after.items);
                REQUIRE(r.status == 0 && (has(r.err, "unwinder=\"dwarf2\"") || has(r.out, "unwinder=\"dwarf2\"") ||
                        has(r.err, "unwinder \"dwarf2\" accepted") || has(r.out, "unwinder \"dwarf2\" accepted")));
                if (trap) REQUIRE(has(r.out, arm ? "SIGTRAP" : "SIGILL"));
                uint64_t pcs[5];
                size_t count = 0;
                char *state;
                for (char *row = strtok_r(r.out.data, "\n", &state); row != nullptr; row = strtok_r(nullptr, "\n", &state)) {
                    uint64_t addr;
                    if (sscanf(row, "#%*u 0x%" SCNx64, &addr) != 1) continue;
                    REQUIRE(count < 5);
                    pcs[count++] = addr;
                }
                REQUIRE(count == 5 && pcs[0] == pc);
                for (size_t j = 0; j < 3; ++j)
                    REQUIRE(pcs[j] >= base + recurse->start && pcs[j] < base + recurse->end);
                REQUIRE(pcs[3] >= base + main->start && pcs[3] < base + main->end &&
                        pcs[4] >= base && pcs[4] < base + function_at(&l, "read_at")->start);
                free_result(r);
            }
        }
        free(exe.data);
        printf("PASS [M11a] %s locations, nested inlining, CFI rules and GDB unwinding\n", arm ? "AArch64" : "x86-64");
    }
}

typedef struct Trace {
    const char *function;
    const char *location;
} Trace;

static const char *source_relative_to(const char *path, const char *directory) {
    size_t length = strlen(directory);
    if (strncmp(path, directory, length) == 0 && path[length] == '/')
        return path + length + 1;
    return path;
}

static void check_frames(const char *output, const Trace *frames, size_t count) {
    const char *row = output;
    Path cwd;
    REQUIRE(getcwd(cwd, sizeof cwd) != nullptr);
    for (size_t i = 0; i < count; ++i) {
        Path label;
        path_format(label, "#%zu ", i);
        for (;;) {
            REQUIRE(row != nullptr);
            if (strncmp(row, label, strlen(label)) == 0) break;
            row = strchr(row, '\n');
            if (row != nullptr) ++row;
        }
        const char *end = strchr(row, '\n');
        const char *name = strstr(row, frames[i].function);
        const char *at = strstr(row, " at ");
        REQUIRE(end != nullptr && name != nullptr && name < end && at != nullptr && at < end);
        const char *source = source_relative_to(at + 4, cwd);
        REQUIRE(strncmp(source, frames[i].location, strlen(frames[i].location)) == 0);
        row = end + 1;
    }
}

static void verify_lookup_source(Blob dump, const char *expected) {
    const char prefix[] = "Line info: file '";
    const char *file = strstr(dump.data, prefix);
    REQUIRE(file != nullptr);
    Path cwd, location;
    REQUIRE(getcwd(cwd, sizeof cwd) != nullptr);
    path_format(location, "%s', line ", expected);
    const char *source = source_relative_to(file + sizeof prefix - 1, cwd);
    REQUIRE(strncmp(source, location, strlen(location)) == 0);
}

static const char *stop_output(Blob output, const char *name) {
    Path marker;
    path_format(marker, "\nM11C %s\n", name);
    const char *body = strstr(output.data, marker);
    REQUIRE(body != nullptr);
    return body + strlen(marker);
}

static void values_equal(const char *p, const uint64_t *values, size_t n, uint64_t *pointers) {
    size_t seen = 0, extra = pointers != nullptr ? 2 : 0;
    while (p != nullptr && strncmp(p, "M11C ", 5) != 0) {
        unsigned index;
        int size = 0;
        if (sscanf(p, "$%u = %n", &index, &size) == 1 && size > 0) {
            char *end;
            uint64_t value = strtoull(p + size, &end, 0);
            REQUIRE(end != p + size && *end == '\n' && seen < n + extra);
            if (seen < n) REQUIRE(value == values[seen]);
            else pointers[seen - n] = value;
            ++seen;
        }
        p = strchr(p, '\n');
        if (p != nullptr) ++p;
    }
    REQUIRE(seen == n + extra);
}

static void gdb_mark(Args *args, const char *command) {
    append_args(args, (const char *const[]){ "-ex", command, "-ex", "bt", nullptr });
}

static void gdb_actions(Args *args, const char *const commands[]) {
    for (size_t i = 0; commands[i] != nullptr; ++i)
        append_args(args, (const char *const[]){ "-ex", commands[i], nullptr });
}

static void m11c_fixture(Debugger *d, const char *image, bool arm) {
    Path argc, entry, dispatch, read, relay, call, values, entry_break, read_break, values_break;
    source_location(argc, caller, "if (argc > 2)");
    source_location(entry, caller, "GDB_ENTRY");
    source_location(dispatch, caller, "GDB_DISPATCH");
    source_location(read, checks, "GDB_BOUNDS");
    source_location(relay, checks, "GDB_RELAY");
    source_location(call, checks, "GDB_INLINE_CALL");
    source_location(values, checks, "GDB_VALUES");
    const Trace entry_trace[] = { { "main", argc } };
    const Trace read_trace[] = { { "read_element", read }, { "relay", relay }, { "checked_probe", call },
        { "dispatch", dispatch }, { "main", entry } };
    const Trace values_trace[] = { { "checked_probe", values }, { "dispatch", dispatch }, { "main", entry } };
    Args setup = {}, after = {};
    add_break(&setup, entry_break, argc);
    gdb_mark(&after, "echo M11C entry\n");
    gdb_actions(&after, (const char *const[]){ "print argc", nullptr });
    add_break(&after, read_break, read);
    add_arg(&after, "-ex"); add_arg(&after, "continue");
    gdb_mark(&after, "echo M11C inline\n");
    gdb_actions(&after, (const char *const[]){ "frame 1", "print index", "frame 0", nullptr });
    add_break(&after, values_break, values);
    add_arg(&after, "-ex"); add_arg(&after, "continue");
    gdb_mark(&after, "echo M11C values\n");
    gdb_actions(&after, (const char *const[]){ "print scalar", "print quotient", "print saved",
        "print input.len", "print input.ptr[0]", "print view.len", "print view.ptr - input.ptr",
        "print view.ptr[0]", "print/x input.ptr", "print/x view.ptr", "continue", nullptr });
    Result r = debug_result(d, image, nullptr, "run", setup.items, after.items);
    check_gdb_status("M11c fixture", r);
    Path log;
    path_format(log, "build/tests/m11c/%s-fixture.gdb.log", arm ? "neon" : "x86-64");
    put_blob(log, r.out);
    const char *first = stop_output(r.out, "entry"), *inlined = stop_output(r.out, "inline"),
               *locals = stop_output(r.out, "values");
    check_frames(first, entry_trace, 1);
    check_frames(inlined, read_trace, 5);
    check_frames(locals, values_trace, 3);
    values_equal(first, (const uint64_t[]){ 1 }, 1, nullptr);
    values_equal(inlined, (const uint64_t[]){ 1 }, 1, nullptr);
    uint64_t pointers[2];
    values_equal(locals, (const uint64_t[]){ 30, 10, 20, 4, 7, 3, 1, 20 }, 8, pointers);
    REQUIRE(pointers[0] != 0 && pointers[1] == pointers[0] + 4 && has(r.out, "exited normally"));
    free_result(r);
    const char *const modes[] = { "b", "o", "d" };
    const char *const labels[] = { "bounds", "overflow", "division-by-zero" };
    const char *const markers[] = { "", "GDB_OVERFLOW", "GDB_DIVZERO" };
    for (size_t i = 0; i < 3; ++i) {
        Path activate, location;
        path_format(activate, "run %s", modes[i]);
        r = debug_result(d, image, (const char *const[]){ modes[i], nullptr }, activate,
                         nullptr, (const char *const[]){ "-ex", "bt", nullptr });
        check_gdb_status(labels[i], r);
        REQUIRE(has(r.out, arm ? "Program received signal SIGTRAP," : "Program received signal SIGILL,"));
        if (!i) check_frames(r.out.data, read_trace, 5);
        else {
            source_location(location, checks, markers[i]);
            check_frames(r.out.data, (const Trace[]){ { "checked_probe", location }, { "dispatch", dispatch },
                { "main", entry } }, 3);
        }
        path_format(log, "build/tests/m11c/%s-%s.gdb.log", arm ? "neon" : "x86-64", labels[i]);
        put_blob(log, r.out);
        free_result(r);
    }
}

static uint64_t debug_fnv(Blob data) {
    uint64_t hash = UINT64_C(0xcbf29ce484222325);
    for (size_t i = 0; i < data.size; ++i) hash = (hash ^ (uint8_t)data.data[i]) * UINT64_C(0x100000001b3);
    return hash;
}

static void m11c_inspector(Debugger *d, const char *image, bool arm) {
    const char *input = "build/sc-inspect-parity-debug/fixture-linux-x64.bin";
    Path main, elf, report, call_elf, inspect_call, report_call;
    source_location(main, "tools/sc_inspect/main.sc", "bool read_ok = read_headers(");
    source_location(elf, "tools/sc_inspect/elf64.sc", "if (header.len < 64");
    source_location(report, "tools/sc_inspect/report.sc", "sc_print_u64(bytes)");
    source_location(call_elf, "tools/sc_inspect/main.sc", "return inspect_elf64(");
    source_location(inspect_call, "tools/sc_inspect/main.sc", "if (!inspect_headers(");
    source_location(report_call, "tools/sc_inspect/main.sc", "inspect_print(report,");
    Path a, b, c, run, log;
    Args setup = {}, after = {};
    add_break(&setup, a, main);
    gdb_mark(&after, "echo M11C main\n");
    gdb_actions(&after, (const char *const[]){ "print argc", nullptr });
    add_break(&after, b, elf);
    gdb_actions(&after, (const char *const[]){ "continue", nullptr });
    gdb_mark(&after, "echo M11C elf\n");
    gdb_actions(&after, (const char *const[]){ "print header.len", "print (unsigned int)header.ptr[0]", "print size", nullptr });
    add_break(&after, c, report);
    gdb_actions(&after, (const char *const[]){ "continue", nullptr });
    gdb_mark(&after, "echo M11C report\n");
    gdb_actions(&after, (const char *const[]){ "print bytes", "print/x digest", "continue", nullptr });
    path_format(run, "run %s", input);
    Result r = debug_result(d, image, (const char *const[]){ input, nullptr }, run, setup.items, after.items);
    check_gdb_status("M11c sc_inspect", r);
    path_format(log, "build/tests/m11c/%s-sc-inspect.gdb.log", arm ? "neon" : "x86-64");
    put_blob(log, r.out);
    const char *begin = stop_output(r.out, "main"), *header = stop_output(r.out, "elf"),
               *finish = stop_output(r.out, "report");
    check_frames(begin, (const Trace[]){ { "main", main } }, 1);
    check_frames(header, (const Trace[]){ { "inspect_elf64", elf }, { "inspect_headers", call_elf },
        { "main", inspect_call } }, 3);
    check_frames(finish, (const Trace[]){ { "inspect_print", report }, { "main", report_call } }, 2);
    Blob data = read_file(input);
    values_equal(begin, (const uint64_t[]){ 2 }, 1, nullptr);
    values_equal(header, (const uint64_t[]){ 64, 127, data.size }, 3, nullptr);
    values_equal(finish, (const uint64_t[]){ data.size, debug_fnv(data) }, 2, nullptr);
    REQUIRE(has(r.out, "exited normally"));
    free(data.data);
    free_result(r);
}

static void m11c(void) {
    const char *work = "build/tests/m11c";
    const char *parity_work = "build/sc-inspect-parity-debug";
    make_dir(work);
    Path reference;
    path_format(reference, "%s/inspect-%s.exe", parity_work, backend_names[BACKEND_CC]);
    Blob gcc_image = read_file(reference);
    REQUIRE(section(gcc_image, ".debug_info").data.size > 0);
    free(gcc_image.data);
    const char *const tool[] = { "tools/sc_inspect/report.sc", "tools/sc_inspect/elf64.sc", "tools/sc_inspect/pe32plus.sc",
        "tools/sc_inspect/macho64.sc", "tools/sc_inspect/main.sc", nullptr };
    for (size_t i = 0; i < 3; ++i) {
        Path plain, debug[2];
        for (size_t j = 0; j < 2; ++j) {
            const char *const fixture[] = { caller, checks, nullptr };
            const char *const *sources = j == 0 ? tool : fixture;
            path_format(plain, "%s/%s-%zu", work, isa_names[i], j);
            build_test(isas[i], plain, sources, (const char *const[]){ j ? "--trap-overflow" : nullptr, nullptr });
            if (j == 0 && i != 1)
                path_format(debug[j], "%s/inspect-%s.exe", parity_work, backend_names[isas[i]]);
            else {
                path_format(debug[j], "%s-g", plain);
                build_test(isas[i], debug[j], sources, (const char *const[]){ "-g", j ? "--trap-overflow" : nullptr, nullptr });
            }
            same_debug_code(plain, debug[j]);
            Blob image = read_file(debug[j]);
            Blob dwarf = verify_dwarf(debug[j], image);
            Frames frames = read_frames(debug[j], image, i == 2);
            verify_subprogram_ranges(dwarf, &frames, section(image, ".text"));
            printf("PASS [M11c] %s: %zu complete FDE ranges and byte-identical code and unwind\n", debug[j], frames.count);
            free(frames.dump.data);
            free(dwarf.data);
            free(image.data);
        }
        Debugger d = debugger(i == 2, false);
        if (i != 1 && tool_available(d.gdb) && (!d.remote || tool_available(d.emulator))) {
            m11c_fixture(&d, debug[1], i == 2);
            m11c_inspector(&d, debug[0], i == 2);
            printf("PASS [M11c] %s locals, inline traces, three traps and sc_inspect\n",
                   d.remote ? d.emulator : "native x86-64");
        }
    }
}

static const char wav_frame_bytes_use[] = "if (read_u16(format, 12) != frame_bytes";

static void wav_debug(const char *generator) {
    const char *const sources[] = { "tools/sc_wav/main.sc", "tools/sc_wav/riff.sc", "tools/sc_wav/dsp.sc", nullptr };
    Path work, fixture, location[3];
    work_dir(work, "build/m14b", "debug");
    Blob manifest = command_output((const char *const[]){ generator, work, nullptr });
    Path manifest_path;
    path_format(manifest_path, "%s/fixtures", work);
    put_blob(manifest_path, manifest);
    free(manifest.data);
    path_format(fixture, "%s/stereo-double-clipping.in", work);
    source_location(location[0], "tools/sc_wav/riff.sc", wav_frame_bytes_use);
    source_location(location[1], "tools/sc_wav/dsp.sc", "return (int16_t)bits;");
    source_location(location[2], "tools/sc_wav/dsp.sc", "apply_gain(channel->scaled, gain);");
    for (size_t i = 0; i < 3; ++i) {
        Path plain, debug, log, run;
        path_format(plain, "%s/%s", work, isa_names[i]);
        path_format(debug, "%s-g", plain);
        build_test(isas[i], plain, sources, nullptr);
        build_test(isas[i], debug, sources, (const char *const[]){ "-g", nullptr });
        same_debug_code(plain, debug);
        Blob image = read_file(debug);
        Blob dump = verify_dwarf(debug, image);
        Frames frames = read_frames(debug, image, i == 2);
        free(frames.dump.data);
        REQUIRE(has(dump, "riff.sc") && has(dump, "dsp.sc"));
        free(dump.data);
        free(image.data);
        Debugger d = debugger(i == 2, i == 1);
        REQUIRE(tool_available(d.gdb));
        Args setup = {}, after = {};
        Path breaks[3];
        for (size_t j = 0; j < 3; ++j) add_break(&setup, breaks[j], location[j]);
        gdb_mark(&after, "echo M11C parser\n");
        gdb_actions(&after, (const char *const[]){
            "printf \"parser channels=%u rate=%u frame_bytes=%u\\n\", channels, rate, frame_bytes", "continue", nullptr });
        gdb_mark(&after, "echo M11C decode\n");
        gdb_actions(&after, (const char *const[]){ "up", "print bytes",
            "printf \"decode ptr=%p len=%lu frame_bytes=%lu first=%u,%u\\n\", bytes.ptr, bytes.len, frame_bytes, bytes.ptr[0], bytes.ptr[1]",
            "continue", nullptr });
        gdb_mark(&after, "echo M11C finish\n");
        gdb_actions(&after, (const char *const[]){ "print channel->scaled",
            "printf \"finish gain=%d ptr=%p len=%lu first=%.0f\\n\", gain, channel->scaled.ptr, channel->scaled.len, channel->scaled.ptr[0]",
            nullptr });
        path_format(run, "run %s double > /dev/null", fixture);
        Result r = debug_result(&d, debug, (const char *const[]){ fixture, "double", nullptr }, run, setup.items, after.items);
        check_gdb_status("M14b WAV debug", r);
        path_format(log, "%s.gdb", debug);
        put_blob(log, r.out);
        check_frames(stop_output(r.out, "parser"), (const Trace[]){ { "read_format", location[0] },
            { "wav_read_header", "tools/sc_wav/riff.sc:" }, { "main", "tools/sc_wav/main.sc:" } }, 3);
        check_frames(stop_output(r.out, "decode"), (const Trace[]){ { "pcm16_sample", location[1] },
            { "wav_process_block", "tools/sc_wav/dsp.sc:" }, { "filter", "tools/sc_wav/main.sc:" },
            { "main", "tools/sc_wav/main.sc:" } }, 4);
        check_frames(stop_output(r.out, "finish"), (const Trace[]){ { "finish_channel", location[2] } }, 1);
        REQUIRE(matches(r.out.data, "^parser channels=2 rate=44100 frame_bytes=4$") &&
                matches(r.out.data, "^decode ptr=0x[1-9a-f][0-9a-f]* len=36 frame_bytes=4 first=0,128$") &&
                matches(r.out.data, "^finish gain=2 ptr=0x[1-9a-f][0-9a-f]* len=9 first=-32768$"));
        free_result(r);
        printf("PASS [M14b] %s DWARF 5, unwind identity and GDB (%s)\n",
               isa_names[i], d.remote ? d.emulator : "native x86-64");
    }
    printf("M14b sc_wav debug logs: %s\n", work);
}

static uint64_t debug_load(const char *binary, const char *function, const char *mnemonic, bool arm,
                           unsigned skip, const char *location) {
    Path name;
    path_format(name, "--name=%s", function);
    Blob dwarf = command_output((const char *const[]){ "llvm-dwarfdump", name, binary, nullptr });
    const char *low = strstr(dwarf.data, "DW_AT_low_pc"), *high = strstr(dwarf.data, "DW_AT_high_pc");
    uint64_t start, end;
    REQUIRE(low != nullptr && high != nullptr && sscanf(low, "DW_AT_low_pc (%" SCNx64, &start) == 1 &&
            sscanf(high, "DW_AT_high_pc (%" SCNx64, &end) == 1 && end > start);
    free(dwarf.data);
    Path from, to;
    path_format(from, "--start-address=0x%" PRIx64, start);
    path_format(to, "--stop-address=0x%" PRIx64, end);
    Blob dis = command_output((const char *const[]){ "llvm-objdump", "-d", "--no-show-raw-insn",
                                                    "--line-numbers", from, to, binary, nullptr });
    Path cwd;
    REQUIRE(getcwd(cwd, sizeof cwd) != nullptr);
    uint64_t result = 0;
    char *save;
    bool at_location = location == nullptr;
    for (char *p = strtok_r(dis.data, "\n", &save); p != nullptr; p = strtok_r(nullptr, "\n", &save)) {
        if (location != nullptr && strncmp(p, "; ", 2) == 0)
            at_location = strcmp(source_relative_to(p + 2, cwd), location) == 0;
        uint64_t pc;
        char op[24], operands[128];
        if (sscanf(p, " %" SCNx64 ": %23s %127[^\n]", &pc, op, operands) != 3) continue;
        if (at_location && strcmp(op, mnemonic) == 0 &&
            (arm ? location != nullptr || operands[0] == 'q' || operands[0] == '{' :
                   operands[0] != '%' && strchr(operands, '(') != nullptr)) {
            if (skip != 0) { --skip; continue; }
            result = pc;
            break;
        }
    }
    free(dis.data);
    REQUIRE(result != 0);
    return result;
}

static uint64_t vector_load(const char *binary, const char *function, const char *mnemonic, bool arm,
                            unsigned skip) {
    return debug_load(binary, function, mnemonic, arm, skip, nullptr);
}

static uint64_t interleave_vector_load(const char *binary, const char *function, bool arm, bool avx) {
    return vector_load(binary, function, arm ? "ldr" : avx ? "vmovdqu" : "movdqu", arm, 0);
}

static void stereo_debug(void) {
    Path work;
    work_dir(work, "build/tests", "m16a-gdb");
    const char *source = "tests/m16a/stereo.sc";
    const char *const modes[] = { "d", "o" };
    for (size_t i = 0; i < 3; ++i) {
        bool arm = i == 2, avx = i == 1;
        Path image, plain, breakpoint;
        path_format(image, "%s/%s", work, isa_names[i]);
        path_format(plain, "%s/%s-plain", work, isa_names[i]);
        build_test(isas[i], plain, (const char *const[]){ source, nullptr }, nullptr);
        build_test(isas[i], image, (const char *const[]){ source, nullptr }, (const char *const[]){ "-g", nullptr });
        same_debug_code(plain, image);
        Blob executable = read_file(image);
        Blob dwarf = verify_dwarf(image, executable);
        free(dwarf.data);
        free(executable.data);
        path_format(breakpoint, "break *0x%" PRIx64, interleave_vector_load(image, "serialize_stereo_pcm16", arm, avx));
        Debugger d = debugger(arm, avx);
        REQUIRE(tool_available(d.gdb));
        for (size_t mode = 0; mode < sizeof modes / sizeof modes[0]; ++mode) {
            Path run, log;
            path_format(run, "run %s", modes[mode]);
            const char *const after[] = { "-ex", "disable 1", "-ex", "continue", nullptr };
            Result r = debug_result(&d, image, (const char *const[]){ modes[mode], nullptr }, run,
                                     (const char *const[]){ "-ex", breakpoint, nullptr }, mode == 0 ? after : nullptr);
            path_format(log, "%s/%s-%s.log", work, isa_names[i], modes[mode]);
            put_blob(log, r.out);
            check_gdb_status("M16a vector load", r);
            REQUIRE(has(r.out, "\nBreakpoint 1,") == (mode == 0) && has(r.out, "exited normally"));
            free_result(r);
        }
        printf("PASS [M16a] %s DWARF 5 and code/unwind identity. GDB (%s) hit the disjoint vector load and bypassed all 128 overlaps\n",
               isa_names[i], d.remote ? d.emulator : "native x86-64");
    }
    printf("M16a GDB logs: %s\n", work);
}

static void img_debug(void) {
    const char *const sources[] = {
        "tools/sc_img/main.sc", "tools/sc_img/codec.sc", "tools/sc_img/pixels.sc", nullptr,
    };
    Path work, input, header, unpack, header_break, unpack_break, run;
    work_dir(work, "build/tests", "m16b-gdb");
    path_format(input, "%s/fixture.ppm", work);
    const char data[] = "P6\n3 2\n255\n" "\x00\xff\x01\x0a\x23\xfe\x20\x88\x80"
                        "\x23\x01\xfe\x02\x08\x80\x7f\x13\x00";
    put_blob(input, (Blob){ (char *)data, sizeof data - 1 });
    source_location(header, sources[1], "int status = img_read_exact(fd, header[0..2]);");
    source_location(unpack, sources[2], "if (!info->tga) {");
    path_format(run, "run %s gray", input);
    for (size_t i = 0; i < 3; ++i) {
        Path plain, image, log;
        path_format(plain, "%s/%s-plain", work, isa_names[i]);
        path_format(image, "%s/%s", work, isa_names[i]);
        build_test(isas[i], plain, sources, nullptr);
        build_test(isas[i], image, sources, (const char *const[]){ "-g", nullptr });
        same_debug_code(plain, image);
        Blob executable = read_file(image);
        Blob dwarf = verify_dwarf(image, executable);
        Frames frames = read_frames(image, executable, i == 2);
        verify_subprogram_ranges(dwarf, &frames, section(executable, ".text"));
        free(frames.dump.data);
        free(dwarf.data);
        free(executable.data);
        Path lookup;
        path_format(lookup, "--lookup=0x%" PRIx64, interleave_vector_load(image, "serialize_bgra", i == 2, i == 1));
        Blob span = command_output((const char *const[]){ "llvm-dwarfdump", lookup, image, nullptr });
        verify_lookup_source(span, "tools/sc_img/pixels.sc");
        free(span.data);

        Args setup = {}, after = {};
        add_break(&setup, header_break, header);
        gdb_mark(&after, "echo M11C image-header\n");
        add_break(&after, unpack_break, unpack);
        gdb_actions(&after, (const char *const[]){ "continue", nullptr });
        gdb_mark(&after, "echo M11C image-unpack\n");
        gdb_actions(&after, (const char *const[]){
            "printf \"image width=%u height=%u channels=%u bytes=%u\\n\", info->width, info->height, info->channels, input.len",
            "continue", nullptr,
        });
        Debugger d = debugger(i == 2, i == 1);
        REQUIRE(tool_available(d.gdb));
        Result r = debug_result(&d, image, (const char *const[]){ input, "gray", nullptr }, run, setup.items, after.items);
        path_format(log, "%s/%s.log", work, isa_names[i]);
        put_blob(log, r.out);
        check_gdb_status("M16b sc_img", r);
        check_frames(stop_output(r.out, "image-header"), (const Trace[]){
            { "img_read_header", header }, { "main", "tools/sc_img/main.sc:" },
        }, 2);
        check_frames(stop_output(r.out, "image-unpack"), (const Trace[]){
            { "img_unpack", unpack }, { "filter", "tools/sc_img/main.sc:" }, { "main", "tools/sc_img/main.sc:" },
        }, 3);
        REQUIRE(has(r.out, "image width=3 height=2 channels=3 bytes=9") && has(r.out, "exited normally"));
        free_result(r);
        printf("PASS [M16b] %s DWARF 5, BGRA SIMD span, byte-identical code/unwind and codec/pixel GDB checks (%s)\n",
               isa_names[i], d.remote ? d.emulator : "native x86-64");
    }
    printf("M16b GDB logs: %s\n", work);
}

static void planar_debug(bool metrics) {
    Path work;
    const char *directory = metrics ? "build/m16c2" : "build/m16c";
    make_dir(directory);
    work_dir(work, directory, "gdb");
    const char *const sources[] = { metrics ? "tests/m16c2/metrics.sc" : "tests/m16c/planar.sc",
                                    metrics ? "tools/sc_img/pixels.sc" : nullptr, nullptr };
    const char *step = metrics ? "M16c2" : "M16c";
    for (size_t i = 0; i < 3; ++i) {
        bool arm = i == 2, avx = i == 1;
        Path image, plain, log;
        path_format(image, "%s/%s", work, isa_names[i]);
        path_format(plain, "%s/%s-plain", work, isa_names[i]);
        build_test(isas[i], plain, sources, nullptr);
        build_test(isas[i], image, sources, (const char *const[]){ "-g", nullptr });
        same_debug_code(plain, image);
        Blob executable = read_file(image);
        Blob dwarf = verify_dwarf(image, executable);
        Frames frames = read_frames(image, executable, arm);
        verify_subprogram_ranges(dwarf, &frames, section(executable, ".text"));
        free(frames.dump.data);
        free(dwarf.data);
        free(executable.data);

        Debugger d = debugger(arm, avx);
        const char *packed_float = arm ? "ldr" : avx ? "vmovups" : "movups";
        const char *const names[] = { metrics ? "trunc_bytes" : "clamp_bytes", metrics ? "img_pack" : "wide4" };
        const char *const mnemonics[] = { packed_float, metrics ? packed_float : arm ? "ld4" : avx ? "vmovdqu" : "movdqu" };
        for (size_t kernel = 0; kernel < sizeof names / sizeof *names; ++kernel) {
            /* The word and BGR variants each load three planes before RGB. */
            uint64_t address = vector_load(image, names[kernel], mnemonics[kernel], arm, metrics && kernel == 1 ? 6 : 0);
            Path lookup, breakpoint;
            path_format(lookup, "--lookup=0x%" PRIx64, address);
            Blob span = command_output((const char *const[]){ "llvm-dwarfdump", lookup, image, nullptr });
            verify_lookup_source(span, metrics ? (kernel == 0 ? "tests/m16c2/kernels.sc" : "tools/sc_img/pixels.sc") :
                                                 "tests/m16c/kernels.sc");
            free(span.data);
            path_format(breakpoint, "break *0x%" PRIx64, address);
            for (size_t overlap = 0; overlap < 2; ++overlap) {
                const char *mode = overlap ? "o" : "d";
                const char *const after[] = { "-ex", "disable 1", "-ex", "continue", nullptr };
                Result r = debug_result(&d, image, (const char *const[]){ mode, nullptr }, overlap ? "run o" : "run d",
                                        (const char *const[]){ "-ex", breakpoint, nullptr }, overlap ? nullptr : after);
                path_format(log, "%s/%s-%s-%s.log", work, isa_names[i], names[kernel], mode);
                put_blob(log, r.out);
                check_gdb_status(step, r);
                REQUIRE(has(r.out, "\nBreakpoint 1,") == !overlap && has(r.out, "exited normally"));
                free_result(r);
            }
        }
        printf("PASS [%s] %s DWARF 5 and code/unwind identity. Vector loads hit for disjoint inputs and bypassed for overlap (%s)\n",
               step, isa_names[i], d.remote ? d.emulator : "native x86-64");
    }
    printf("%s GDB logs: %s\n", step, work);
}

/* A linked program has one CU, but each source file must retain its own DIEs
 * and location ranges. Checking their bounds catches section/base mix-ups
 * even on Mach-O, where this host only inspects the companion structurally. */
static uint32_t m17b_tu_location(const char *image, const char *name, const char *file,
                                const char *expression, const char *log) {
    Path option;
    path_format(option, "--name=%s", name);
    Blob die = command_output((const char *const[]){ "llvm-dwarfdump", "--show-children", "--show-form",
        option, image, nullptr });
    REQUIRE(has(die, file) && has(die, expression));
    const char *low = strstr(die.data, "DW_AT_low_pc [DW_FORM_addr]");
    const char *high = strstr(die.data, "DW_AT_high_pc [DW_FORM_data4]");
    const char *loc = strstr(die.data, "DW_AT_location [DW_FORM_sec_offset]");
    uint64_t base, length;
    uint32_t offset;
    REQUIRE(low != nullptr && high != nullptr && loc != nullptr &&
            sscanf(strchr(low, '('), "(0x%" SCNx64, &base) == 1 &&
            sscanf(strchr(high, '('), "(0x%" SCNx64, &length) == 1 &&
            sscanf(strchr(loc, '('), "(0x%" SCNx32, &offset) == 1);
    put_blob(log, die);
    char *state;
    size_t count = 0;
    for (char *row = strtok_r(die.data, "\n", &state); row != nullptr; row = strtok_r(nullptr, "\n", &state)) {
        uint64_t from, to;
        if (sscanf(row, " [0x%" SCNx64 ", 0x%" SCNx64, &from, &to) != 2) continue;
        REQUIRE(from >= base && to <= base + length && from < to);
        ++count;
    }
    REQUIRE(count != 0);
    free(die.data);
    return offset;
}

static void m17b_linked_tus(const char *image, const char *path) {
    Path first, second;
    path_format(first, "%s.caller.loc", path);
    path_format(second, "%s.probe.loc", path);
    uint32_t a = m17b_tu_location(image, "gate", "tests/m17b/caller.sc", "DW_OP_fbreg", first);
    uint32_t b = m17b_tu_location(image, "partial", "tests/m17b/probe.sc", "DW_OP_piece", second);
    REQUIRE(a < b);
    printf("PASS [M17b] %s: both TUs reference distinct location lists in their linked PC ranges\n", image);
}

/* Check the primary source in the CU, its line-table entry and a file-zero row. */
static void verify_primary_file(Blob dump, const char *primary) {
    REQUIRE(has(dump, "version = 0x0005") && has(dump, "DW_UT_compile") &&
            matches(dump.data, "^ *version: 5$"));
    Path entry;
    path_format(entry, "file_names\\[ *0\\]:\n *name: \"%s\"\n *dir_index: 0", primary);
    REQUIRE(matches(dump.data, entry));
    REQUIRE(matches(dump.data, "^0x[0-9a-f]+ +[1-9][0-9]* +[0-9]+ +0 +"));
    REQUIRE(matches(dump.data, "DW_AT_decl_file[[:space:]]*\\(\"[^\n]*"));
    const char *info = strstr(dump.data, ".debug_info contents:");
    REQUIRE(info != nullptr);
    const char *attr = strstr(info, "DW_AT_comp_dir");
    REQUIRE(attr != nullptr);
    char directory[4096];
    REQUIRE(sscanf(attr, "DW_AT_comp_dir (\"%4095[^\"]", directory) == 1);
    const char *dir = strstr(dump.data, "include_directories[  0]");
    REQUIRE(dir != nullptr);
    char path[4096];
    REQUIRE(sscanf(dir, "include_directories[  0] = \"%4095[^\"]", path) == 1 &&
            strcmp(path, directory) == 0);
}

static void m17_macho(const char *work, const char *const sources[], bool locations) {
    const char *const triples[] = { "--target=aarch64-macos", "--target=x86_64-macos" };
    for (size_t i = 0; i < sizeof triples / sizeof *triples; ++i) {
        Path plain, debug, repeat, dsym, companion, repeat_companion, text_plain, text_debug, object_copy, log;
        path_format(plain, "%s/macho-%zu", work, i);
        path_format(debug, "%s-g", plain);
        path_format(dsym, "%s.dSYM", debug);
        path_format(repeat, "%s-repeat", debug);
        path_format(companion, "%s/Contents/Resources/DWARF/%s", dsym, strrchr(debug, '/') + 1);
        path_format(repeat_companion, "%s.dSYM/Contents/Resources/DWARF/%s", repeat, strrchr(repeat, '/') + 1);
        for (size_t g = 0; g < 2; ++g) {
            Args args = {};
            append_args(&args, (const char *const[]){ compiler, "build", "--backend=native", triples[i], nullptr });
            if (g) add_arg(&args, "-g");
            append_args(&args, (const char *const[]){ "-o", g ? debug : plain, nullptr });
            append_args(&args, sources);
            command_ok(args.items);
        }
        Path cwd, first, second_source;
        REQUIRE(getcwd(cwd, sizeof cwd) != nullptr);
        path_format(first, "%s/%s", cwd, sources[0]);
        path_format(second_source, "%s/%s", cwd, sources[1]);
        command_ok((const char *const[]){ compiler, "build", "--backend=native", triples[i], "-g",
            "-o", repeat, first, second_source, nullptr });
        Blob original = read_file(debug), rebuilt = read_file(repeat);
        REQUIRE(blob_equal(original, rebuilt));
        free(original.data);
        free(rebuilt.data);
        original = read_file(companion);
        rebuilt = read_file(repeat_companion);
        REQUIRE(blob_equal(original, rebuilt));
        free(original.data);
        free(rebuilt.data);
        path_format(text_plain, "__TEXT,__text=%s.text", plain);
        path_format(text_debug, "__TEXT,__text=%s.text", debug);
        path_format(object_copy, "%s.copy", plain);
        command_ok((const char *const[]){ "llvm-objcopy", "--dump-section", text_plain, plain, object_copy, nullptr });
        command_ok((const char *const[]){ "llvm-objcopy", "--dump-section", text_debug, debug, object_copy, nullptr });
        Blob a = read_file(text_plain + strlen("__TEXT,__text="));
        Blob b = read_file(text_debug + strlen("__TEXT,__text="));
        REQUIRE(a.size != 0 && blob_equal(a, b));
        free(a.data);
        free(b.data);
        REQUIRE(unlink(object_copy) == 0);

        Blob uuid = command_output((const char *const[]){ "llvm-dwarfdump", "--uuid", debug, dsym, nullptr });
        const char *second = strchr(uuid.data, '\n');
        REQUIRE(second != nullptr && strncmp(uuid.data, second + 1, strlen("UUID: ") + 36) == 0);
        path_format(log, "%s.uuid", debug);
        put_blob(log, uuid);
        free(uuid.data);
        Blob verify = command_output((const char *const[]){ "llvm-dwarfdump", "--verify", dsym, nullptr });
        REQUIRE(has(verify, "No errors.") && !has(verify, "warning:"));
        path_format(log, "%s.verify", debug);
        put_blob(log, verify);
        free(verify.data);
        Blob dwarf = command_output((const char *const[]){ "llvm-dwarfdump", "--debug-info", "--debug-frame",
            "--debug-str", "--debug-line", "--debug-loclists", dsym, nullptr });
        verify_primary_file(dwarf, sources[0]);
        REQUIRE(!has(dwarf, cwd) && !matches(dwarf.data, "\"/"));
        REQUIRE(has(dwarf, "DW_OP_fbreg") && has(dwarf, "DW_OP_call_frame_cfa") &&
                has(dwarf, "DW_CFA_def_cfa") && has(dwarf, " FDE ") && has(dwarf, sources[1]));
        if (locations) {
            REQUIRE(has(dwarf, "DW_OP_reg") && has(dwarf, "DW_OP_piece") && has(dwarf, "DW_OP_stack_value"));
            m17b_linked_tus(dsym, debug);
        }
        else REQUIRE(has(dwarf, "DW_TAG_enumeration_type"));
        path_format(log, "%s.dwarf", debug);
        put_blob(log, dwarf);
        free(dwarf.data);
        printf("PASS [%s] %s reproducible executable and dSYM, matching UUID, clean DWARF 5 and byte-identical __text\n",
               locations ? "M17b" : "M17a", triples[i] + 9);
    }
}

static void m17a(void) {
    const char *inspect = "tests/m17a/inspect.sc";
    const char *const sources[] = { "tests/m17a/caller.sc", inspect, nullptr };
    Path work, inner, outer, register_stop, caller_cfa;
    work_dir(work, "build/tests", "m17a");
    source_location(caller_cfa, sources[0], "M17_CALLER_CFA");
    source_location(register_stop, sources[0], "M17_REGISTER");
    source_location(inner, inspect, "M17_INNER");
    source_location(outer, inspect, "M17_OUTER");
    for (size_t i = 0; i < 3; ++i) {
        Path plain, debug, log, inner_break, outer_break, register_break, cfa_break;
        path_format(plain, "%s/%s", work, isa_names[i]);
        path_format(debug, "%s-g", plain);
        build_test(isas[i], plain, sources, nullptr);
        build_test(isas[i], debug, sources, (const char *const[]){ "-g", nullptr });
        same_debug_code(plain, debug);
        Blob image = read_file(debug);
        Blob dwarf = verify_dwarf(debug, image);
        Blob tables = command_output((const char *const[]){ "llvm-dwarfdump", "--debug-info", "--debug-line", debug, nullptr });
        verify_primary_file(tables, sources[0]);
        free(tables.data);
        REQUIRE(has(dwarf, "DW_TAG_const_type") && has(dwarf, "DW_TAG_volatile_type") &&
                has(dwarf, "DW_TAG_union_type") && has(dwarf, "DW_TAG_enumeration_type") &&
                has(dwarf, "DW_TAG_enumerator") && has(dwarf, "DW_AT_upper_bound") &&
                has(dwarf, "DW_OP_fbreg") && has(dwarf, "DW_OP_reg") && has(dwarf, "DW_OP_piece"));
        path_format(log, "%s.readelf", debug);
        put_blob(log, dwarf);
        free(dwarf.data);
        free(image.data);
        Blob types = command_output((const char *const[]){ "llvm-dwarfdump", "--name=Sample",
            "--name=Node", "--name=slice<const int32_t>", debug, nullptr });
        REQUIRE(count_word(types.data, "DW_TAG_structure_type") == 3);
        free(types.data);
        Args setup = {}, after = {};
        add_break(&setup, cfa_break, caller_cfa);
        add_break(&setup, inner_break, inner);
        add_break(&setup, outer_break, outer);
        add_break(&setup, register_break, register_stop);
        gdb_actions(&after, (const char *const[]){
            "bt", "frame 1", "info args", "info locals",
            "printf \"caller param=%d scalar=%d view=%lu input=%lu record=%d\\n\", param, scalar, view.len, input.len, record.values[2]",
            "printf \"caller elements=%d,%d,%d\\n\", view.ptr[0], view.ptr[1], view.ptr[2]",
            "frame 0", "continue", "bt", "info args", "info locals", "p scalar", "p node", "p record.state",
            "p record.values", "p view.len", "p view.ptr[0]@view.len", "p input.ptr[0]@input.len",
            "p shadow", "p split", "continue", "p shadow", "continue", "p register_only", "p anchor",
            "continue", nullptr,
        });
        Debugger d = debugger(i == 2, i == 1);
        Result r = debug_result(&d, debug, nullptr, "run", setup.items, after.items);
        path_format(log, "%s.gdb", debug);
        put_blob(log, r.out);
        check_gdb_status("M17a stack homes", r);
        static const char *const expected[] = {
            "in inspect (", "caller param=9 scalar=41 view=3 input=3 record=33",
            "caller elements=4,8,15", "#1  ", "in main () at tests/m17a/caller.sc:", "param = 9",
            "record = {i8 = -8", "i16 = -16, u16 = 16, i32 = -32, u32 = 32, i64 = -64, u64 = 64",
            "size = 3, flag = true, f32 = 1.5, f64 = 2.25, state = WAITING",
            "tag = READY, {word = 29, bits = 29}", "buf = {4, 8, 15}",
            "$1 = 41\n", "$2 = {value = 41, next = 0x0}\n", "$3 = WAITING\n",
            "$4 = {11, 22, 33}\n", "$5 = 3\n", "$6 = {4, 8, 15}\n", "$7 = {21, 34, 55}\n",
            "$8 = 61\n", "$10 = 5\n", "$11 = 10\n", "$12 = 9\n",
            "exited normally",
        };
        for (size_t j = 0; j < sizeof expected / sizeof *expected; ++j) {
            if (!has(r.out, expected[j])) fprintf(stderr, "Missing %s in %s\n%s", expected[j], log, r.out.data);
            REQUIRE(has(r.out, expected[j]));
        }
        free_result(r);
        printf("PASS [M17a] %s (%s) CFA-relative parameters, scalars, record, array, enum, stack slice, "
               "and lexical shadowing. Clean DWARF 5 and byte-identical code/unwind\n",
               isa_names[i], d.remote ? d.emulator : "native x86-64");
    }
    m17_macho(work, sources, false);
    printf("M17a verifier and GDB logs: %s\n", work);
}

static void verify_artificial_locals(const char *image, const char *source) {
    Blob dump = command_output((const char *const[]){ "llvm-dwarfdump", "--debug-info", "--debug-line",
        "--debug-abbrev", image, nullptr });
    verify_primary_file(dump, source);
    REQUIRE(matches(dump.data, "DW_AT_artificial[[:space:]]+DW_FORM_flag_present"));
    free(dump.data);

    const char *const synthetic[] = { "--name=_sc_old", "--name=_sc_new", "--name=_sc_live_t", "--name=_sc_was_live" };
    for (size_t i = 0; i < sizeof synthetic / sizeof synthetic[0]; ++i) {
        Blob dies = command_output((const char *const[]){ "llvm-dwarfdump", synthetic[i], image, nullptr });
        REQUIRE(has(dies, "DW_TAG_variable") && matches(dies.data, "DW_AT_artificial[[:space:]]*\\(true\\)"));
        free(dies.data);
    }
    Blob user = command_output((const char *const[]){ "llvm-dwarfdump", "--name=t", "--name=seen", image, nullptr });
    REQUIRE(has(user, "DW_TAG_variable") && has(user, "DW_TAG_formal_parameter") && !has(user, "DW_AT_artificial"));
    free(user.data);
    Blob verify = command_output((const char *const[]){ "llvm-dwarfdump", "--verify", image, nullptr });
    REQUIRE(has(verify, "No errors.") && !has(verify, "warning:"));
    free(verify.data);
}

static void dwarf_artificial(void) {
    const char *const sources[] = { "tests/pass/19_overwrite_maybe_moved.sc", nullptr };
    Path work;
    work_dir(work, "build/tests", "dwarf-artificial");
    for (size_t i = 0; i < 3; ++i) {
        Path plain, debug;
        path_format(plain, "%s/%s", work, isa_names[i]);
        path_format(debug, "%s-g", plain);
        build_test(isas[i], plain, sources, nullptr);
        build_test(isas[i], debug, sources, (const char *const[]){ "-g", nullptr });
        same_debug_code(plain, debug);
        verify_artificial_locals(debug, sources[0]);
        printf("PASS [DWARF artificial] %s ELF: synthetic locals flagged, user variables and parameters unflagged\n",
               isa_names[i]);
    }
    const char *const triples[] = { "--target=x86_64-macos", "--target=aarch64-macos" };
    for (size_t i = 0; i < sizeof triples / sizeof triples[0]; ++i) {
        Path debug, dsym;
        path_format(debug, "%s/%s-g", work, triples[i] + 9);
        path_format(dsym, "%s.dSYM", debug);
        command_ok((const char *const[]){ compiler, "build", "--backend=native", triples[i], "-g",
            "-o", debug, sources[0], nullptr });
        verify_artificial_locals(dsym, sources[0]);
        printf("PASS [DWARF artificial] %s dSYM: synthetic locals flagged, user variables and parameters unflagged\n",
               triples[i] + 9);
    }
}

static void dwarf_owned_arrays(void) {
    const char *const sources[] = { "tests/pass/20_owned_array_field.sc", nullptr };
    Path work;
    work_dir(work, "build/tests", "dwarf-owned-arrays");
    for (size_t i = 0; i < 3; ++i) {
        Path plain, debug;
        path_format(plain, "%s/%s", work, isa_names[i]);
        path_format(debug, "%s-g", plain);
        build_test(isas[i], plain, sources, nullptr);
        build_test(isas[i], debug, sources, (const char *const[]){ "-g", nullptr });
        same_debug_code(plain, debug);
        const char *const indices[] = { "--name=_sc_i0", "--name=_sc_i1" };
        for (size_t j = 0; j < sizeof indices / sizeof *indices; ++j) {
            Blob die = command_output((const char *const[]){ "llvm-dwarfdump", "--show-parents", indices[j], debug, nullptr });
            REQUIRE(has(die, "DW_TAG_lexical_block") && matches(die.data, "DW_AT_artificial[[:space:]]*\\(true\\)"));
            free(die.data);
        }
        Blob user = command_output((const char *const[]){ "llvm-dwarfdump", "--name=values", "--name=variants", debug, nullptr });
        REQUIRE(has(user, "\"values\"") && has(user, "\"variants\"") && !has(user, "DW_AT_artificial"));
        free(user.data);
        Blob verify = command_output((const char *const[]){ "llvm-dwarfdump", "--verify", debug, nullptr });
        REQUIRE(has(verify, "No errors.") && !has(verify, "warning:"));
        free(verify.data);
        printf("PASS [owned arrays] %s scoped artificial counters and byte-identical code and unwind\n", isa_names[i]);
    }
}

/* Use the emitted locations to select the actual store, ABI register transfer,
 * and reload instructions on each ISA. The inspected values come from the
 * fixture's literals, independently of the compiler's location decisions. */
static void m17b_moves(const char *image, Debugger *d) {
    bool arm = strcmp(d->emulator, "qemu-aarch64") == 0;
    Blob held = command_output((const char *const[]){ "llvm-dwarfdump", "--name=held", image, nullptr });
    REQUIRE(matches(held.data, "DW_OP_fbreg -[0-9]+, DW_OP_piece 0x8, DW_OP_reg[0-9]+ [A-Z0-9]+, DW_OP_piece 0x8"));
    free(held.data);
    Blob p9 = command_output((const char *const[]){ "llvm-dwarfdump", "--name=p9", image, nullptr });
    uint64_t store = 0, reload = 0;
    bool spilled = false;
    char *state;
    for (char *row = strtok_r(p9.data, "\n", &state); row != nullptr; row = strtok_r(nullptr, "\n", &state)) {
        uint64_t start;
        if (sscanf(row, " [0x%" SCNx64, &start) != 1) continue;
        if (strstr(row, "DW_OP_fbreg") != nullptr) spilled = true;
        if (strstr(row, "DW_OP_reg") != nullptr) {
            if (store == 0) store = start;
            else if (spilled) reload = start;
        }
    }
    free(p9.data);
    Blob fraction = command_output((const char *const[]){ "llvm-dwarfdump", "--name=fraction", image, nullptr });
    const char *first_range = strstr(fraction.data, "[0x");
    uint64_t fp_start = 0;
    REQUIRE(first_range != nullptr && sscanf(first_range, "[0x%" SCNx64, &fp_start) == 1 &&
            (strstr(first_range, "DW_OP_reg17 XMM0") != nullptr || strstr(first_range, "DW_OP_regx") != nullptr));
    free(fraction.data);
    REQUIRE(store != 0 && store < fp_start && fp_start < reload);

    Path callee, dead, at_store, at_fp, at_callee, at_reload, at_dead, log;
    source_location(callee, "tests/m17b/caller.sc", "M17B_CALLEE");
    source_location(dead, "tests/m17b/probe.sc", "M17B_DEAD");
    path_format(at_store, "tbreak *0x%" PRIx64, store);
    path_format(at_fp, "tbreak *0x%" PRIx64, fp_start);
    path_format(at_reload, "tbreak *0x%" PRIx64, reload);
    Args setup = {}, after = {};
    gdb_actions(&setup, (const char *const[]){ at_store, at_fp, at_reload, nullptr });
    add_break(&setup, at_callee, callee);
    add_break(&setup, at_dead, dead);
    /* GDB's x86 remote evaluator can misread a DWARF XMM location even
     * with Clang output. Read the bank directly, then the named value
     * immediately after the real XMM-to-GPR instruction. */
    gdb_actions(&after, (const char *const[]){
        "p p9", "stepi", "p p9", "continue",
        arm ? "printf \"fp bank=%.1f\\n\", fraction" :
              "printf \"fp bank=%.1f\\n\", $xmm0.v2_double[0]",
        "stepi", "p fraction", "continue", "bt", "printf \"first TU stop=%d\\n\", stop",
        "frame 1", "info args", "info locals", "p val", "p p9",
        "p held.len", "p held.ptr[0]@held.len", "frame 0", "continue", "p p9", "stepi", "p p9",
        "continue", "p val", "continue", nullptr,
    });
    Result r = debug_result(d, image, nullptr, "run", setup.items, after.items);
    path_format(log, "%s.moves.gdb", image);
    put_blob(log, r.out);
    check_gdb_status("M17b register/store/reload", r);
    const char *const expected[] = { "in pressure (", "in main ()", "$1 = 109\n", "$2 = 109\n", "fp bank=2.5\n", "$3 = 2.5\n",
        "first TU stop=111\n", "$4 = 111\n", "$5 = 109\n", "$6 = 4\n", "$7 = {5, 11, 17, 29}\n", "$8 = 109\n",
        "$9 = <optimized out>\n", "$10 = <optimized out>\n", "exited normally" };
    for (size_t i = 0; i < sizeof expected / sizeof *expected; ++i) {
        if (!has(r.out, expected[i])) fprintf(stderr, "Missing %s in %s\n%s", expected[i], log, r.out.data);
        REQUIRE(has(r.out, expected[i]));
    }
    free_result(r);
}

static void m17b_slices(const char *image, Debugger *d) {
    const char *probe = "tests/m17b/probe.sc";
    Path full, partial, loop, full_break, partial_break, loop_break, log;
    source_location(full, probe, "M17B_FULL");
    source_location(partial, probe, "M17B_PARTIAL");
    source_location(loop, probe, "M17B_LOOP");
    Args setup = {}, after = {};
    add_break(&setup, full_break, full);
    add_break(&setup, partial_break, partial);
    add_break(&setup, loop_break, loop);
    gdb_actions(&after, (const char *const[]){
        "info args", "info locals", "p window", "p window.ptr", "p window.len", "p window.ptr[0]@window.len", "continue",
        "p window", "p window.ptr", "p window.len", "continue",
        "p i", "p known", "p known.len", "p known.ptr[0]@known.len", "continue", nullptr,
    });
    Result r = debug_result(d, image, nullptr, "run", setup.items, after.items);
    path_format(log, "%s.slices.gdb", image);
    put_blob(log, r.out);
    check_gdb_status("M17b live pieces and constant slice", r);
    REQUIRE(matches(r.out.data, "^[$]1 = [{]ptr = 0x[0-9a-f]+, len = 3[}]$") &&
            has(r.out, "$3 = 3\n$4 = {11, 17, 29}\n") &&
            has(r.out, "$5 = {ptr = <optimized out>, len = 3}\n$6 = <optimized out>\n$7 = 3\n") &&
            has(r.out, "$8 = 1\n") && matches(r.out.data, "^[$]9 = [{]ptr = 0x[0-9a-f]+, len = 4[}]$") &&
            has(r.out, "$10 = 4\n$11 = {5, 11, 17, 29}\n") && has(r.out, "exited normally"));
    free_result(r);
}

static void m17b(void) {
    Path work, location;
    work_dir(work, "build/tests", "m17b");
    source_location(location, variables, "DWARF_BREAK");
    for (size_t i = 0; i < 3; ++i) {
        Path plain, debug, breakpoint, log;
        path_format(plain, "%s/%s", work, isa_names[i]);
        path_format(debug, "%s-g", plain);
        const char *const sources[] = { variables, nullptr };
        build_test(isas[i], plain, sources, nullptr);
        build_test(isas[i], debug, sources, (const char *const[]){ "-g", nullptr });
        same_debug_code(plain, debug);
        Blob image = read_file(debug);
        Blob dwarf = verify_dwarf(debug, image);
        REQUIRE(has(dwarf, "DW_OP_reg") && has(dwarf, "DW_OP_piece"));
        free(dwarf.data);
        free(image.data);
        Args setup = {}, after = {};
        add_break(&setup, breakpoint, location);
        gdb_actions(&after, (const char *const[]){ "info args", "info locals", "p scalar", "p view",
            "p view.len", "p view.ptr[0]@view.len", "p input.ptr[0]@input.len", "continue", nullptr });
        Debugger d = debugger(i == 2, i == 1);
        Result r = debug_result(&d, debug, nullptr, "run", setup.items, after.items);
        path_format(log, "%s.gdb", debug);
        put_blob(log, r.out);
        check_gdb_status("M17b split slice", r);
        REQUIRE(has(r.out, "$1 = 41\n") && matches(r.out.data, "^[$]2 = [{]ptr = 0x[0-9a-f]+, len = 4[}]$") &&
                has(r.out, "$3 = 4\n$4 = {20, 30, 40, 50}\n$5 = {10, 20, 30, 40, 50}\n") &&
                has(r.out, "exited normally"));
        free_result(r);
        printf("PASS [M17b] %s register values and reconstructed slice descriptors (%s)\n",
               isa_names[i], d.remote ? d.emulator : "native x86-64");
    }
    const char *const sources[] = { "tests/m17b/caller.sc", "tests/m17b/probe.sc", nullptr };
    for (size_t i = 0; i < 3; ++i) {
        Path plain, debug, log;
        path_format(plain, "%s/%s-probe", work, isa_names[i]);
        path_format(debug, "%s-g", plain);
        build_test(isas[i], plain, sources, nullptr);
        build_test(isas[i], debug, sources, (const char *const[]){ "-g", nullptr });
        same_debug_code(plain, debug);
        Blob image = read_file(debug);
        Blob dwarf = verify_dwarf(debug, image);
        REQUIRE(has(dwarf, "DW_OP_stack_value") && has(dwarf, "DW_OP_fbreg"));
        m17b_linked_tus(debug, debug);
        path_format(log, "%s.readelf", debug);
        put_blob(log, dwarf);
        free(dwarf.data);
        free(image.data);
        Debugger d = debugger(i == 2, i == 1);
        m17b_moves(debug, &d);
        m17b_slices(debug, &d);
        printf("PASS [M17b] %s caller CFA, FP registers, spill/reload, dead values, and partial and constant slice pieces\n",
               isa_names[i]);
    }
    m17_macho(work, sources, true);
    printf("M17b GDB logs: %s\n", work);
}

typedef struct M17cStop {
    const char *name, *source, *marker;
    const char *const *commands;
    const char *const *expected;
    const char *absent;
} M17cStop;

static void m17c_fixtures(const char *work, Path elf, Path wav, Path tga) {
    path_format(elf, "%s/header.elf", work);
    path_format(wav, "%s/stereo.wav", work);
    path_format(tga, "%s/color.tga", work);
    uint8_t elf_header[64] = {
        0x7f, 'E', 'L', 'F', 2, 1, 1, [16] = 2, [18] = 62, [20] = 1,
        [24] = 0x20, [25] = 0x10, [26] = 0x40, [52] = 64, [54] = 56, [58] = 64,
    };
    uint8_t audio[44 + 33 * 4] = {
        'R', 'I', 'F', 'F', 168, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ',
        16, 0, 0, 0, 1, 0, 2, 0, 0x44, 0xac, 0, 0, 0x10, 0xb1, 2, 0,
        4, 0, 16, 0, 'd', 'a', 't', 'a', 132, 0, 0, 0,
    };
    uint8_t pixels[18 + 33 * 4] = { [2] = 2, [12] = 33, [14] = 1, [16] = 32, [17] = 40 };
    for (uint8_t i = 0; i < 33; ++i) {
        /* Leave a scalar tail after processing the stereo and BGRA vector packets. */
        audio[44 + 4 * i] = 100 + i;
        audio[46 + 4 * i] = 200 + i;
        memcpy(pixels + 18 + 4 * i, (const uint8_t[]){ 16, 32, 48, 255 }, 4);
    }
    put_blob(elf, (Blob){ (char *)elf_header, sizeof elf_header });
    put_blob(wav, (Blob){ (char *)audio, sizeof audio });
    put_blob(tga, (Blob){ (char *)pixels, sizeof pixels });
}

static void m17c_stop_checks(const char *image, const M17cStop *stops, size_t count, Blob output) {
    for (size_t i = 0; i < count; ++i) {
        const char *begin = stop_output(output, stops[i].name);
        const char *end = strstr(begin + 1, "\nM11C ");
        for (const char *const *value = stops[i].expected; *value != nullptr; ++value) {
            const char *found = strstr(begin, *value);
            if (found == nullptr || (end != nullptr && found >= end)) {
                fprintf(stderr, "%s, stop %s expected %s\n%s", image, stops[i].name, *value, output.data);
                REQUIRE(false);
            }
        }
        if (stops[i].absent != nullptr) {
            const char *found = strstr(begin, stops[i].absent);
            if (found != nullptr && (end == nullptr || found < end)) {
                fprintf(stderr, "%s, stop %s exposes %s outside its scope\n%s",
                        image, stops[i].name, stops[i].absent, output.data);
                REQUIRE(false);
            }
        }
    }
}

static void m17c_inspect_frames(const char *image, size_t isa, const char *fixture, const char *mode,
                               const M17cStop *stops, size_t count) {
    Path log, script, source, run, breaks[5];
    REQUIRE(count <= sizeof breaks / sizeof *breaks);
    path_format(script, "%s.gdb-commands", image);
    FILE *commands = fopen(script, "w");
    REQUIRE(commands != nullptr);
    Args setup = {};
    for (size_t i = 0; i < count; ++i) {
        Path where;
        if (stops[i].source != nullptr) {
            source_location(where, stops[i].source, stops[i].marker);
        } else if (strcmp(stops[i].name, "vector-load") == 0) {
            path_format(where, "*0x%" PRIx64, interleave_vector_load(image, stops[i].marker, isa == 2, isa == 1));
        } else {
            path_format(where, "%s", stops[i].marker);
        }
        add_break(&setup, breaks[i], where);
        fprintf(commands, "echo M11C %s\\n\nbt\ninfo args\ninfo locals\n", stops[i].name);
        for (const char *const *cmd = stops[i].commands; *cmd != nullptr; ++cmd) fprintf(commands, "%s\n", *cmd);
        fputs("continue\n", commands);
    }
    REQUIRE(fclose(commands) == 0);
    path_format(source, "source %s", script);
    path_format(run, "run %s %s > /dev/null 2>/dev/null", fixture != nullptr ? fixture : "",
                mode != nullptr ? mode : "");
    Debugger d = debugger(isa == 2, isa == 1);
    Result r = debug_result(&d, image, (const char *const[]){ fixture, mode, nullptr }, run,
                             setup.items, (const char *const[]){ "-ex", source, nullptr });
    path_format(log, "%s.gdb", image);
    put_blob(log, r.out);
    check_gdb_status("M17c frame inspection", r);
    REQUIRE(has(r.out, "exited normally"));
    m17c_stop_checks(image, stops, count, r.out);
    free_result(r);
}

static void m17c_regression(bool simd) {
    const char *name = simd ? "m17c-simd-stack" : "m17c-scope";
    const char *const sources[] = { simd ? "tests/m17c/simd_stack.sc" : "tests/m17c/scope.sc", nullptr };
    const M17cStop vectors[] = {
        { "vector-load", nullptr, "serialize_stereo_pcm16",
          (const char *const[]){ "p lword", "p rword", nullptr },
          (const char *const[]){ "$1 = <optimized out>\n$2 = <optimized out>\n", nullptr }, nullptr },
        { "scalar-tail", "tools/sc_wav/dsp.sc", "output[i * 4] = (char)(uint8_t)lword;",
          (const char *const[]){ "p i", "p lword", "p rword", nullptr },
          (const char *const[]){ "$3 = 32\n$4 = 264\n$5 = 464\n", nullptr }, nullptr },
    };
    const M17cStop lexical[] = {
        { "before-declaration", sources[0], "M17C_BEFORE_DECLARATION",
          (const char *const[]){ "p phase", nullptr },
          (const char *const[]){ "$1 = 11\n", nullptr }, "later = " },
        { "after-declaration", sources[0], "M17C_AFTER_DECLARATION",
          (const char *const[]){ "p phase", "p later", nullptr },
          (const char *const[]){ "$2 = 29\n$3 = 47\n", nullptr }, nullptr },
    };
    Path work;
    work_dir(work, "build/tests", name);
    for (size_t i = 0; i < 3; ++i) {
        Path plain, debug;
        path_format(plain, "%s/%s", work, isa_names[i]);
        path_format(debug, "%s-g", plain);
        build_test(isas[i], plain, sources, nullptr);
        build_test(isas[i], debug, sources, (const char *const[]){ "-g", nullptr });
        same_debug_code(plain, debug);
        m17c_inspect_frames(debug, i, nullptr, nullptr, simd ? vectors : lexical,
                            simd ? sizeof vectors / sizeof *vectors : sizeof lexical / sizeof *lexical);
        printf("PASS [%s] %s standalone debugger regression and byte-identical code and unwind\n", name, isa_names[i]);
    }
    printf("%s GDB logs: %s\n", name, work);
}

static void m17c(void) {
    Path work, elf, wav, tga;
    work_dir(work, "build/tests", "m17c");
    m17c_fixtures(work, elf, wav, tga);
    const M17cStop inspect[] = {
        { "elf-header", "tools/sc_inspect/elf64.sc", "if (header.len < 64",
          (const char *const[]){ "p header", "p header.ptr", "p header.len", "p header.ptr[0]@header.len",
              "frame 2", "p file->size", "frame 0", nullptr },
          (const char *const[]){ "in inspect_headers (", "in main (", "$3 = 64\n",
              "$4 = \"\\177ELF\\002\\001\\001", "$5 = 64\n", nullptr }, nullptr },
        { "elf-fields", "tools/sc_inspect/elf64.sc", "*report =",
          (const char *const[]){ "p phnum", "p shnum", "p little", nullptr },
          (const char *const[]){ "$6 = 0\n$7 = 0\n$8 = true\n", "size = <optimized out>", nullptr }, nullptr },
        { "inspect-report", "tools/sc_inspect/report.sc", "sc_print(\"ELF64 machine=",
          (const char *const[]){ "p *report", "frame 1", "p argc", "frame 0", nullptr },
          (const char *const[]){ "kind = IMAGE_ELF", "machine = 62, kind = 2, program_headers = 0, section_headers = 0, entry = 4198432",
              "bytes = 64", "digest = 1529703480225630010", "$10 = 2\n", nullptr }, nullptr },
    };
    const M17cStop audio[] = {
        { "riff-format", "tools/sc_wav/riff.sc", wav_frame_bytes_use,
          (const char *const[]){ "p channels", "p rate", "p frame_bytes", "p format.len", nullptr },
          (const char *const[]){ "in wav_read_header (", "$1 = 2\n$2 = 44100\n$3 = 4\n$4 = 16\n",
              "format = {ptr = 0x", nullptr }, nullptr },
        { "pcm-decode", "tools/sc_wav/dsp.sc", "size_t complete = input.len / 4;",
          (const char *const[]){ "p left.len", "frame 1", "info locals", "p gain", "frame 2", "p *input", "frame 0", nullptr },
          (const char *const[]){ "#0  decode_stereo_pcm16 (", "in wav_process_block (", "$5 = 33\n", "$6 = 2\n",
              "sample_rate = 44100, data_bytes = 132, after_data = 0, channels = 2", nullptr }, "left_pcm = " },
        { "pcm-interleave", nullptr, "serialize_stereo_pcm16",
          (const char *const[]){ "p left", "p left.ptr", "p left.len", "p left.ptr[0]@4", "p right.ptr[0]@4", nullptr },
          (const char *const[]){ "in wav_process_block (", "$10 = 33\n$11 = {200, 202, 204, 206}\n$12 = {400, 402, 404, 406}\n",
              nullptr }, nullptr },
        { "vector-load", nullptr, "serialize_stereo_pcm16",
          (const char *const[]){ "x/i $pc", "p left.ptr[0]@left.len", "p right", "p right.len", "p lword", "p rword", nullptr },
          (const char *const[]){ "=> ", "$13 = {200, 202, 204, 206, 208, 210, 212, 214, 216, 218, 220, "
              "222, 224, 226, 228, 230, 232, 234, 236, 238, 240, 242, 244, 246, 248, 250, 252, 254, 256, "
              "258, 260, 262, 264}\n", "len = <optimized out>}",
              "$15 = <optimized out>\n$16 = <optimized out>\n$17 = <optimized out>\n", nullptr }, nullptr },
        { "pcm-tail", "tools/sc_wav/dsp.sc", "output[i * 4] = (char)(uint8_t)lword;",
          (const char *const[]){ "p i", "p lword", "p rword", nullptr },
          (const char *const[]){ "$18 = 32\n$19 = 264\n$20 = 464\n", nullptr }, nullptr },
    };
    const M17cStop image[] = {
        { "tga-header", "tools/sc_img/codec.sc", "uint8_t attributes =",
          (const char *const[]){ "p header", "p header.len", "p header.ptr[12]", "frame 1", "info args", "frame 0", nullptr },
          (const char *const[]){ "in img_read_header (", "$2 = 18\n", "$3 = 33 '!'", nullptr }, nullptr },
        { "pixels-unpack", "tools/sc_img/pixels.sc", "if (!info->tga) {",
          (const char *const[]){ "p *info", "p input.ptr", "p input.len", "p input.ptr[0]@8", "frame 1", "p mode",
              "frame 0", nullptr },
          (const char *const[]){ "width = 33, height = 1, channels = 4, tga = true, alpha = true",
              "$6 = 132\n", "$7 = \"\\020 0\\377\\020 0\\377\"", "$8 = 0\n", nullptr }, nullptr },
        { "bgra-pack", "tools/sc_img/pixels.sc", "if (bg.len > complete",
          (const char *const[]){ "p bg", "p bg.len", "p/x bg.ptr[0]@4", "p/x (unsigned short)ra.ptr[0]",
              "frame 1", "p red", "frame 0", nullptr },
          (const char *const[]){ "in img_pack (", "$10 = 33\n", "$11 = {0x1804, 0x1804, 0x1804, 0x1804}",
              "$12 = 0xff2c\n", "$13 = {ptr = <optimized out>, len = 33}", nullptr }, nullptr },
        { "vector-load", nullptr, "serialize_bgra",
          (const char *const[]){ "x/i $pc", "p/x bg.ptr[0]@bg.len", "p ra", "p ra.len", nullptr },
          (const char *const[]){ "=> ", "$14 = {0x1804 <repeats 33 times>}",
              "len = <optimized out>}", "$16 = <optimized out>\n", nullptr }, nullptr },
    };
    const struct {
        const char *name, *fixture, *mode;
        const char *const *sources;
        const M17cStop *stops;
        size_t count;
    } tools[] = {
        { "sc_inspect", elf, nullptr, (const char *const[]){ "tools/sc_inspect/report.sc", "tools/sc_inspect/elf64.sc",
            "tools/sc_inspect/pe32plus.sc", "tools/sc_inspect/macho64.sc", "tools/sc_inspect/main.sc", nullptr },
            inspect, sizeof inspect / sizeof *inspect },
        { "sc_wav", wav, "double", (const char *const[]){ "tools/sc_wav/main.sc", "tools/sc_wav/riff.sc",
            "tools/sc_wav/dsp.sc", nullptr }, audio, sizeof audio / sizeof *audio },
        { "sc_img", tga, "color", (const char *const[]){ "tools/sc_img/main.sc", "tools/sc_img/codec.sc",
            "tools/sc_img/pixels.sc", nullptr }, image, sizeof image / sizeof *image },
    };
    for (size_t t = 0; t < sizeof tools / sizeof *tools; ++t) {
        for (size_t i = 0; i < 3; ++i) {
            Path plain, debug, log;
            path_format(plain, "%s/%s-%s", work, tools[t].name, isa_names[i]);
            path_format(debug, "%s-g", plain);
            build_test(isas[i], plain, tools[t].sources, nullptr);
            build_test(isas[i], debug, tools[t].sources, (const char *const[]){ "-g", nullptr });
            same_debug_code(plain, debug);
            Blob image_elf = read_file(debug);
            Blob dwarf = verify_dwarf(debug, image_elf);
            path_format(log, "%s.readelf", debug);
            put_blob(log, dwarf);
            free(dwarf.data);
            free(image_elf.data);
            m17c_inspect_frames(debug, i, tools[t].fixture, tools[t].mode, tools[t].stops, tools[t].count);
            printf("PASS [M17c] %s %s live frames, clean DWARF, and byte-identical code and unwind\n",
                   tools[t].name, isa_names[i]);
        }
    }
    printf("M17c GDB and readelf logs: %s\n", work);
}

static void pack_debug(void) {
    Path work, raw, framed;
    work_dir(work, "build/tests", "pack-dwarf");
    path_format(raw, "%s/debug.raw", work);
    path_format(framed, "%s/debug.scp", work);
    put_blob(raw, (Blob){ "AAAAAAAAA", 9 });
    /* Independent 9-byte fixture with one literal and one overlapping match. */
    char frame[] = {
        'S', 'C', 'P', 'K', 1, 0, 0, 0, 9, 0, 0, 0, 5, 0, 0, 0,
        (char)0x89, (char)0xc0, 0x75, 0x33, 0, 'A', (char)0x84, 1, 0,
        0, 0, 0, 0, 0, 0, 0, 0, (char)0x89, (char)0xc0, 0x75, 0x33,
    };
    put_blob(framed, (Blob){ frame, sizeof frame });
    Path match_pc, overlap_pc, match_line, overlap_line;
    source_location(match_line, "tools/sc_pack/codec.sc", "while (length < limit");
    source_location(overlap_line, "tools/sc_pack/codec.sc", "output[pos + i] = output[source + i]");
    const M17cStop compress[] = {
        { "crc", "tools/sc_pack/crc.sc", "block = (block >> 8)",
          (const char *const[]){ "p input.len", "p input.ptr[0]@input.len", nullptr },
          (const char *const[]){ "pack_crc_block (", "byte = 65", "i = 0", "running = 4294967295",
                                "block = 4294967295", "$1 = 9", "$2 = \"AAAAAAAAA\"", nullptr }, nullptr },
        { "crc-updated", "tools/sc_pack/crc.sc", "running = (running >> 8)",
          (const char *const[]){ "frame 1", "p raw", "p stats->framed_bytes", "frame 0", nullptr },
          (const char *const[]){ "block = 740712820", "running = 4294967295", "in pack_compress",
                                "$3 = 9", "$4 = 8", nullptr }, nullptr },
        { "match", "tools/sc_pack/codec.sc", "while (length < limit",
          (const char *const[]){ "p input.len", "p input.ptr[0]@input.len", nullptr },
          (const char *const[]){ "pack_find_matches (", "length = 0", "limit = 8", "source = 0",
                                "at = 1", "hash = <optimized out>", "$5 = 9", "$6 = \"AAAAAAAAA\"", nullptr }, nullptr },
        { "match-byte", nullptr, match_pc,
          (const char *const[]){ "x/i $pc", "p length", "p input.ptr[at]", nullptr },
          (const char *const[]){ "pack_find_matches (", "=> ", "$7 = 0", "$8 = 65", nullptr }, nullptr },
    };
    const M17cStop decompress[] = {
        { "decode", "tools/sc_pack/codec.sc", "if (distance == 0 || distance > written)",
          (const char *const[]){ "p output.ptr[0]", "p input.len", "p /x input.ptr[0]@input.len", nullptr },
          (const char *const[]){ "pack_decode_tokens (", "distance = 1", "length = 8", "written = 1",
                                "read = 3", "$1 = 65", "$2 = 5", "$3 = {0x0, 0x41, 0x84, 0x1, 0x0}", nullptr }, nullptr },
        { "overlap-byte", nullptr, overlap_pc,
          (const char *const[]){ "x/i $pc", "frame 1", "p written", "p output.ptr[0]", nullptr },
          (const char *const[]){ "copy_match (", "pack_decode_tokens (input=", "=> ", "$4 = 1", "$5 = 65", nullptr }, nullptr },
        { "decode-exit", "tools/sc_pack/codec.sc", "return written == output.len;",
          (const char *const[]){ "p output.len", nullptr },
          (const char *const[]){ "written = 9", "read = <optimized out>", "$6 = 9", nullptr }, nullptr },
    };
    for (size_t i = 0; i < 3; ++i) {
        Path plain, debug, path;
        path_format(plain, "%s/%s", work, isa_names[i]);
        path_format(debug, "%s-g", plain);
        build_test(isas[i], plain, pack_sources, nullptr);
        build_test(isas[i], debug, pack_sources, (const char *const[]){ "-g", nullptr });
        same_debug_code(plain, debug);
        Blob elf = read_file(debug);
        Blob dump = verify_dwarf(debug, elf);
        REQUIRE(has(dump, "pack_find_matches") && has(dump, "pack_emit_tokens") &&
                has(dump, "pack_crc_block") && has(dump, "pack_decode_tokens"));
        path_format(path, "%s.readelf", debug);
        put_blob(path, dump);
        free(dump.data);
        free(elf.data);
        Blob verify = command_output((const char *const[]){ "llvm-dwarfdump", "--verify", debug, nullptr });
        REQUIRE(has(verify, "No errors.") && !has(verify, "warning:"));
        path_format(path, "%s.verify", debug);
        put_blob(path, verify);
        free(verify.data);
        const char *byte_load = i == 2 ? "ldrb" : "movzbq";
        path_format(match_pc, "*0x%" PRIx64,
                    debug_load(debug, "pack_find_matches", byte_load, i == 2, 0, match_line));
        path_format(overlap_pc, "*0x%" PRIx64,
                    debug_load(debug, "pack_decode_tokens", byte_load, i == 2, 0, overlap_line));
        m17c_inspect_frames(debug, i, "compress", raw, compress, sizeof compress / sizeof *compress);
        Path decoder;
        path_format(decoder, "%s-decode", debug);
        REQUIRE(link(debug, decoder) == 0);
        m17c_inspect_frames(decoder, i, "decompress", framed, decompress, sizeof decompress / sizeof *decompress);
        printf("PASS [M18c] %s sc_pack DWARF 5, section parity, and seven optimized GDB stops\n", isa_names[i]);
    }
    printf("sc_pack DWARF and GDB logs %s\n", work);
}

static void window_trap_locations(void) {
    const char *source = "tests/m18c/window_locations.sc";
    const struct {
        const char *arg, *function, *marker;
    } cases[] = {
        { "x", "match", "bytes[left + k]" },
        { "xx", "match", "bytes[right + k]" },
        { "xxx", "copy", "dst[out + k]" },
        { "xxxx", "copy", "src[in + k]" },
    };
    Path work;
    work_dir(work, "build/tests", "m18c-window-debug");
    for (size_t i = 0; i < 3; ++i) {
        Path plain, debug;
        path_format(plain, "%s/%s", work, isa_names[i]);
        path_format(debug, "%s-g", plain);
        const char *const sources[] = { source, nullptr };
        build_test(isas[i], plain, sources, nullptr);
        build_test(isas[i], debug, sources, (const char *const[]){ "-g", nullptr });
        same_debug_code(plain, debug);
        Debugger d = debugger(i == 2, i == 1);
        for (size_t j = 0; j < sizeof cases / sizeof *cases; ++j) {
            Path run, location, log;
            path_format(run, "run %s", cases[j].arg);
            source_location(location, source, cases[j].marker);
            Result r = debug_result(&d, debug, (const char *const[]){ cases[j].arg, nullptr }, run,
                                    nullptr, (const char *const[]){ "-ex", "bt", nullptr });
            check_gdb_status("byte-window trap location", r);
            path_format(log, "%s-%zu.gdb", debug, j + 1);
            put_blob(log, r.out);
            REQUIRE(has(r.out, i == 2 ? "Program received signal SIGTRAP," : "Program received signal SIGILL,"));
            check_frames(r.out.data, (const Trace[]){ { cases[j].function, location } }, 1);
            free_result(r);
        }
        printf("PASS %s byte-window trap source locations and section parity\n", isa_names[i]);
    }
}

void debug_workflow(const char *mode, const char *extra) {
    make_dir("build/tests");
    if (strcmp(mode, "m11a") == 0 && extra != nullptr) m11a(extra);
    else if (strcmp(mode, "m11b") == 0 && extra != nullptr) m11b(extra);
    else if (strcmp(mode, "m11c") == 0) m11c();
    else if (strcmp(mode, "m17a") == 0) m17a();
    else if (strcmp(mode, "dwarf-artificial") == 0) dwarf_artificial();
    else if (strcmp(mode, "dwarf-owned-arrays") == 0) dwarf_owned_arrays();
    else if (strcmp(mode, "m17b") == 0) m17b();
    else if (strcmp(mode, "m17c") == 0) m17c();
    else if (strcmp(mode, "m17c-scope") == 0) m17c_regression(false);
    else if (strcmp(mode, "m17c-simd-stack") == 0) m17c_regression(true);
    else if (strcmp(mode, "wav-debug") == 0 && extra != nullptr) wav_debug(extra);
    else if (strcmp(mode, "stereo-debug") == 0) stereo_debug();
    else if (strcmp(mode, "img-debug") == 0) img_debug();
    else if (strcmp(mode, "planar-debug") == 0) planar_debug(false);
    else if (strcmp(mode, "metrics-debug") == 0) planar_debug(true);
    else if (strcmp(mode, "pack-debug") == 0) {
        pack_debug();
        window_trap_locations();
    }
    else if (strcmp(mode, "pack-traps") == 0) window_trap_locations();
    else REQUIRE(false);
}
