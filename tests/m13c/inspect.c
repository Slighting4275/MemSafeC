#define _POSIX_C_SOURCE 200809L

#include "harness.h"

#include <ctype.h>
#include <elf.h>
#include <inttypes.h>
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define ELEMENT_SOURCE "tests/m13a/kernels.sc"
#define REDUCTION_SOURCE "tests/m13b/kernels.sc"
#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))

typedef struct Insn {
    uint64_t pc;
    uint8_t bytes[16];
    size_t size;
    char op[24], args[160];
} Insn;

typedef struct Instructions {
    Insn *items;
    size_t count;
} Instructions;

typedef struct Loop {
    size_t first, branch;
} Loop;

typedef enum Op { NONE, ADD, SUB, MUL, DIV } Op;
typedef enum Access { REGISTER, READ, WRITE } Access;
typedef struct Kernel {
    const char *name;
    unsigned bits, loads;
    Op first, second;
} Kernel;

static const Kernel elements[] = {
    { "add_f32", 32, 2, ADD, NONE }, { "sub_f32", 32, 2, SUB, NONE },
    { "mul_f32", 32, 2, MUL, NONE }, { "div_f32", 32, 2, DIV, NONE },
    { "add_f64", 64, 2, ADD, NONE }, { "sub_f64", 64, 2, SUB, NONE },
    { "mul_f64", 64, 2, MUL, NONE }, { "div_f64", 64, 2, DIV, NONE },
    { "chained_f32", 32, 2, ADD, SUB }, { "chained_f64", 64, 2, ADD, SUB },
    { "scale_f32", 32, 1, MUL, NONE }, { "scale_f64", 64, 1, DIV, NONE },
};
static const Kernel reductions[] = {
    { "sum_f32", 32, 1, ADD, NONE }, { "sum_f64", 64, 1, ADD, NONE },
    { "dot_f32", 32, 2, MUL, ADD }, { "dot_f64", 64, 2, MUL, ADD },
};

static Instructions disassemble(const char *binary, bool arm) {
    Blob dump = command_output((const char *const[]){ "llvm-objdump", "-d", binary, nullptr });
    char path[FP_PATH_SIZE];
    snprintf(path, sizeof path, "%s.disasm.txt", binary);
    write_file(path, dump.data);
    size_t capacity = 256;
    Insn *items = calloc(capacity, sizeof(*items));
    REQUIRE(items != nullptr);
    size_t count = 0;
    char *state;
    for (char *line = strtok_r(dump.data, "\n", &state); line != nullptr;
         line = strtok_r(nullptr, "\n", &state)) {
        char *colon;
        uint64_t pc = strtoull(line, &colon, 16);
        if (colon == line || *colon != ':') continue;
        char *mnemonic = strchr(colon + 1, '\t');
        if (mnemonic == nullptr) continue;
        Insn ins = { .pc = pc };
        for (char *cursor = colon + 1; cursor < mnemonic;) {
            if (isspace((unsigned char)*cursor)) {
                ++cursor;
                continue;
            }
            char *after;
            unsigned long number = strtoul(cursor, &after, 16);
            REQUIRE(after - cursor == (arm ? 8 : 2));
            size_t bytes = arm ? 4 : 1;
            REQUIRE(ins.size + bytes <= sizeof ins.bytes);
            for (size_t i = 0; i < bytes; ++i) ins.bytes[ins.size++] = (uint8_t)(number >> (8 * i));
            cursor = after;
        }
        REQUIRE(ins.size != 0);
        int read = 0;
        REQUIRE(sscanf(mnemonic, "%23s%n", ins.op, &read) == 1);
        const char *args = mnemonic + read;
        while (*args != '\0' && isspace((unsigned char)*args)) ++args;
        snprintf(ins.args, sizeof ins.args, "%s", args);
        if (count == capacity) {
            capacity *= 2;
            items = realloc(items, capacity * sizeof(*items));
            REQUIRE(items != nullptr);
        }
        items[count++] = ins;
    }
    free(dump.data);
    REQUIRE(count != 0);
    return (Instructions){ items, count };
}

static Op fp_opcode(const Insn *ins, bool packed) {
    const char *name = ins->op;
    bool arm = name[0] == 'f';
    if (arm || name[0] == 'v') ++name;
    static const char *const names[] = { "add", "sub", "mul", "div" };
    for (size_t i = 0; i < ARRAY_LEN(names); ++i) {
        if (strncmp(name, names[i], 3) != 0) continue;
        bool match;
        if (arm) {
            match = packed ? (name[3] == '.' || (name[3] == '\0' && ins->args[0] == 'v'))
                           : name[3] == '\0' && (ins->args[0] == 's' || ins->args[0] == 'd');
        } else {
            match = (name[3] == (packed ? 'p' : 's')) &&
                    (name[4] == 's' || name[4] == 'd') && name[5] == '\0';
        }
        if (match) return (Op)(ADD + i);
    }
    return NONE;
}

static bool ends_with(const char *text, const char *suffix) {
    size_t length = strlen(text), tail = strlen(suffix);
    return length >= tail && strcmp(text + length - tail, suffix) == 0;
}

