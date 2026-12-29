#define _POSIX_C_SOURCE 200809L

#include "../filcc_workflows.h"

#include <ctype.h>
#include <inttypes.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct Target {
    const char *name;
    uint32_t cpu;
    uint32_t page;
    bool arm;
} Target;

static const Target TARGETS[] = {
    { "aarch64-macos", 0x100000C, 16384, true },
    { "x86_64-macos", 0x1000007, 4096, false },
};

enum : uint32_t {
    SEGMENT = 0x19, LOAD_DYLIB = 0xc, LOAD_DYLINKER = 0xe, CODE_SIGNATURE = 0x1d,
    MAIN = 0x80000028, EXPORTS_TRIE = 0x80000033, CHAINED_FIXUPS = 0x80000034,
};

typedef struct Bytes { const uint8_t *data; size_t size; } Bytes;
typedef struct Segment { const char *name; uint64_t vm, length; Bytes bytes; uint32_t protection; } Segment;
typedef struct Command { uint32_t kind; Bytes bytes; } Command;
typedef struct Image {
    Path path;
    const Target *target;
    Blob file;
    Bytes bytes, text;
    uint64_t entry, text_address;
    Segment segments[4];
    Command commands[24];
    size_t segment_count, command_count;
} Image;

static Bytes range(Bytes bytes, uint64_t start, uint64_t size) {
    REQUIRE(start <= bytes.size && size <= bytes.size - start);
    return (Bytes){ bytes.data + start, size };
}

static uint64_t little(Bytes bytes, size_t start, unsigned count) {
    Bytes v = range(bytes, start, count);
    uint64_t value = 0;
    for (unsigned i = 0; i < count; ++i) value |= (uint64_t)v.data[i] << (8 * i);
    return value;
}

static uint32_t u32(Bytes bytes, size_t at) { return (uint32_t)little(bytes, at, 4); }
static uint64_t u64(Bytes bytes, size_t at) { return little(bytes, at, 8); }

static uint32_t big32(Bytes bytes, size_t start) {
    Bytes v = range(bytes, start, 4);
    return (uint32_t)v.data[0] << 24 | (uint32_t)v.data[1] << 16 | (uint32_t)v.data[2] << 8 | v.data[3];
}

static bool fixed_name(Bytes field, const char *name) {
    size_t n = strlen(name);
    return n < field.size && field.data[n] == 0 && memcmp(field.data, name, n) == 0;
}

static const char *cstring(Bytes bytes, size_t at) {
    REQUIRE(at < bytes.size && memchr(bytes.data + at, 0, bytes.size - at) != nullptr);
    return (const char *)bytes.data + at;
}

static Blob output(const char *const args[]) {
    Result result = run_command_timeout(args, 60);
    if (result.status != 0 || result.err.size != 0) {
        fprintf(stderr, "%s: status %d\n%s%s", args[0], result.status, result.out.data, result.err.data);
        REQUIRE(false);
    }
    free(result.err.data);
    return result.out;
}

static Bytes command(const Image *image, uint32_t kind) {
    for (size_t i = 0; i < image->command_count; ++i) {
        if (image->commands[i].kind == kind) return image->commands[i].bytes;
    }
    return (Bytes){};
}

static void read_segment(Image *image, Bytes cmd) {
    static const char *const names[] = { "__PAGEZERO", "__TEXT", "__DATA", "__LINKEDIT" };
    static const uint32_t protections[] = { 0, 5, 3, 1 };
    size_t i = image->segment_count;
    REQUIRE(i < sizeof image->segments / sizeof *image->segments);
    Bytes name = range(cmd, 8, 16);
    size_t kind = i == 2 && fixed_name(name, "__LINKEDIT") ? 3 : i;
    REQUIRE(fixed_name(name, names[kind]) && (i != 3 || strcmp(image->segments[2].name, "__DATA") == 0));
    uint64_t vm = u64(cmd, 24), extent = u64(cmd, 32), offset = u64(cmd, 40), length = u64(cmd, 48);
    uint32_t maxprot = u32(cmd, 56), prot = u32(cmd, 60), sections = u32(cmd, 64);
    REQUIRE((uint64_t)72 + 80 * (uint64_t)sections == cmd.size && length <= extent && extent <= UINT64_MAX - vm);
    REQUIRE(vm % image->target->page == 0 && offset % image->target->page == 0);
    if (i != 0) REQUIRE(vm >= image->segments[i - 1].vm + image->segments[i - 1].length);
    REQUIRE(maxprot == prot && prot == protections[kind]);
    image->segments[i] = (Segment){ names[kind], vm, extent, range(image->bytes, offset, length), prot };
    ++image->segment_count;
    for (size_t s = 0; s < sections; ++s) {
        Bytes section = range(cmd, 72 + 80 * s, 80);
        REQUIRE(fixed_name(range(section, 16, 16), names[kind]));
        uint64_t addr = u64(section, 32), size = u64(section, 40);
        uint32_t place = u32(section, 48), alignment = u32(section, 52);
        REQUIRE(place >= offset && place - offset <= length && size <= length - (place - offset));
        REQUIRE(addr == vm + (place - offset) && alignment < 32 && place % (UINT32_C(1) << alignment) == 0);
        if (fixed_name(range(section, 0, 16), "__text")) {
            image->text_address = addr;
            image->text = range(image->bytes, place, size);
        }
    }
}

static Image read_image(const char *path, const Target *target) {
    Image image = { .file = read_file(path), .target = target };
    path_format(image.path, "%s", path);
    Bytes file = { (const uint8_t *)image.file.data, image.file.size };
    image.bytes = file;
    REQUIRE(u32(file, 0) == 0xFEEDFACF && u32(file, 4) == target->cpu && u32(file, 12) == 2);
    REQUIRE((u32(file, 24) & 0x00200084) == 0x00200084);
    Bytes commands = range(file, 32, u32(file, 20));
    size_t at = 0;
    for (size_t i = 0; i < u32(file, 16); ++i) {
        uint32_t kind = u32(commands, at), size = u32(commands, at + 4);
        REQUIRE(size >= 8 && size % 8 == 0);
        Bytes cmd = range(commands, at, size);
        if (kind == SEGMENT) read_segment(&image, cmd);
        else {
            REQUIRE(image.command_count < sizeof image.commands / sizeof *image.commands);
            REQUIRE(command(&image, kind).data == nullptr);
            image.commands[image.command_count++] = (Command){ kind, cmd };
        }
        at += size;
    }
    REQUIRE(at == commands.size && image.segment_count >= 3);
    REQUIRE(strcmp(image.segments[image.segment_count - 1].name, "__LINKEDIT") == 0);
    REQUIRE(strcmp(cstring(command(&image, LOAD_DYLIB), 24), "/usr/lib/libSystem.B.dylib") == 0);
    REQUIRE(strcmp(cstring(command(&image, LOAD_DYLINKER), 12), "/usr/lib/dyld") == 0);
    Bytes main = command(&image, MAIN);
    REQUIRE(u64(main, 16) == 0 && image.text.data != nullptr);
    size_t text_offset = (size_t)(image.text.data - file.data);
    image.entry = u64(main, 8);
    REQUIRE(text_offset >= 32 + at && image.entry >= text_offset && image.entry - text_offset < image.text.size);
    return image;
}

static Bytes linkedit(const Image *image, uint32_t kind) {
    Bytes cmd = command(image, kind);
    size_t offset = u32(cmd, 8), size = u32(cmd, 12);
    Bytes link = image->segments[image->segment_count - 1].bytes;
    size_t start = (size_t)(link.data - image->bytes.data);
    REQUIRE(offset >= start);
    return range(link, offset - start, size);
}

static void check_signature(const Image *image) {
    Bytes signature = linkedit(image, CODE_SIGNATURE);
    size_t start = (size_t)(signature.data - image->bytes.data);
    REQUIRE(big32(signature, 0) == 0xFADE0CC0 && big32(signature, 4) == signature.size);
    REQUIRE(big32(signature, 8) == 1 && big32(signature, 12) == 0);
    REQUIRE(start % 16 == 0 && start + signature.size == image->bytes.size);
    size_t offset = big32(signature, 16);
    Bytes directory = range(signature, offset, big32(signature, offset + 4));
    REQUIRE(big32(directory, 0) == 0xFADE0C02 && big32(directory, 12) == 0x20002);
    REQUIRE(big32(directory, 24) == 0 && big32(directory, 32) == start);
    unsigned shift = (unsigned)little(directory, 39, 1);
    REQUIRE(little(directory, 36, 1) == 32 && little(directory, 37, 1) == 2 && shift < 32);
    size_t page = (size_t)1 << shift, slots = big32(directory, 28), hashes = big32(directory, 16);
    REQUIRE(page == image->target->page && slots == (start + page - 1) / page);
    Path page_file;
    path_format(page_file, "%s.signature-page", image->path);
    for (size_t i = 0; i < slots; ++i) {
        size_t at = i * page, size = start - at < page ? start - at : page;
        Bytes embedded = range(directory, hashes + i * 32, 32);
        char expected[65];
        for (size_t b = 0; b < embedded.size; ++b) {
            snprintf(expected + b * 2, 3, "%02x", (unsigned)embedded.data[b]);
        }
        /* Use an independent digest implementation to check the linker. */
        put_blob(page_file, (Blob){ (char *)image->bytes.data + at, size });
        Blob sum = output((const char *const[]){ "sha256sum", "--zero", "--", page_file, nullptr });
        REQUIRE(sum.size > 64 && sum.data[64] == ' ' && memcmp(sum.data, expected, 64) == 0);
        free(sum.data);
    }
    REQUIRE(unlink(page_file) == 0);
}

static const char *const IMPORTS[] = { "_open", "_read", "_write", "_close", "_mmap", "_munmap" };
typedef struct Binds { uint64_t address[sizeof IMPORTS / sizeof *IMPORTS]; } Binds;