static size_t pc_index(Instructions insns, uint64_t pc) {
    size_t lo = 0, hi = insns.count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (insns.items[mid].pc < pc) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

static size_t find_loops(Instructions insns, bool arm, Loop *loops, size_t capacity) {
    size_t count = 0;
    for (size_t i = 0; i < insns.count; ++i) {
        const Insn *branch = &insns.items[i];
        if (strcmp(branch->op, arm ? "b.lo" : "jb") != 0) continue;
        uint64_t head = strtoull(branch->args, nullptr, 0);
        if (head >= branch->pc || head < insns.items[0].pc) continue;
        size_t first = pc_index(insns, head);
        if (insns.items[first].pc != head) continue;
        for (size_t j = first; j < i; ++j) {
            if (fp_opcode(&insns.items[j], true) != NONE) {
                REQUIRE(count < capacity);
                loops[count++] = (Loop){ first, i };
                break;
            }
        }
    }
    return count;
}

static Access vector_access(const Insn *ins, bool arm) {
    if (arm) {
        if (ins->args[0] == 'q') {
            if (strcmp(ins->op, "ldr") == 0) return READ;
            if (strcmp(ins->op, "str") == 0) return WRITE;
        }
        return REGISTER;
    }
    const char *op = ins->op[0] == 'v' ? ins->op + 1 : ins->op;
    if (strchr(ins->args, '(') == nullptr ||
        (strcmp(op, "movups") != 0 && strcmp(op, "movupd") != 0)) return REGISTER;
    return ins->args[0] == '%' ? WRITE : READ;
}

static size_t join_end(Instructions insns, Loop loop, bool arm) {
    for (size_t i = loop.branch + 1; i < insns.count && i <= loop.branch + 20; ++i) {
        if (strcmp(insns.items[i].op, arm ? "b" : "jmp") == 0) return i;
    }
    REQUIRE(false);
}

static bool has_op(Instructions insns, size_t start, size_t end, const char *op) {
    for (size_t i = start; i < end; ++i) {
        const char *actual = insns.items[i].op;
        size_t n = strlen(op);
        if (strncmp(actual, op, n) == 0 && (actual[n] == '\0' || actual[n] == '.')) return true;
    }
    return false;
}

static void verify_loop(Instructions insns, Loop loop, const Kernel *kernel,
                        const NativeTarget *target, bool reduction) {
    Op expected[] = { kernel->first, kernel->second };
    unsigned ops = 0, reads = 0, writes = 0;
    bool step = false;
    unsigned lanes = (target->avx ? 256u : 128u) / kernel->bits;
    char increment[16];
    snprintf(increment, sizeof increment, target->arm ? "#0x%x" : "$0x%x,", lanes);
    for (size_t i = loop.first; i < loop.branch; ++i) {
        const Insn *ins = &insns.items[i];
        Op fp = fp_opcode(ins, true);
        if (fp != NONE) {
            REQUIRE(ops < ARRAY_LEN(expected) && fp == expected[ops++]);
            if (target->arm) {
                const char *arrangement = kernel->bits == 32 ? ".4s" : ".2d";
                REQUIRE(strstr(ins->op, arrangement) != nullptr || strstr(ins->args, arrangement) != nullptr);
            } else {
                REQUIRE(ends_with(ins->op, kernel->bits == 32 ? "ps" : "pd"));
                REQUIRE(strstr(ins->args, target->avx ? "%ymm" : "%xmm") != nullptr);
            }
            continue;
        }
        Access access = vector_access(ins, target->arm);
        if (access != REGISTER) {
            if (target->arm) {
                REQUIRE(strstr(ins->args, "[sp") == nullptr && strstr(ins->args, "[x29") == nullptr);
            } else {
                REQUIRE(strstr(ins->args, "%rsp") == nullptr && strstr(ins->args, "%rbp") == nullptr);
                REQUIRE(strstr(ins->args, target->avx ? "%ymm" : "%xmm") != nullptr);
                REQUIRE(ends_with(ins->op, kernel->bits == 32 ? "ups" : "upd"));
            }
            if (access == READ) ++reads;
            else ++writes;
            continue;
        }
        if (target->arm) {
            REQUIRE(strcmp(ins->op, "add") == 0 || strcmp(ins->op, "cmp") == 0);
        } else {
            REQUIRE(strcmp(ins->op, "addq") == 0 || strcmp(ins->op, "cmpq") == 0 ||
                    (strcmp(ins->op, "movdqa") == 0 && strchr(ins->args, '(') == nullptr));
        }
        if (strcmp(ins->op, target->arm ? "add" : "addq") == 0 && strstr(ins->args, increment) != nullptr) {
            step = true;
        }
    }
    REQUIRE(step && ops == (kernel->second != NONE ? 2u : 1u));
    REQUIRE(reads == kernel->loads && writes == (reduction ? 0u : 1u));
    if (reduction || target->avx) {
        size_t start = loop.branch + 1, end = join_end(insns, loop, target->arm);
        if (target->avx) {
            bool clean = false;
            for (size_t i = start; i < end; ++i) {
                if (strcmp(insns.items[i].op, "vzeroupper") == 0) clean = true;
                else if (strstr(insns.items[i].args, "%ymm") != nullptr) clean = false;
            }
            REQUIRE(clean);
            if (reduction) REQUIRE(has_op(insns, start, end, "vextractf128") &&
                                   has_op(insns, start, end, "vunpckhpd"));
        } else if (target->arm) {
            REQUIRE(has_op(insns, start, end, "faddp"));
        } else {
            REQUIRE(has_op(insns, start, end, "unpckhpd"));
            REQUIRE(has_op(insns, start, end, "shufps") == (kernel->bits == 32));
        }
    }
}

static void compare_bodies(Instructions a, Loop first, Instructions b, Loop second) {
    REQUIRE(first.branch - first.first == second.branch - second.first);
    for (size_t i = 0; i <= first.branch - first.first; ++i) {
        const Insn *x = &a.items[first.first + i], *y = &b.items[second.first + i];
        REQUIRE(x->size == y->size && memcmp(x->bytes, y->bytes, x->size) == 0);
    }
}

static void check_kernel_set(bool reduction) {
    const Kernel *kernels = reduction ? reductions : elements;
    size_t count = reduction ? ARRAY_LEN(reductions) : ARRAY_LEN(elements);
    const char *kind = reduction ? "reduction" : "element";
    char source[FP_PATH_SIZE], binary[FP_PATH_SIZE];
    snprintf(source, sizeof source, FP_WORK "/%s-encoding.sc", kind);
    write_file(source, reduction ? "#include \"../../" REDUCTION_SOURCE "\"\nint main(void) { return 0; }\n"
                                 : "#include \"../../" ELEMENT_SOURCE "\"\nint main(void) { return 0; }\n");
    Instructions linux_neon = {};
    Loop linux_loops[ARRAY_LEN(elements)] = {};
    for (size_t k = 0; k < ARRAY_LEN(targets); ++k) {
        const NativeTarget *target = &targets[k];
        if (reduction) {
            snprintf(binary, sizeof binary, FP_WORK "/strict-%s", target->name);
            native_build(binary, source, target, false, false);
            Instructions strict = disassemble(binary, target->arm);
            for (size_t i = 0; i < strict.count; ++i) {
                REQUIRE(fp_opcode(&strict.items[i], true) == NONE &&
                        strstr(strict.items[i].args, "%ymm") == nullptr);
            }
            free(strict.items);
        }
        snprintf(binary, sizeof binary, FP_WORK "/%s-%s", kind, target->name);
        native_build(binary, source, target, reduction, false);
        Instructions insns = disassemble(binary, target->arm);
        Loop loops[ARRAY_LEN(elements)] = {};
        REQUIRE(find_loops(insns, target->arm, loops, ARRAY_LEN(loops)) == count);
        for (size_t i = 0; i < count; ++i) verify_loop(insns, loops[i], &kernels[i], target, reduction);
        if (k == 2) {
            linux_neon = insns;
            memcpy(linux_loops, loops, count * sizeof(*loops));
        } else {
            if (k == 3) {
                for (size_t i = 0; i < count; ++i) compare_bodies(linux_neon, linux_loops[i], insns, loops[i]);
                free(linux_neon.items);
            }
            free(insns.items);
        }
    }
    printf("PASS [M13] %zu %s bodies without spills, reloads or bounds-trap branches, "
           "%zu byte-identical Linux/macOS NEON pairs\n", count * ARRAY_LEN(targets), kind, count);
}

void check_encodings(void) {
    check_kernel_set(false);
    check_kernel_set(true);
}

void check_avx_boundaries(const char *binary) {
    Instructions insns = disassemble(binary, false);
    size_t functions[3], count = 0;
    for (size_t i = 0; i < insns.count && count < ARRAY_LEN(functions); ++i) {
        if (strcmp(insns.items[i].op, "pushq") == 0 && strcmp(insns.items[i].args, "%rbp") == 0) {
            functions[count++] = i;
        }
    }
    REQUIRE(count == ARRAY_LEN(functions));
    for (size_t i = 0; i < 2; ++i) {
        Instructions fn = { insns.items + functions[i], functions[i + 1] - functions[i] };
        Loop loop;
        REQUIRE(find_loops(fn, false, &loop, 1) == 1);
        size_t join = join_end(fn, loop, false);
        REQUIRE(join > loop.branch + 1 && strcmp(fn.items[join - 1].op, "vzeroupper") == 0);
        if (i == 1) REQUIRE(has_op(fn, loop.branch + 1, join, "vextractf128"));
        bool clean = false;
        unsigned calls = 0, returns = 0;
        for (size_t j = 0; j < fn.count; ++j) {
            const Insn *ins = &fn.items[j];
            if (strcmp(ins->op, "vzeroupper") == 0) clean = true;
            else if (strstr(ins->args, "%ymm") != nullptr) clean = false;
            else if (strcmp(ins->op, "callq") == 0) {
                REQUIRE(clean && ((ins->args[0] == '*') == (calls == 0)));
                ++calls;
                clean = false;
            } else if (strcmp(ins->op, "retq") == 0) {
                REQUIRE(clean);
                ++returns;
                clean = false;
            }
        }
        REQUIRE(calls == 2 && returns == 1);
    }
    free(insns.items);
    puts("PASS [M13b] vzeroupper at two FP vector exits and before each indirect call, direct call and return");
}

typedef struct Section {
    const char *data;
    size_t size;
} Section;

static const char *file_slice(Blob image, uint64_t offset, uint64_t size) {
    REQUIRE(offset <= image.size && size <= image.size - offset);
    return image.data + offset;
}

static Elf64_Shdr section_header(Blob image, const Elf64_Ehdr *header, unsigned index) {
    REQUIRE(index < header->e_shnum);
    Elf64_Shdr result;
    memcpy(&result, file_slice(image, header->e_shoff + (uint64_t)index * sizeof result, sizeof result),
           sizeof result);
    return result;
}

static Section section(Blob image, const char *name) {
    Elf64_Ehdr header;
    memcpy(&header, file_slice(image, 0, sizeof header), sizeof header);
    REQUIRE(memcmp(header.e_ident, ELFMAG, SELFMAG) == 0 &&
            header.e_ident[EI_CLASS] == ELFCLASS64 && header.e_ident[EI_DATA] == ELFDATA2LSB &&
            header.e_shentsize == sizeof(Elf64_Shdr));
    (void)file_slice(image, header.e_shoff, header.e_shnum * sizeof(Elf64_Shdr));
    Elf64_Shdr strings = section_header(image, &header, header.e_shstrndx);
    const char *strings_data = file_slice(image, strings.sh_offset, strings.sh_size);
    for (unsigned i = 0; i < header.e_shnum; ++i) {
        Elf64_Shdr head = section_header(image, &header, i);
        REQUIRE(head.sh_name < strings.sh_size);
        const char *label = strings_data + head.sh_name;
        REQUIRE(memchr(label, '\0', strings.sh_size - head.sh_name) != nullptr);
        if (strcmp(label, name) == 0) {
            REQUIRE(head.sh_type == SHT_PROGBITS && head.sh_size != 0);
            return (Section){ file_slice(image, head.sh_offset, head.sh_size), head.sh_size };
        }
    }
    fprintf(stderr, "Missing ELF section %s\n", name);
    REQUIRE(false);
}

static void compare_sections(const char *plain, const char *other) {
    Blob a = read_file(plain), b = read_file(other);
    const char *const names[] = { ".text", ".eh_frame" };
    for (size_t i = 0; i < ARRAY_LEN(names); ++i) {
        Section x = section(a, names[i]), y = section(b, names[i]);
        if (x.size != y.size || memcmp(x.data, y.data, x.size) != 0) {
            fprintf(stderr, "%s differs between %s and %s (%zu and %zu bytes)\n",
                    names[i], plain, other, x.size, y.size);
            REQUIRE(false);
        }
    }
    free(a.data);
    free(b.data);
}

typedef struct Function {
    char name[64];
    uint64_t low, high;
} Function;

static size_t dwarf_functions(const char *binary, Function *functions, size_t capacity) {
    Blob info = command_output((const char *const[]){ "llvm-dwarfdump", "--debug-info", binary, nullptr });
    size_t count = 0;
    Function fn = {};
    bool in_subprogram = false;
    char *state;
    for (char *line = strtok_r(info.data, "\n", &state); line != nullptr; line = strtok_r(nullptr, "\n", &state)) {
        if (strncmp(line, "0x", 2) == 0 && strstr(line, "DW_TAG_") != nullptr) {
            in_subprogram = strstr(line, "DW_TAG_subprogram") != nullptr;
            fn = (Function){};
        }
        if (!in_subprogram) continue;
        const char *name = strstr(line, "DW_AT_name");
        const char *low = strstr(line, "DW_AT_low_pc");
        const char *high = strstr(line, "DW_AT_high_pc");
        if (name != nullptr) REQUIRE(sscanf(name, "DW_AT_name (\"%63[^\"]", fn.name) == 1);
        if (low != nullptr) REQUIRE(sscanf(low, "DW_AT_low_pc (%" SCNx64, &fn.low) == 1);
        if (high != nullptr) REQUIRE(sscanf(high, "DW_AT_high_pc (%" SCNx64, &fn.high) == 1);
        if (fn.name[0] != '\0' && fn.low != 0 && fn.high > fn.low) {
            REQUIRE(count < capacity);
            functions[count++] = fn;
            in_subprogram = false;
        }
    }
    free(info.data);
    return count;
}

typedef struct LineRow {
    uint64_t pc;
    unsigned line, column, file;
} LineRow;

typedef struct LineTable {
    LineRow *rows;
    size_t count;
} LineTable;

static LineTable dwarf_lines(const char *binary) {
    Blob dump = command_output((const char *const[]){ "llvm-dwarfdump", "--debug-line", binary, nullptr });
    char path[FP_PATH_SIZE];
    snprintf(path, sizeof path, "%s.lines.txt", binary);
    write_file(path, dump.data);
    size_t capacity = 256, count = 0;
    LineRow *rows = malloc(capacity * sizeof(*rows));
    REQUIRE(rows != nullptr);
    unsigned files[16] = {}, pending = UINT_MAX;
    char *state;
    for (char *line = strtok_r(dump.data, "\n", &state); line != nullptr; line = strtok_r(nullptr, "\n", &state)) {
        unsigned file;
        if (sscanf(line, "file_names[ %u]", &file) == 1) {
            REQUIRE(file < ARRAY_LEN(files));
            pending = file;
        } else if (pending != UINT_MAX && strstr(line, "name: ") != nullptr) {
            files[pending] = ends_with(line, ELEMENT_SOURCE "\"") ? 1
                             : ends_with(line, REDUCTION_SOURCE "\"") ? 2 : 0;
            pending = UINT_MAX;
        } else if (strncmp(line, "0x", 2) == 0 && strstr(line, "end_sequence") == nullptr) {
            LineRow row;
            REQUIRE(sscanf(line, "%" SCNx64 "%u %u %u", &row.pc, &row.line, &row.column, &row.file) == 4);
            REQUIRE(row.file < ARRAY_LEN(files));
            row.file = files[row.file];
            if (count == capacity) {
                capacity *= 2;
                rows = realloc(rows, capacity * sizeof(*rows));
                REQUIRE(rows != nullptr);
            }
            REQUIRE(count == 0 || rows[count - 1].pc <= row.pc);
            rows[count++] = row;
        }
    }
    free(dump.data);
    REQUIRE(count != 0);
    return (LineTable){ rows, count };
}

typedef enum SpanPart { VECTOR, TAIL, HORIZONTAL, TRAP } SpanPart;
typedef struct SpanCheck {
    LineTable table;
    FILE *log;
    const char *name;
    uint64_t function_start;
    unsigned line, file;
    unsigned *counts;
} SpanCheck;

static void verify_span(const SpanCheck *check, const Insn *ins, unsigned column, SpanPart part) {
    size_t lo = 0, hi = check->table.count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (check->table.rows[mid].pc <= ins->pc) lo = mid + 1;
        else hi = mid;
    }
    REQUIRE(lo > 0 && check->table.rows[lo - 1].pc >= check->function_start);
    LineRow row = check->table.rows[lo - 1];
    REQUIRE(check->file == 1 || check->file == 2);
    const char *source = check->file == 1 ? ELEMENT_SOURCE : REDUCTION_SOURCE;
    if (row.file != check->file || row.line != check->line || row.column != column) {
        fprintf(stderr, "%s %s at %#" PRIx64 " maps to %u:%u:%u, expected %s:%u:%u\n",
                check->name, ins->op, ins->pc, row.file, row.line, row.column, source, check->line, column);
        REQUIRE(false);
    }
    static const char *const parts[] = { "vector", "scalar tail", "horizontal", "bounds trap" };
    ++check->counts[part];
    fprintf(check->log, "%s\t%s\t%#" PRIx64 "\t%s\t%s:%u:%u\n",
            check->name, parts[part], ins->pc, ins->op, source, row.line, row.column);
}