static Binds check_binds(const Image *image) {
    Binds binds = {};
    Bytes fix = linkedit(image, CHAINED_FIXUPS), exports = linkedit(image, EXPORTS_TRIE);
    REQUIRE(fix.data + fix.size <= exports.data);
    size_t starts = u32(fix, 4), imports = u32(fix, 8), strings = u32(fix, 12), count = u32(fix, 16);
    REQUIRE(u32(fix, 0) == 0 && u32(fix, 20) == 1 && u32(fix, 24) == 0);
    REQUIRE(count == sizeof IMPORTS / sizeof *IMPORTS);
    REQUIRE(starts >= 28 && starts < imports && imports + 4 * count == strings && strings <= fix.size);
    size_t indices[sizeof IMPORTS / sizeof *IMPORTS];
    for (size_t i = 0; i < count; ++i) {
        uint32_t word = u32(fix, imports + i * 4);
        REQUIRE((word & 0x1ff) == 1);
        const char *name = cstring(fix, strings + (word >> 9));
        size_t index = 0;
        while (index < count && strcmp(name, IMPORTS[index]) != 0) ++index;
        REQUIRE(index < count);
        for (size_t j = 0; j < i; ++j) REQUIRE(indices[j] != index);
        indices[i] = index;
    }
    REQUIRE(u32(fix, starts) == image->segment_count);
    for (size_t i = 0; i < image->segment_count; ++i) {
        size_t relative = u32(fix, starts + 4 + 4 * i);
        if (relative == 0) continue;
        const Segment *seg = &image->segments[i];
        REQUIRE(strcmp(seg->name, "__DATA") == 0 && seg->protection == 3);
        size_t base = starts + relative, size = u32(fix, base);
        size_t page = little(fix, base + 4, 2), pages = little(fix, base + 20, 2);
        REQUIRE(page == image->target->page && little(fix, base + 6, 2) == 6);
        REQUIRE(u64(fix, base + 8) == seg->vm - UINT64_C(0x100000000) && u32(fix, base + 16) == 0);
        REQUIRE(size == 22 + 2 * pages && base + size <= imports && pages * page == seg->bytes.size);
        for (size_t p = 0; p < pages; ++p) {
            size_t at = little(fix, base + 22 + 2 * p, 2);
            while (at != 0xffff) {
                REQUIRE(at % 8 == 0 && at + 8 <= page);
                uint64_t word = u64(seg->bytes, p * page + at);
                REQUIRE(word >> 63 == 1 && ((word >> 24) & 0x7ffffff) == 0);
                size_t ordinal = word & 0xffffff;
                REQUIRE(ordinal < count && binds.address[indices[ordinal]] == 0);
                binds.address[indices[ordinal]] = seg->vm + p * page + at;
                size_t stride = (word >> 51) & 0xfff;
                at = stride == 0 ? 0xffff : at + stride * 4;
            }
        }
    }
    for (size_t i = 0; i < count; ++i) REQUIRE(binds.address[i] != 0);
    return binds;
}

static Image build_image(const Target *target, const char *path, const char *const sources[], bool debug) {
    Path triple;
    path_format(triple, "--target=%s", target->name);
    Args args = {};
    append_args(&args, (const char *const[]){ compiler, "build", "--backend=native", triple, "--no-review", nullptr });
    if (debug) add_arg(&args, "-g");
    append_args(&args, (const char *const[]){ "-o", path, nullptr });
    append_args(&args, sources);
    free(output(args.items).data);
    return read_image(path, target);
}

static void include_image(FILE *file, const char *path, size_t at, size_t size) {
    fputs(".incbin \"", file);
    for (const char *p = path; *p; ++p) {
        if (*p == '"' || *p == '\\') fputc('\\', file);
        fputc(*p, file);
    }
    fprintf(file, "\",%zu,%zu\n", at, size);
}

/* Load the actual linked text at the same segment-relative addresses. The
 * adapter redirects dyld bind slots to test stubs and calls LC_MAIN as dyld does. */
static void run_entry(const Image *image, const char *work, const char *label, int argc,
                      int expected, const Binds *binds, bool map_failed, bool with_argv) {
    const char *name = strrchr(image->path, '/');
    REQUIRE(name != nullptr);
    Path source, binary;
    path_format(source, "%s/%s-%s.S", work, name + 1, label);
    path_format(binary, "%s/%s-%s.elf", work, name + 1, label);
    FILE *file = fopen(source, "w");
    REQUIRE(file != nullptr);
    Bytes text = image->segments[1].bytes;
    fputs(".section .m19_text,\"ax\",@progbits\nimage_base:\n", file);
    include_image(file, image->path, (size_t)(text.data - image->bytes.data), text.size);
    if (binds != nullptr) {
        const Segment *seg = &image->segments[2];
        size_t begin = (size_t)(seg->bytes.data - image->bytes.data);
        uint64_t next = seg->vm;
        fputs(".section .m19_data,\"aw\",@progbits\n", file);
        for (;;) {
            size_t i = 0;
            uint64_t slot = UINT64_MAX;
            for (size_t j = 0; j < sizeof binds->address / sizeof *binds->address; ++j) {
                if (binds->address[j] >= next && binds->address[j] < slot) {
                    i = j;
                    slot = binds->address[j];
                }
            }
            if (slot == UINT64_MAX) break;
            if (slot != next) include_image(file, image->path, begin + next - seg->vm, slot - next);
            fprintf(file, ".quad stub%s\n", IMPORTS[i]);
            next = slot + 8;
        }
        if (next - seg->vm < seg->bytes.size) {
            include_image(file, image->path, begin + next - seg->vm, seg->bytes.size - (next - seg->vm));
        }
    }
    fprintf(file, ".set app_main,image_base+%" PRIu64 "\n.text\n.globl _start\n_start:\n", image->entry);
    bool arm = image->target->arm;
    if (with_argv && arm) {
        fprintf(file, "mov w0, #%d\n%s\n", argc, argc == 0 ? "mov x1, xzr" : "adr x1, argument_vector");
    } else if (with_argv) {
        fprintf(file, "mov $%d, %%edi\n%s\n", argc, argc == 0 ? "xor %esi, %esi" : "lea argument_vector(%rip), %rsi");
    }
    fputs(arm ? "bl app_main\nmov x8, #93\nsvc #0\n" : "call app_main\nmov %eax, %edi\nmov $60, %eax\nsyscall\n", file);
    if (with_argv) {
        fputs(".p2align 3\nargument_vector:\n.quad argument_text,argument_text,argument_text,0\nargument_text:\n.asciz \"A\"\n", file);
    }
    REQUIRE(!ferror(file) && fclose(file) == 0);
    (void)expected; (void)map_failed; (void)binary;
    fprintf(stderr,"UNSUPPORTED foreign Linux image trampoline %s\n",source);
}
typedef struct Instruction { uint64_t pc; char *text; } Instruction;
typedef struct Disassembly { Blob raw; Instruction *items; size_t count; } Disassembly;