static void loop_source(const char *source, const char *name, unsigned *row, char *line, size_t capacity) {
    char function[80];
    snprintf(function, sizeof function, " %s(", name);
    const char *start = strstr(source, function);
    REQUIRE(start != nullptr);
    const char *loop = strstr(start, "\n    for (");
    const char *close = strstr(start, "\n}");
    REQUIRE(loop != nullptr && close != nullptr && loop < close);
    ++loop;
    const char *end = strchr(loop, '\n');
    REQUIRE(end != nullptr && (size_t)(end - loop) < capacity);
    *row = 1;
    for (const char *p = source; p < loop; ++p) *row += *p == '\n';
    memcpy(line, loop, (size_t)(end - loop));
    line[end - loop] = '\0';
}

static unsigned column(const char *line, const char *token, const char *after) {
    const char *at = strstr(after, token);
    REQUIRE(at != nullptr);
    return (unsigned)(at - line + 1);
}

static bool horizontal_op(const Insn *ins) {
    return fp_opcode(ins, true) != NONE || fp_opcode(ins, false) != NONE ||
           strncmp(ins->op, "faddp", 5) == 0 || ends_with(ins->op, "shufps") ||
           ends_with(ins->op, "unpckhpd") || strcmp(ins->op, "vextractf128") == 0;
}