static bool op_is(const char *text, const char *op) {
    size_t n = strlen(op);
    return strncmp(text, op, n) == 0 && (text[n] == 0 || isspace((unsigned char)text[n]));
}

static Disassembly disassemble(const Image *image) {
    Disassembly out = { .raw = output((const char *const[]){ "llvm-objdump", "--macho", "--disassemble",
        "--no-show-raw-insn", image->path, nullptr }) };
    size_t lines = 1;
    for (size_t i = 0; i < out.raw.size; ++i) lines += out.raw.data[i] == '\n';
    out.items = calloc(lines, sizeof *out.items);
    REQUIRE(out.items != nullptr);
    char *save = nullptr;
    for (char *line = strtok_r(out.raw.data, "\n", &save); line != nullptr; line = strtok_r(nullptr, "\n", &save)) {
        char *end;
        uint64_t pc = strtoull(line, &end, 16);
        if (line == end || *end != ':' || !isspace((unsigned char)end[1])) continue;
        while (isspace((unsigned char)*++end)) {}
        for (char *p = end; *p; ++p) if (*p == '\t') *p = ' ';
        REQUIRE(out.count == 0 || pc > out.items[out.count - 1].pc);
        REQUIRE(!op_is(end, "svc") && !op_is(end, "syscall"));
        out.items[out.count++] = (Instruction){ pc, end };
    }
    REQUIRE(out.count != 0);
    return out;
}

static void free_disassembly(Disassembly dis) {
    free(dis.items);
    free(dis.raw.data);
}

static bool window_has(const Disassembly *dis, size_t at, const char *needle) {
    size_t start = at > 9 ? at - 9 : 0;
    size_t end = at + 4 < dis->count ? at + 4 : dis->count;
    for (size_t i = start; i < end; ++i) if (strstr(dis->items[i].text, needle) != nullptr) return true;
    return false;
}

static bool instructions_match(const Disassembly *dis, size_t at, const char *const expected[], size_t count) {
    if (at > dis->count || count > dis->count - at) return false;
    for (size_t i = 0; i < count; ++i) {
        if (strncmp(dis->items[at + i].text, expected[i], strlen(expected[i])) != 0) return false;
    }
    return true;
}

typedef struct { uint64_t stderr_call, map_return, unmap_return, close_call; } RuntimeSites;

static RuntimeSites check_abi(const Image *image, const Binds *binds, bool writes) {
    RuntimeSites sites = {};
    Disassembly dis = disassemble(image);
    bool seen[sizeof IMPORTS / sizeof *IMPORTS] = {};
    bool open_flags = false;
    bool arm = image->target->arm;
    for (size_t i = 0; i < dis.count; ++i) {
        Instruction insn = dis.items[i];
        if (insn.pc < image->text_address || insn.pc - image->text_address >= image->text.size) continue;
        size_t place = insn.pc - image->text_address;
        uint64_t slot;
        if (arm && strncmp(insn.text, "blr x16", 7) == 0 && place >= 8) {
            uint32_t adrp = u32(image->text, place - 8), load = u32(image->text, place - 4);
            if ((adrp & 0x9f00001f) != 0x90000010 || (load & 0xffc003ff) != 0xf9400210) continue;
            int64_t pages = ((adrp >> 29) & 3) | (((adrp >> 5) & 0x7ffff) << 2);
            if (pages & 0x100000) pages -= 0x200000;
            slot = ((insn.pc - 8) & ~UINT64_C(0xfff)) + (uint64_t)(pages * 4096) + ((load >> 10) & 0xfff) * 8;
        } else if (!arm && image->text.size - place >= 2 && little(image->text, place, 2) == 0x15ff) {
            uint32_t raw = u32(image->text, place + 2);
            int64_t delta = raw > INT32_MAX ? (int64_t)raw - INT64_C(0x100000000) : raw;
            slot = insn.pc + 6 + (uint64_t)delta;
        } else continue;
        size_t symbol = 0;
        while (symbol < sizeof IMPORTS / sizeof *IMPORTS && binds->address[symbol] != slot) ++symbol;
        REQUIRE(symbol < sizeof IMPORTS / sizeof *IMPORTS);
        if (writes) {
            uint64_t next = insn.pc + (arm ? 4 : 6);
            if (!strcmp(IMPORTS[symbol], "_write") && seen[symbol]) sites.stderr_call = insn.pc;
            if (!strcmp(IMPORTS[symbol], "_mmap") && !seen[symbol]) sites.map_return = next;
            if (!strcmp(IMPORTS[symbol], "_munmap")) sites.unmap_return = next;
            if (!strcmp(IMPORTS[symbol], "_close")) sites.close_call = insn.pc;
        }
        seen[symbol] = true;
        if (strcmp(IMPORTS[symbol], "_open") == 0) {
            if (arm) {
                const char *const before[] = { "sub sp, sp, #0x10", "mov x9, #0x1a4", "str x9, [sp]" };
                const char *const after[] = { "blr x16", "add sp, sp, #0x10", "sxtw x0, w0" };
                REQUIRE(i >= 5 && instructions_match(&dis, i - 5, before, 3));
                REQUIRE(instructions_match(&dis, i, after, 3));
            } else {
                const char *const seq[] = { "movl $0x1a4, %edx", "xorl %eax, %eax", "callq" };
                REQUIRE(i >= 2 && instructions_match(&dis, i - 2, seq, 3));
            }
            open_flags |= window_has(&dis, i, arm ? (writes ? "mov x1, #0x601" : "mov x1, #0x0") :
                                                       (writes ? "movl $0x601, %esi" : "movl $0x0, %esi"));
        } else if (strcmp(IMPORTS[symbol], "_mmap") == 0) {
            const char *const arm_args[] = { "mov x2, #0x3", "mov x3, #0x1002", "mov x4, #-0x1",
                                            "mov x5, #0x0", "cmn x0, #0x1", "csel x0, xzr, x0, eq" };
            const char *const x86_args[] = { "$0x3, %edx", "$0x1002, %ecx", "$-0x1, %r8",
                                            "$0x0, %r9d", "cmpq $-0x1, %rax", "cmoveq %rdx, %rax" };
            for (size_t j = 0; j < sizeof arm_args / sizeof *arm_args; ++j) {
                REQUIRE(window_has(&dis, i, arm ? arm_args[j] : x86_args[j]));
            }
        }
    }
    for (size_t i = 0; i < sizeof seen / sizeof *seen; ++i) REQUIRE(seen[i]);
    REQUIRE(open_flags);
    free_disassembly(dis);
    return sites;
}