static void kernel_spans(Instructions fn, const SpanCheck *check, const char *line,
                         const Kernel *kernel, bool arm, bool reduction) {
    Loop loop;
    REQUIRE(find_loops(fn, arm, &loop, 1) == 1);
    unsigned assignment = column(line, reduction ? "acc" : "dst[i]", line);
    const char *equal = strchr(line + assignment - 1, '=');
    REQUIRE(equal != nullptr);
    const char *rhs = equal + 1;
    unsigned reads[2] = {};
    size_t num_reads = 0;
    const char *const tokens[] = { "a[i]", "b[i]", "dst[i]" };
    const char *positions[ARRAY_LEN(tokens)] = {};
    for (size_t i = 0; i < ARRAY_LEN(tokens); ++i) positions[i] = strstr(rhs, tokens[i]);
    for (;;) {
        size_t first = ARRAY_LEN(tokens);
        for (size_t i = 0; i < ARRAY_LEN(tokens); ++i) {
            if (positions[i] != nullptr && (first == ARRAY_LEN(tokens) || positions[i] < positions[first])) first = i;
        }
        if (first == ARRAY_LEN(tokens)) break;
        REQUIRE(num_reads < ARRAY_LEN(reads));
        reads[num_reads++] = (unsigned)(positions[first] - line + 1);
        positions[first] = nullptr;
    }
    REQUIRE(num_reads == kernel->loads);
    unsigned first_read = reads[0];
    unsigned load = 0;
    for (size_t i = loop.first; i < loop.branch; ++i) {
        const Insn *ins = &fn.items[i];
        Op op = fp_opcode(ins, true);
        if (op != NONE) {
            verify_span(check, ins, !reduction || op == MUL ? first_read : assignment, VECTOR);
        } else {
            Access access = vector_access(ins, arm);
            if (access == WRITE) verify_span(check, ins, assignment, VECTOR);
            if (access == READ) {
                REQUIRE(load < num_reads);
                verify_span(check, ins, reads[load++], VECTOR);
            }
        }
    }
    REQUIRE(load == num_reads);
    size_t end = join_end(fn, loop, arm);
    unsigned scalar = 0, horizontal = 0;
    Op wanted[] = { kernel->first, kernel->second };
    for (size_t i = 0; i < fn.count; ++i) {
        const Insn *ins = &fn.items[i];
        if (i >= loop.first && i <= loop.branch) continue;
        if (i > loop.branch && i < end) {
            if (reduction && horizontal_op(ins)) {
                verify_span(check, ins, assignment, HORIZONTAL);
                ++horizontal;
            }
            continue;
        }
        Op op = fp_opcode(ins, false);
        if (op == NONE) continue;
        REQUIRE(scalar < ARRAY_LEN(wanted) && wanted[scalar++] == op);
        unsigned origin = first_read;
        if (reduction && op == ADD) {
            const char *prior = strstr(rhs, "acc +");
            origin = prior != nullptr ? (unsigned)(prior - line + 1) : assignment;
        }
        verify_span(check, ins, origin, TAIL);
    }
    REQUIRE(scalar == (kernel->second == NONE ? 1u : 2u) && (!reduction || horizontal != 0));
}