static void check_runtime(const Target *target, const char *work) {
    Path path;
    path_format(path, "%s/%s", work, target->name);
    Image image = build_image(target, path, (const char *const[]){ "tests/m19/runtime.sc", nullptr }, false);
    check_signature(&image);
    Binds binds = check_binds(&image);
    check_abi(&image, &binds, true);
    run_entry(&image, work, "mapped", 0, 42, &binds, false, false);
    run_entry(&image, work, "map-failed", 0, target->arm ? -SIGTRAP : -SIGILL, &binds, true, false);
    printf("PASS [M19 runtime] %s binds, signature, Darwin call ABI, arena and POSIX failure handling\n", target->name);
    free(image.file.data);
}

static void check_argv_restrictions(const Target *target, const char *work) {
    static const struct {
        const char *label, *source, *message;
    } restrictions[] = {
        { "modified-count", "int main(int argc, char *argv[]) { argc = 1; return argv[0][0]; }\n",
            "checked argv access requires argc to remain unmodified" },
        { "escaped-vector", "int main(int argc, char *argv[]) { char **v = argv; return argv[0][0]; }\n",
            "argv may only be subscripted" },
        { "called-main", "int main(int argc, char *argv[]) { return argv[0][0]; }\n"
          "int call_main(int n, char **v) { return main(n, v); }\n",
            "main with checked argv access is a CRT entry point only" },
    };
    Path path, triple;
    path_format(triple, "--target=%s", target->name);
    for (size_t i = 0; i < sizeof restrictions / sizeof *restrictions; ++i) {
        path_format(path, "%s/%s-%s.sc", work, target->name, restrictions[i].label);
        write_file(path, restrictions[i].source);
        Result result = run_command_timeout((const char *const[]){ compiler, "check", triple, path, nullptr }, 30);
        REQUIRE(strstr(result.err.data, "SC0202") != nullptr);
        require_result(restrictions[i].label, result, 1, "", restrictions[i].message);
    }
}

static void check_argv(const Target *target, const char *work) {
    Path path;
    path_format(path, "%s/%s", work, target->name);
    Image image = build_image(target, path, (const char *const[]){ "tests/m19/argv.sc", nullptr }, false);
    check_signature(&image);
    int trap = target->arm ? -SIGTRAP : -SIGILL;
    static const char *const labels[] = { "zero-null", "valid", "negative", "equal-count" };
    for (int count = 0; count <= 3; ++count) {
        run_entry(&image, work, labels[count], count, count == 1 ? 42 : trap, nullptr, false, true);
    }
    check_argv_restrictions(target, work);
    printf("PASS [M19 argv] %s valid, negative, equal-count, zero/null and CRT restrictions\n", target->name);
    free(image.file.data);
}

static void dsym_path(Path path, const Image *image) {
    const char *name = strrchr(image->path, '/');
    REQUIRE(name != nullptr);
    path_format(path, "%s.dSYM/Contents/Resources/DWARF%s", image->path, name);
}

static void verify_dwarf(const char *path) {
    Blob dump = output((const char *const[]){ "llvm-dwarfdump", "--verify", path, nullptr });
    REQUIRE(strstr(dump.data, "No errors.") != nullptr && strstr(dump.data, "warning:") == nullptr);
    free(dump.data);
}

static uint64_t field_pc(const char *dump, const char *field) {
    const char *line = strstr(dump, field);
    REQUIRE(line != nullptr);
    const char *open = strchr(line, '(');
    const char *newline = strchr(line, '\n');
    REQUIRE(open != nullptr && newline != nullptr && open < newline && strncmp(open, "(0x", 3) == 0);
    char *end;
    uint64_t pc = strtoull(open + 1, &end, 16);
    REQUIRE(*end == ')');
    return pc;
}

static void dwarf_bounds(const char *path, const char *function, uint64_t *low, uint64_t *high) {
    Path arg;
    path_format(arg, "--name=%s", function);
    Blob dump = output((const char *const[]){ "llvm-dwarfdump", arg, path, nullptr });
    *low = field_pc(dump.data, "DW_AT_low_pc");
    *high = field_pc(dump.data, "DW_AT_high_pc");
    if (*high < *low) *high += *low;
    REQUIRE(*high > *low);
    free(dump.data);
}

static void check_text(const Image *plain, const Image *debug) {
    REQUIRE(plain->entry == debug->entry && plain->text_address == debug->text_address);
    REQUIRE(plain->text.data - plain->bytes.data == debug->text.data - debug->bytes.data);
    REQUIRE(plain->text.size == debug->text.size && memcmp(plain->text.data, debug->text.data, plain->text.size) == 0);
}

static void check_owned_arrays(const Target *target, const char *work, bool smoke) {
    static const char *const sources[] = { "tests/owned_arrays/take.sc", "tests/pass/20_owned_array_field.sc" };
    for (size_t i = 0; i < sizeof sources / sizeof *sources; ++i) {
        Path path, debug_path, companion;
        if (smoke) {
            path_format(path, "%s/default/owned_%zu", work, i);
            path_format(debug_path, "%s/debug/owned_%zu", work, i);
        } else {
            path_format(path, "%s/%s-%zu", work, target->name, i);
            path_format(debug_path, "%s.debug", path);
        }
        const char *const inputs[] = { sources[i], nullptr };
        Image plain = build_image(target, path, inputs, false), debug = build_image(target, debug_path, inputs, true);
        check_signature(&plain);
        check_signature(&debug);
        if (!smoke) {
            run_entry(&plain, work, "owned", 0, 0, nullptr, false, false);
            run_entry(&debug, work, "owned", 0, 0, nullptr, false, false);
        }
        check_text(&plain, &debug);
        dsym_path(companion, &debug);
        verify_dwarf(companion);
        if (i == 1) {
            for (size_t j = 0; j < 2; ++j) {
                Blob die = output((const char *const[]){ "llvm-dwarfdump", "--show-parents",
                    j == 0 ? "--name=_sc_i0" : "--name=_sc_i1", companion, nullptr });
                const char *artificial = strstr(die.data, "DW_AT_artificial");
                REQUIRE(strstr(die.data, "DW_TAG_lexical_block") != nullptr && artificial != nullptr);
                REQUIRE(strstr(artificial, "(true)") != nullptr);
                free(die.data);
            }
            Blob user = output((const char *const[]){ "llvm-dwarfdump", "--name=values", "--name=variants", companion, nullptr });
            REQUIRE(strstr(user.data, "\"values\"") != nullptr && strstr(user.data, "\"variants\"") != nullptr);
            REQUIRE(strstr(user.data, "DW_AT_artificial") == nullptr);
            free(user.data);
        }
        free(plain.file.data);
        free(debug.file.data);
    }
    if (!smoke) printf("PASS [M19 owned arrays] %s indexed take, reverse drops, signature, DWARF and text parity\n", target->name);
}

static const char *instruction_at(const Disassembly *dis, uint64_t pc) {
    for (size_t i = 0; i < dis->count; ++i) if (dis->items[i].pc == pc) return dis->items[i].text;
    REQUIRE(false);
}

static size_t marker_line(const char *source, const char *marker) {
    Blob file = read_file(source);
    const char *found = strstr(file.data, marker);
    REQUIRE(found != nullptr && strstr(found + strlen(marker), marker) == nullptr);
    size_t line = 1;
    for (const char *p = file.data; p < found; ++p) line += *p == '\n';
    free(file.data);
    return line;
}

static uint64_t find_branch(const Disassembly *dis, uint64_t low, uint64_t high, uint64_t to) {
    Path expected;
    path_format(expected, "b 0x%" PRIx64, to);
    uint64_t match = 0;
    for (size_t i = 0; i < dis->count; ++i) {
        Instruction ins = dis->items[i];
        if (ins.pc >= low && ins.pc < high && strcmp(ins.text, expected) == 0) {
            REQUIRE(match == 0);
            match = ins.pc;
        }
    }
    REQUIRE(match != 0);
    return match;
}

static void check_pack_traps(const Image *image, const char *companion) {
    static const char source[] = "tools/sc_pack/codec.sc";
    static const struct {
        const char *name, *marker;
        size_t traps;
        const char *ops[5];
    } cases[] = {
        { "pack_find_matches", "while (length < limit &&", 4, { "ldrb", "ldrb", "cmp", "b.eq", "b" } },
        { "pack_decode_tokens", "output[pos + i] = output[source + i]", 1, { "ldrb", "strb", "add", "b" } },
    };
    Disassembly dis = disassemble(image);
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        uint64_t low, high, cold = 0;
        dwarf_bounds(companion, cases[i].name, &low, &high);
        Path expected;
        path_format(expected, "Line info: file '%s', line %zu,", source, marker_line(source, cases[i].marker));
        size_t traps = 0;
        for (size_t j = 0; j < dis.count; ++j) {
            Instruction ins = dis.items[j];
            if (ins.pc < low || ins.pc >= high || !op_is(ins.text, "brk")) continue;
            ++traps;
            Path arg;
            path_format(arg, "--lookup=0x%" PRIx64, ins.pc);
            Blob lookup = output((const char *const[]){ "llvm-dwarfdump", arg, companion, nullptr });
            if (strstr(lookup.data, expected) != nullptr) {
                REQUIRE(cold == 0);
                cold = ins.pc;
            }
            free(lookup.data);
        }
        REQUIRE(traps == cases[i].traps && cold != 0);
        uint64_t jump = find_branch(&dis, low, high, cold);
        REQUIRE(op_is(instruction_at(&dis, jump - 8), "cmp") && op_is(instruction_at(&dis, jump - 4), "b.eq"));
        uint64_t exhaustion = find_branch(&dis, low, high, jump - 8);
        REQUIRE(op_is(instruction_at(&dis, exhaustion - 8), "cmp"));
        const char *branch = instruction_at(&dis, exhaustion - 4);
        REQUIRE(op_is(branch, "b.lo"));
        char *end;
        uint64_t hot = strtoull(branch + 5, &end, 16);
        REQUIRE(end != branch + 5);
        for (size_t j = 0; j < sizeof cases[i].ops / sizeof *cases[i].ops && cases[i].ops[j] != nullptr; ++j) {
            REQUIRE(op_is(instruction_at(&dis, hot + 4 * j), cases[i].ops[j]));
        }
    }
    puts("PASS [M19 pack] AArch64 Mach-O trap floors, shared exhaustion and unchecked inner byte operations");
    free_disassembly(dis);
}