static void trap_spans(Instructions fn, const SpanCheck *check, const char *line,
                       const char *token, unsigned want, bool arm) {
    const char *after = line;
    unsigned count = 0;
    for (size_t i = 0; i < fn.count; ++i) {
        const Insn *ins = &fn.items[i];
        REQUIRE(fp_opcode(ins, true) == NONE);
        if (strcmp(ins->op, arm ? "brk" : "ud2") != 0) continue;
        unsigned col = column(line, token, after);
        after = line + col - 1 + strlen(token);
        verify_span(check, ins, col, TRAP);
        ++count;
    }
    REQUIRE(count == want && strstr(after, token) == nullptr);
}

static Instructions function_instructions(Instructions all, const Function *ranges, size_t count,
                                         const char *name) {
    for (size_t i = 0; i < count; ++i) {
        if (strcmp(ranges[i].name, name) != 0) continue;
        size_t begin = pc_index(all, ranges[i].low), end = pc_index(all, ranges[i].high);
        REQUIRE(begin < end && all.items[begin].pc == ranges[i].low);
        return (Instructions){ all.items + begin, end - begin };
    }
    fprintf(stderr, "Missing DWARF subprogram %s\n", name);
    REQUIRE(false);
}

static void verify_fp_debug(const char *binary, const NativeTarget *target) {
    Blob verify = command_output((const char *const[]){ "llvm-dwarfdump", "--verify", binary, nullptr });
    REQUIRE(strstr(verify.data, "No errors.") != nullptr && strstr(verify.data, "warning:") == nullptr);
    free(verify.data);
    Blob elf_dump = command_output((const char *const[]){ "readelf", "--debug-dump=info,rawline,frames", binary, nullptr });
    REQUIRE(strstr(elf_dump.data, "DW_TAG_subprogram") != nullptr &&
            strstr(elf_dump.data, "Line Number Statements") != nullptr && strstr(elf_dump.data, " FDE ") != nullptr);
    free(elf_dump.data);
    Instructions decoded = disassemble(binary, target->arm);
    LineTable table = dwarf_lines(binary);
    Function ranges[64] = {};
    size_t range_count = dwarf_functions(binary, ranges, ARRAY_LEN(ranges));
    char path[FP_PATH_SIZE];
    snprintf(path, sizeof path, "%s.spans.tsv", binary);
    FILE *log = fopen(path, "wb");
    REQUIRE(log != nullptr);
    fputs("kernel\tpart\tpc\tinstruction\tsource\n", log);
    unsigned counts[4] = {};
    for (unsigned file = 1; file <= 2; ++file) {
        bool reduction = file == 2;
        const Kernel *cases = reduction ? reductions : elements;
        size_t n = reduction ? ARRAY_LEN(reductions) : ARRAY_LEN(elements);
        Blob source = read_file(reduction ? REDUCTION_SOURCE : ELEMENT_SOURCE);
        for (size_t i = 0; i < n; ++i) {
            Instructions fn = function_instructions(decoded, ranges, range_count, cases[i].name);
            SpanCheck check = { table, log, cases[i].name, fn.items[0].pc, 0, file, counts };
            char line[160];
            loop_source(source.data, check.name, &check.line, line, sizeof line);
            kernel_spans(fn, &check, line, &cases[i], target->arm, reduction);
        }
        for (size_t i = 0; i < 2; ++i) {
            const char *name = reduction ? (i == 0 ? "unchecked_dot_f32" : "unchecked_dot_f64")
                                         : (i == 0 ? "read_unproven" : "write_unproven");
            const char *token = reduction ? "b[i]" : (i == 0 ? "in[i]" : "dst[i]");
            Instructions fn = function_instructions(decoded, ranges, range_count, name);
            SpanCheck check = { table, log, name, fn.items[0].pc, 0, file, counts };
            char line[160];
            loop_source(source.data, name, &check.line, line, sizeof line);
            trap_spans(fn, &check, line, token, !reduction && i == 0 ? 2 : 1, target->arm);
        }
        free(source.data);
    }
    REQUIRE(fclose(log) == 0);
    free(table.rows);
    free(decoded.items);
    printf("PASS [M13c] %s readelf and LLVM DWARF: %u vector instructions, %u scalar tail ops, "
           "%u horizontal reduction ops and %u exact trap locations\n", target->name,
           counts[VECTOR], counts[TAIL], counts[HORIZONTAL], counts[TRAP]);
}

void check_fp_debug(void) {
    const char *source = FP_WORK "/debug.sc";
    write_file(source, "#include \"../../" ELEMENT_SOURCE "\"\n#include \"../../" REDUCTION_SOURCE "\"\n"
                       "int main(void) { return 0; }\n");
    for (size_t i = 0; i < 3; ++i) {
        const NativeTarget *target = &targets[i];
        char plain[FP_PATH_SIZE], debug[FP_PATH_SIZE];
        snprintf(plain, sizeof plain, FP_WORK "/fp-%s", target->name);
        snprintf(debug, sizeof debug, FP_WORK "/fp-%s-g", target->name);
        native_build(plain, source, target, true, false);
        native_build(debug, source, target, true, true);
        compare_sections(plain, debug);
        verify_fp_debug(debug, target);
        printf("PASS [M13c] %s FP .text and .eh_frame byte-identical with and without -g\n", target->name);
    }
}

typedef enum NarrowKind {
    NARROW_MONO, NARROW_STEREO, NARROW_PACK, NARROW_PEAK, NARROW_SERIALIZE, NARROW_INTERLEAVE, NARROW_COUNT
} NarrowKind;

typedef struct NarrowBody {
    uint8_t bytes[256];
    size_t size;
} NarrowBody;

static bool narrow_branch(const char *op) {
    return op[0] == 'j' || strncmp(op, "call", 4) == 0 || strncmp(op, "ret", 3) == 0 ||
           strcmp(op, "b") == 0 || strncmp(op, "b.", 2) == 0 || strncmp(op, "bl", 2) == 0 ||
           strncmp(op, "cb", 2) == 0 || strncmp(op, "tb", 2) == 0 || strcmp(op, "br") == 0;
}

static bool narrow_vector_op(Instructions fn, size_t first, size_t end, const char *op) {
    for (size_t i = first; i < end; ++i) {
        const Insn *ins = &fn.items[i];
        size_t n = strlen(op);
        if (strncmp(ins->op, op, n) != 0) continue;
        if (ins->op[n] == '.' || (ins->op[n] == '\0' && ins->args[0] == 'v')) return true;
    }
    return false;
}

static bool narrow_serialization_loop(Instructions fn, size_t first, size_t end, const NativeTarget *target) {
    bool load = false, store = false;
    for (size_t i = first; i < end; ++i) {
        const Insn *ins = &fn.items[i];
        if (target->arm) {
            if (ins->args[0] == 'v') return false;
            if (ins->args[0] != 'q' || strchr(ins->args, '[') == nullptr) continue;
            load |= strcmp(ins->op, "ldr") == 0;
            store |= strcmp(ins->op, "str") == 0;
        } else {
            if (strstr(ins->args, target->avx ? "%ymm" : "%xmm") == nullptr) continue;
            if (strcmp(ins->op, target->avx ? "vmovdqu" : "movdqu") != 0) return false;
            if (strchr(ins->args, '(') == nullptr) continue;
            if (ins->args[0] == '%') store = true;
            else load = true;
        }
    }
    return load && store;
}

static void check_scalar_byte_stores(Instructions fn, const NativeTarget *target, unsigned minimum) {
    const char *store = target->arm ? "strb" : "movb";
    size_t byte_stores = 0;
    for (size_t i = 0; i < fn.count; ++i) {
        const Insn *ins = &fn.items[i];
        byte_stores += strcmp(ins->op, store) == 0;
        if (target->arm) {
            REQUIRE(ins->args[0] != 'q' && ins->args[0] != 'v' && strncmp(ins->op, "st2", 3) != 0);
        } else {
            REQUIRE(strstr(ins->args, "%xmm") == nullptr && strstr(ins->args, "%ymm") == nullptr);
        }
    }
    REQUIRE(byte_stores >= minimum);
}