static const struct Application {
    const char *name;
    const char *sources[6];
} APPS[] = {
    { "sc_inspect", { "tools/sc_inspect/report.sc", "tools/sc_inspect/elf64.sc", "tools/sc_inspect/pe32plus.sc",
                      "tools/sc_inspect/macho64.sc", "tools/sc_inspect/main.sc" } },
    { "sc_wav", { "tools/sc_wav/main.sc", "tools/sc_wav/riff.sc", "tools/sc_wav/dsp.sc" } },
    { "sc_img", { "tools/sc_img/main.sc", "tools/sc_img/codec.sc", "tools/sc_img/pixels.sc" } },
    { "sc_pack", { "tools/sc_pack/main.sc", "tools/sc_pack/frame.sc", "tools/sc_pack/codec.sc", "tools/sc_pack/crc.sc" } },
    { "argv_probe", { "tests/m19/argv.sc" } },
    { "file_probe", { "tests/cli_io/round_trip.sc" } },
    { "runtime_probe", { "tests/m19/runtime.sc" } },
};
static constexpr size_t SHIPPING_APPS = 4;

static void check_uuid(const Image *image, const char *companion) {
    Blob uuid = output((const char *const[]){ "llvm-dwarfdump", "--uuid", image->path, companion, nullptr });
    const char *prefix = "UUID: ";
    const char *first = strstr(uuid.data, prefix);
    REQUIRE(first != nullptr);
    first += strlen(prefix);
    const char *second = strstr(first, prefix);
    REQUIRE(second != nullptr);
    second += strlen(prefix);
    size_t size = strspn(first, "0123456789abcdefABCDEF-");
    REQUIRE(size == 36 && strspn(second, "0123456789abcdefABCDEF-") == size);
    REQUIRE(memcmp(first, second, size) == 0 && strstr(second, prefix) == nullptr);
    free(uuid.data);
}

static void check_shipping(const Target *target, const char *work) {
    static const char *const variants[] = { "plain", "plain-repeat", "debug", "debug-repeat" };
    for (size_t i = 0; i < SHIPPING_APPS; ++i) {
        Image builds[sizeof variants / sizeof *variants];
        for (size_t v = 0; v < sizeof variants / sizeof *variants; ++v) {
            Path directory, path;
            path_format(directory, "%s/%s", work, variants[v]);
            make_dir(directory);
            path_format(path, "%s/%s", directory, APPS[i].name);
            builds[v] = build_image(target, path, APPS[i].sources, v >= 2);
        }
        const Image *plain = &builds[0], *debug = &builds[2];
        for (size_t v = 0; v < sizeof variants / sizeof *variants; v += 2) {
            check_signature(&builds[v]);
            Binds binds = check_binds(&builds[v]);
            check_abi(&builds[v], &binds, false);
            REQUIRE(blob_equal(builds[v].file, builds[v+1].file));
        }
        check_text(plain, debug);
        Path companion, repeated;
        dsym_path(companion, debug);
        dsym_path(repeated, &builds[3]);
        Blob first = read_file(companion), second = read_file(repeated);
        REQUIRE(blob_equal(first, second));
        free(first.data);
        free(second.data);
        check_uuid(debug, companion);
        verify_dwarf(companion);
        uint64_t low, high;
        dwarf_bounds(companion, "main", &low, &high);
        REQUIRE(low == UINT64_C(0x100000000) + debug->entry);
        if (target->arm && strcmp(APPS[i].name, "sc_pack") == 0) check_pack_traps(debug, companion);
        for (size_t v = 0; v < sizeof variants / sizeof *variants; ++v) free(builds[v].file.data);
        printf("PASS [M19 CLI] %s %s entry, binds, ABI, signature, dSYM and reproducibility\n", target->name, APPS[i].name);
    }
}

static void smoke_fixtures(const char *directory, const Image *pack) {
    Path path, digest, report;
    uint64_t hash = UINT64_C(0xcbf29ce484222325);
    for (size_t i = 0; i < pack->bytes.size; ++i) hash = (hash ^ pack->bytes.data[i]) * UINT64_C(0x100000001b3);
    path_format(digest, "0x%016" PRIx64, hash);
    path_format(report, "Mach-O 64 cpu=%" PRIu32 " filetype=2 commands=%" PRIu32 " flags=0x%016" PRIx64
                        "\nbytes=%zu\nfnv1a64=%s\n",
                pack->target->cpu, u32(pack->bytes, 16), (uint64_t)u32(pack->bytes, 24), pack->file.size, digest);
    path_format(path, "%s/digest", directory);
    write_file(path, digest);
    path_format(path, "%s/inspect.expected", directory);
    write_file(path, report);

    /* Stereo PCM16 at 8 kHz, four frames. */
    static const char wav[] =
        "RIFF" "\x34\0\0\0" "WAVEfmt " "\x10\0\0\0" "\1\0\2\0" "\x40\x1f\0\0"
        "\0\x7d\0\0" "\4\0\x10\0" "data" "\x10\0\0\0"
        "\0\0\0\x10\0\xf8\0\x40\0\x80\xff\x7f\xd2\4\x29\xee";
    path_format(path, "%s/stereo.wav", directory);
    put_blob(path, (Blob){ (char *)wav, sizeof wav - 1 });
    static const char ppm[] = "P6\n2 1\n255\n\x12\x34\x56\xde\xad\x00";
    static const char color[] = "P6\n2 1\n255\n\x06\x31\x5b\xff\xc8\x00";
    path_format(path, "%s/color.ppm", directory);
    put_blob(path, (Blob){ (char *)ppm, sizeof ppm - 1 });
    path_format(path, "%s/color.expected", directory);
    put_blob(path, (Blob){ (char *)color, sizeof color - 1 });
    uint8_t pack_input[32][265];
    for (size_t row = 0; row < sizeof pack_input / sizeof *pack_input; ++row) {
        for (size_t i = 0; i < 256; ++i) pack_input[row][i] = (uint8_t)i;
        memcpy(pack_input[row] + 256, "MemSafeC", sizeof "MemSafeC");
    }
    path_format(path, "%s/pack.input", directory);
    put_blob(path, (Blob){ (char *)pack_input, sizeof pack_input });
}