static void check_narrow_byte_order(const NativeTarget *target, bool stereo) {
    char image[FP_PATH_SIZE];
    snprintf(image, sizeof image, FP_WORK "/%s-byte-order-%s", stereo ? "m16a" : "m15c", target->name);
    native_build(image, stereo ? "tests/m16a/stereo.sc" : "tests/m15b/narrow.sc", target, false, true);
    Instructions all = disassemble(image, target->arm);
    Function ranges[64] = {};
    size_t count = dwarf_functions(image, ranges, ARRAY_LEN(ranges));
    if (stereo) {
        const char *const names[] = { "big_endian", "crossed_channels", "padded_stride", "unproven" };
        for (size_t i = 0; i < ARRAY_LEN(names); ++i)
            check_scalar_byte_stores(function_instructions(all, ranges, count, names[i]), target, 4);
        printf("PASS [M16a] %s big-endian, crossed-channel, padded-stride and unproven loops stay scalar\n", target->name);
    } else {
        check_scalar_byte_stores(function_instructions(all, ranges, count, "serialize_big_endian"), target, 2);
        printf("PASS [M15c audit] %s swapped PCM16 stores stay scalar\n", target->name);
    }
    free(all.items);
}

static void check_narrow_body(Instructions fn, Loop loop, NarrowKind kind,
                              const NativeTarget *target, FILE *log, NarrowBody *body) {
    static const char *const names[] = { "decode", "stereo decode", "clamp and pack", "peak", "serialize", "stereo interleave" };
    static const unsigned loads[] = { 1, 1, 2, 1, 1, 2 }, stores[] = { 2, 2, 1, 0, 1, 2 };
    static const char *const sse_ops[] = {
        "movq", "movdqu", "movdqa", "movups", "punpcklwd", "punpckhwd", "psrad", "pslld",
        "cvtdq2ps", "cvttps2dq", "maxps", "minps", "packssdw", "pxor", "psubd", "pcmpgtd", "pand",
    };
    unsigned reads = 0, writes = 0;
    REQUIRE(body->size == 0);
    fprintf(log, "%s %s\n", target->name, names[kind]);
    for (size_t i = loop.first; i <= loop.branch; ++i) {
        const Insn *ins = &fn.items[i];
        fprintf(log, "  %" PRIx64 "  %s %s\n", ins->pc, ins->op, ins->args);
        REQUIRE(i == loop.branch || !narrow_branch(ins->op));
        REQUIRE(strcmp(ins->op, "ud2") != 0 && strcmp(ins->op, "brk") != 0 && strcmp(ins->op, "int3") != 0);
        REQUIRE(strstr(ins->args, "(%rbp") == nullptr && strstr(ins->args, "(%rsp") == nullptr &&
                strstr(ins->args, "[sp") == nullptr && strstr(ins->args, "[x29") == nullptr);
        if (!target->arm && !target->avx && strstr(ins->args, "%xmm") != nullptr) {
            bool supported = false;
            for (size_t j = 0; j < ARRAY_LEN(sse_ops); ++j) supported |= strcmp(ins->op, sse_ops[j]) == 0;
            REQUIRE(supported);
        }
        if (target->arm && strchr(ins->args, '[') != nullptr) {
            if (kind == NARROW_INTERLEAVE) {
                if (strcmp(ins->op, "ldr") == 0 && ins->args[0] == 'q') ++reads;
                else {
                    REQUIRE(strncmp(ins->op, "st2", 3) == 0 &&
                            (strstr(ins->args, ".8h") != nullptr || strcmp(ins->op, "st2.8h") == 0));
                    ++writes;
                }
            } else if (strcmp(ins->op, "ldr") == 0 || strncmp(ins->op, "ld2", 3) == 0) ++reads;
            else if (strcmp(ins->op, "str") == 0) ++writes;
            else REQUIRE(false);
        } else if (!target->arm && strchr(ins->args, '(') != nullptr) {
            REQUIRE(strstr(ins->args, target->avx ? "%ymm" : "%xmm") != nullptr);
            if (kind == NARROW_INTERLEAVE)
                REQUIRE(strcmp(ins->op, target->avx ? "vmovdqu" : "movdqu") == 0);
            if (ins->args[0] == '%') ++writes;
            else ++reads;
        }
        REQUIRE(ins->size <= sizeof body->bytes - body->size);
        memcpy(body->bytes + body->size, ins->bytes, ins->size);
        body->size += ins->size;
    }
    REQUIRE(reads == loads[kind] + (kind == NARROW_MONO && target->avx) &&
            writes == stores[kind] - (kind == NARROW_INTERLEAVE && target->arm));
    size_t first = loop.first, end = loop.branch;
    if (kind == NARROW_MONO) {
        REQUIRE(has_op(fn, first, end, target->arm ? "sshll" : target->avx ? "vpmovsxwd" : "punpcklwd"));
        REQUIRE(target->avx || has_op(fn, first, end, target->arm ? "sshll2" : "punpckhwd"));
    } else if (kind == NARROW_PACK) {
        REQUIRE(has_op(fn, first, end, target->arm ? "fcvtzs" : target->avx ? "vcvttps2dq" : "cvttps2dq"));
        REQUIRE(!target->arm || has_op(fn, first, end, "sqxtn2"));
        REQUIRE(!target->avx || has_op(fn, first, end, "vpermq"));
    } else if (kind == NARROW_PEAK) {
        REQUIRE(has_op(fn, first, end, target->arm ? "umax" : target->avx ? "vpmaxsd" : "pcmpgtd"));
    } else if (kind == NARROW_INTERLEAVE && !target->arm) {
        REQUIRE(has_op(fn, first, end, target->avx ? "vpunpcklwd" : "punpcklwd"));
        REQUIRE(has_op(fn, first, end, target->avx ? "vpunpckhwd" : "punpckhwd"));
        if (target->avx) {
            unsigned low = 0, high = 0;
            for (size_t i = first; i < end; ++i) {
                const Insn *ins = &fn.items[i];
                if (strcmp(ins->op, "vperm2i128") != 0) continue;
                unsigned imm = (unsigned)strtoul(ins->args + 1, nullptr, 0);
                low += imm == 0x20;
                high += imm == 0x31;
            }
            REQUIRE(low == 1 && high == 1);
        }
    }
    if (target->avx) {
        bool clean = false;
        for (size_t i = end + 1; i < fn.count; ++i) {
            const Insn *ins = &fn.items[i];
            if (narrow_branch(ins->op)) break;
            if (strcmp(ins->op, "vzeroupper") == 0) clean = true;
            else if (strstr(ins->args, "%ymm") != nullptr) clean = false;
        }
        REQUIRE(clean);
    }
    printf("PASS [%s audit] %s %s, %zu instructions, %u loads, %u stores\n",
           kind == NARROW_INTERLEAVE ? "M16a" : "M15c", target->name, names[kind],
           loop.branch - loop.first + 1, reads, writes);
}

void check_narrow_wav(void) {
    FILE *log = fopen(FP_WORK "/m16a-disassembly.txt", "wb");
    REQUIRE(log != nullptr);
    NarrowBody code[4][NARROW_COUNT] = {};
    for (size_t t = 0; t < ARRAY_LEN(targets); ++t) {
        const NativeTarget *target = &targets[t];
        char image[FP_PATH_SIZE];
        snprintf(image, sizeof image, FP_WORK "/m16a-%s", target->name);
        const char *args[13] = { compiler, "build", "--backend=native", target->target };
        size_t n = 4;
        if (target->cpu != nullptr) args[n++] = target->cpu;
        args[n++] = "-o";
        args[n++] = image;
        args[n++] = t == 3 ? "tests/m14c/macho-entry.sc" : "tools/sc_wav/main.sc";
        if (t != 3) args[n++] = "tools/sc_wav/riff.sc";
        args[n] = "tools/sc_wav/dsp.sc";
        free(command_output(args).data);
        Instructions fn = disassemble(image, target->arm);
        for (size_t end = 0; end < fn.count; ++end) {
            const Insn *branch = &fn.items[end];
            if (strcmp(branch->op, target->arm ? "b.lo" : "jb") != 0) continue;
            uint64_t head = strtoull(branch->args, nullptr, 0);
            if (head >= branch->pc || head < fn.items[0].pc) continue;
            size_t first = pc_index(fn, head);
            if (fn.items[first].pc != head) continue;
            NarrowKind kind;
            if (has_op(fn, first, end, target->arm ? "sqxtn" : target->avx ? "vpackssdw" : "packssdw")) {
                kind = NARROW_PACK;
            } else if (target->arm ? narrow_vector_op(fn, first, end, "abs") :
                       has_op(fn, first, end, target->avx ? "vpabsd" : "pcmpgtd")) {
                kind = NARROW_PEAK;
            } else if (target->arm ? narrow_vector_op(fn, first, end, "scvtf") :
                       has_op(fn, first, end, target->avx ? "vcvtdq2ps" : "cvtdq2ps")) {
                kind = has_op(fn, first, end, target->arm ? "ld2" : target->avx ? "vpslld" : "pslld")
                     ? NARROW_STEREO : NARROW_MONO;
            } else if (target->arm ? narrow_vector_op(fn, first, end, "st2") || has_op(fn, first, end, "st2") :
                       has_op(fn, first, end, target->avx ? "vperm2i128" : "punpckhwd")) {
                kind = NARROW_INTERLEAVE;
            } else if (narrow_serialization_loop(fn, first, end, target)) {
                kind = NARROW_SERIALIZE;
            } else {
                continue;
            }
            check_narrow_body(fn, (Loop){ first, end }, kind, target, log, &code[t][kind]);
        }
        for (size_t k = 0; k < NARROW_COUNT; ++k) REQUIRE(code[t][k].size != 0);
        free(fn.items);
        if (t < 3) {
            check_narrow_byte_order(target, false);
            check_narrow_byte_order(target, true);
        }
    }
    for (size_t k = 0; k < NARROW_COUNT; ++k) {
        REQUIRE(code[2][k].size == code[3][k].size);
        REQUIRE(memcmp(code[2][k].bytes, code[3][k].bytes, code[2][k].size) == 0);
    }
    REQUIRE(fclose(log) == 0);
    puts("PASS [M16a audit] 24 narrow vector bodies, 6 byte-identical ELF/Mach-O pairs");
}

void check_integer_baseline(const char *baseline) {
    static const char *const sources[][6] = {
        { "build/bench/safec.sc", nullptr }, { "tests/m10b/bench.sc", nullptr },
        { "tools/sc_inspect/report.sc", "tools/sc_inspect/elf64.sc", "tools/sc_inspect/pe32plus.sc",
          "tools/sc_inspect/macho64.sc", "tools/sc_inspect/main.sc", nullptr },
    };
    static const char *const names[] = { "slice", "multi-slice", "sc_inspect" };
    const char *const versions[] = { baseline, compiler, compiler };
    for (size_t t = 0; t < 3; ++t) {
        for (size_t i = 0; i < ARRAY_LEN(sources); ++i) {
            for (size_t debug = 0; debug < 2; ++debug) {
                char images[3][FP_PATH_SIZE];
                for (size_t v = 0; v < ARRAY_LEN(versions); ++v) {
                    snprintf(images[v], sizeof images[v], FP_WORK "/%s-%s%s-%zu", targets[t].name,
                             names[i], debug ? "-g" : "", v);
                    const char *args[16] = { versions[v], "build", "--backend=native", targets[t].target };
                    size_t n = 4;
                    if (targets[t].cpu != nullptr) args[n++] = targets[t].cpu;
                    if (debug) args[n++] = "-g";
                    if (v == 2) args[n++] = FP_OPT_IN;
                    args[n++] = "-o";
                    args[n++] = images[v];
                    for (size_t s = 0; sources[i][s] != nullptr; ++s) args[n++] = sources[i][s];
                    free(command_output(args).data);
                }
                compare_sections(images[0], images[1]);
                compare_sections(images[0], images[2]);
                printf("PASS %s %s%s .text/.eh_frame, default and opt-in\n", targets[t].name,
                       names[i], debug ? " -g" : "");
            }
        }
    }
    puts("PASS [M13c] 18/18 integer pair comparisons against the supplied baseline compiler");
}