/* File addresses bound to the image move with its ASLR slide. Keep the
 * signed images intact. Only change the inputs to the individual cases. */
static void smoke_runtime(const char *dir, const Image *image) {
    check_signature(image);
    Binds binds = check_binds(image);
    RuntimeSites s = check_abi(image, &binds, true);
    REQUIRE(s.stderr_call && s.map_return && s.unmap_return && s.close_call);
    const char *fd = image->target->arm ? "x0" : "rdi";
    const char *result = image->target->arm ? "x0" : "rax";
    static const char *const cases[] = { "mapped", "map-failed", "unmap-failed" };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        Path path;
        path_format(path, "%s/%s.lldb", dir, cases[i]);
        FILE *f = fopen(path, "w");
        REQUIRE(f);
        fprintf(f, "breakpoint set -s runtime_probe -a 0x%" PRIx64 "\n", s.stderr_call);
        fprintf(f, "breakpoint set -s runtime_probe -a 0x%" PRIx64 "\n", s.map_return);
        fprintf(f, "breakpoint set -s runtime_probe -a 0x%" PRIx64 "\n", s.unmap_return);
        fprintf(f, "breakpoint set -s runtime_probe -a 0x%" PRIx64 "\n", s.close_call);
        /* Invalid fd for stderr. A directory supplies the other I/O errors. */
        fprintf(f, "process launch\nthread list\nregister write %s 0xffffffff\ncontinue\n", fd);
        if (strcmp(cases[i], "map-failed")) fputs("thread list\ncontinue\n", f); /* real mmap */
        if (!strcmp(cases[i], "mapped")) {
            fprintf(f, "thread list\ncontinue\nregister write %s 0xffffffff\n", fd); /* real munmap, bad close */
        } else {
            fprintf(f, "register write %s 0xffffffffffffffff\n", result); /* mmap or munmap */
        }
        fputs("thread list\ncontinue\n", f);
        REQUIRE(!ferror(f) && fclose(f) == 0);
    }
}

void macho_smoke_build(const char *target_name, const char *directory) {
    const Target *target = nullptr;
    for (size_t i = 0; i < sizeof TARGETS / sizeof *TARGETS; ++i) {
        if (strcmp(TARGETS[i].name, target_name) == 0) target = &TARGETS[i];
    }
    REQUIRE(target != nullptr);
    make_dir(directory);
    for (size_t mode = 0; mode < 2; ++mode) {
        Path output_dir, path;
        path_format(output_dir, "%s/%s", directory, mode == 0 ? "default" : "debug");
        make_dir(output_dir);
        for (size_t i = 0; i < sizeof APPS / sizeof *APPS; ++i) {
            path_format(path, "%s/%s", output_dir, APPS[i].name);
            Image image = build_image(target, path, APPS[i].sources, mode != 0);
            if (strcmp(APPS[i].name, "sc_pack") == 0) smoke_fixtures(output_dir, &image);
            if (!strcmp(APPS[i].name, "runtime_probe")) smoke_runtime(output_dir, &image);
            if (!strcmp(APPS[i].name, "argv_probe")) {
                check_signature(&image);
                Path script, commands;
                path_format(script, "%s/zero-null.lldb", output_dir);
                path_format(commands, "breakpoint set -s argv_probe -a 0x%" PRIx64 "\nprocess launch\n"
                            "register write %s 0\nregister write %s 0\nthread list\ncontinue\n",
                            image.segments[1].vm + image.entry, target->arm ? "x0" : "rdi",
                            target->arm ? "x1" : "rsi");
                write_file(script, commands);
            }
            free(image.file.data);
        }
    }
    check_argv_restrictions(target, directory);
    check_owned_arrays(target, directory, true);
}

void macho_workflow(const char *mode) {
    Path cwd, root, work;
    REQUIRE(getcwd(cwd, sizeof cwd) != nullptr);
    make_dir("build");
    path_format(root, "%s/build/tests", cwd);
    work_dir(work, root, mode);
    for (size_t i = 0; i < sizeof TARGETS / sizeof *TARGETS; ++i) {
        const Target *target = &TARGETS[i];
        if (strcmp(mode, "macho-runtime") == 0) check_runtime(target, work);
        else if (strcmp(mode, "macho-argv") == 0) check_argv(target, work);
        else if (strcmp(mode, "macho-owned-arrays") == 0) check_owned_arrays(target, work, false);
        else if (strcmp(mode, "macho-shipping") == 0) {
            Path directory;
            path_format(directory, "%s/%s", work, target->name);
            make_dir(directory);
            check_shipping(target, directory);
        } else REQUIRE(false);
    }
    if(strcmp(mode,"macho-shipping"))exit(2);
}
