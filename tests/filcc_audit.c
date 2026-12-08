#define _POSIX_C_SOURCE 200809L
#include "filcc_workflows.h"

#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

typedef struct Instruction {
    uint64_t pc;
    char op[24], args[160], bytes[40];
} Instruction;
typedef struct Assembly {
    Instruction *ins;
    size_t count;
} Assembly;

static bool prefix(const char *s, const char *p) { return strncmp(s, p, strlen(p)) == 0; }
static bool op_is(const Instruction *ins, const char *op) { return strcmp(ins->op, op) == 0; }

static Assembly instructions(Blob dump) {
    size_t count = 0;
    for (const char *p = dump.data; *p != '\0'; ++p) count += *p == '\n';
    Assembly code = { calloc(count + 1, sizeof(Instruction)), 0 };
    REQUIRE(code.ins != nullptr);
    char *state;
    for (char *line = strtok_r(dump.data, "\n", &state); line != nullptr; line = strtok_r(nullptr, "\n", &state)) {
        char *end;
        uint64_t pc = strtoull(line, &end, 16);
        if (end == line || *end != ':') continue;
        Instruction ins = { .pc = pc };
        const char *p = end + 1;
        size_t bytes = 0;
        int n;
        for (;;) {
            char field[32];
            REQUIRE(sscanf(p, " %31s%n", field, &n) == 1);
            size_t width = strlen(field);
            if ((width != 2 && width != 8) || strspn(field, "0123456789abcdef") != width) {
                REQUIRE(width < sizeof ins.op);
                strcpy(ins.op, field);
                p += n;
                break;
            }
            REQUIRE(bytes + width < sizeof ins.bytes);
            memcpy(ins.bytes + bytes, field, width);
            bytes += width;
            p += n;
        }
        REQUIRE(bytes != 0);
        p += strspn(p, " \t");
        const char *comment = strstr(p, " #");
        if (comment == nullptr) comment = strstr(p, " //");
        size_t len = comment == nullptr ? strlen(p) : (size_t)(comment - p);
        REQUIRE(len < sizeof ins.args);
        memcpy(ins.args, p, len);
        code.ins[code.count++] = ins;
    }
    REQUIRE(code.count != 0);
    return code;
}

static size_t locate(Assembly a, uint64_t address) {
    size_t lo = 0, hi = a.count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (a.ins[mid].pc < address) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

static size_t destination(Assembly a, const Instruction *ins) {
    const char *operand = ins->args;
    if (prefix(ins->op, "cb") || prefix(ins->op, "tb")) {
        operand = strrchr(operand, ',');
        if (operand == nullptr) return a.count;
        ++operand;
        operand += strspn(operand, " \t");
    }
    if (!prefix(operand, "0x")) return a.count;
    uint64_t address = strtoull(operand, nullptr, 16);
    size_t i = locate(a, address);
    return i < a.count && a.ins[i].pc == address ? i : a.count;
}

static bool branch(const Instruction *ins) {
    const char *op = ins->op;
    return op[0] == 'j' || prefix(op, "call") || prefix(op, "ret") || prefix(op, "b.") ||
           prefix(op, "bl") || prefix(op, "cb") || prefix(op, "tb") || op_is(ins, "b") || op_is(ins, "br");
}

static void check_loop(Assembly a, size_t first, size_t last, bool arm, bool avx, bool gain,
                       unsigned number, FILE *body) {
    unsigned loads = 0, stores = 0;
    const char *kind = gain ? "gain" : "squares";
    fprintf(body, "%s%u\t", kind, number);
    for (size_t i = first; i <= last; ++i) {
        const Instruction *ins = &a.ins[i];
        const char *args = ins->args;
        REQUIRE(strstr(args, "(%rbp") == nullptr && strstr(args, "(%rsp") == nullptr &&
                strstr(args, "[sp") == nullptr && strstr(args, "[x29") == nullptr);
        REQUIRE((i == last || !branch(ins)) && !op_is(ins, "ud2") && !op_is(ins, "brk") && !op_is(ins, "int3"));
        if (strpbrk(args, "[(") != nullptr) {
            if (arm) {
                REQUIRE(args[0] == 'q' || (!gain && args[0] == 'd'));
                REQUIRE(op_is(ins, "ldr") || op_is(ins, "str"));
                loads += op_is(ins, "ldr");
                stores += op_is(ins, "str");
            } else {
                REQUIRE(op_is(ins, "movups") || op_is(ins, "vmovups") ||
                        op_is(ins, "movdqu") || op_is(ins, "vmovdqu") ||
                        (!gain && (op_is(ins, "movq") || op_is(ins, "vpmovsxwd"))));
                REQUIRE(strstr(args, avx ? "%ymm" : "%xmm") != nullptr);
                stores += args[0] == '%';
                loads += args[0] != '%';
            }
        }
        fputs(ins->bytes, body);
        printf("  %" PRIx64 "  %s %s\n", ins->pc, ins->op, args);
    }
    fputc('\n', body);
    REQUIRE(loads == 1 && stores == (unsigned)gain);
    printf("PASS %s%u: %zu instructions, %u loads, %u stores\n", kind, number, last - first + 1, loads, stores);
    if (avx) {
        bool clean = false, exit_seen = false;
        for (size_t i = last + 1; i < a.count && i <= last + 20; ++i) {
            const Instruction *ins = &a.ins[i];
            if (op_is(ins, "vzeroupper")) clean = true;
            else if (strstr(ins->args, "%ymm") != nullptr) clean = false;
            else if (branch(ins)) { REQUIRE(clean); exit_seen = true; break; }
        }
        REQUIRE(exit_seen);
    }
}

typedef struct FlowState { size_t index; bool dirty; } FlowState;
typedef struct Flow {
    size_t first, end, count;
    bool *seen;
    FlowState *queue;
} Flow;

static void push_state(Flow *flow, size_t index, bool dirty) {
    REQUIRE(index >= flow->first && index < flow->end);
    size_t key = 2 * (index - flow->first) + dirty;
    if (flow->seen[key]) return;
    flow->seen[key] = true;
    flow->queue[flow->count++] = (FlowState){ index, dirty };
}

static void audit_function(Assembly a, const char *name, uint64_t lo, uint64_t hi) {
    size_t first = locate(a, lo), end = locate(a, hi);
    REQUIRE(first < end && a.ins[first].pc == lo);
    size_t states = 2 * (end - first);
    Flow flow = { first, end, 0, calloc(states, sizeof(bool)), calloc(states, sizeof(FlowState)) };
    REQUIRE(flow.seen != nullptr && flow.queue != nullptr);
    push_state(&flow, first, true);
    size_t calls = 0, returns = 0;
    for (size_t j = 0; j < flow.count; ++j) {
        FlowState state = flow.queue[j];
        const Instruction *ins = &a.ins[state.index];
        bool dirty = state.dirty;
        if (op_is(ins, "vzeroupper")) dirty = false;
        else if (strstr(ins->args, "%ymm") != nullptr) dirty = true;
        if (prefix(ins->op, "ret")) {
            REQUIRE(!dirty);
            ++returns;
            continue;
        }
        if (prefix(ins->op, "call")) {
            REQUIRE(!dirty);
            ++calls;
            dirty = true;
        }
        if (op_is(ins, "ud2")) continue;
        if (ins->op[0] == 'j') {
            push_state(&flow, destination(a, ins), dirty);
            if (prefix(ins->op, "jmp")) continue;
        }
        push_state(&flow, state.index + 1, dirty);
    }
    REQUIRE(returns != 0);
    printf("avx2 %s: %zu call sites and %zu returns checked for clean upper lanes\n", name, calls, returns);
    free(flow.seen);
    free(flow.queue);
}

static void avx_functions(Assembly a, const char *image) {
    Blob dwarf = command_output((const char *const[]){ "llvm-dwarfdump", "--name=apply_gain", "--name=sum_squares",
        "--name=decode_pcm16", "--name=decode_stereo_pcm16", "--name=quantize_pcm16", "--name=peak_pcm16",
        "--name=serialize_pcm16", "--name=serialize_stereo_pcm16", image, nullptr });
    uint64_t low[8], high[8], lo = 0, hi;
    size_t count = 0;
    char name[64] = {};
    char *state;
    for (char *line = strtok_r(dwarf.data, "\n", &state); line != nullptr; line = strtok_r(nullptr, "\n", &state)) {
        char *p = line + strspn(line, " \t");
        if (sscanf(p, "DW_AT_name (\"%63[^\"]", name) == 1) continue;
        if (sscanf(p, "DW_AT_low_pc (%" SCNx64 ")", &lo) == 1) continue;
        if (sscanf(p, "DW_AT_high_pc (%" SCNx64 ")", &hi) == 1) {
            REQUIRE(count < sizeof low / sizeof low[0] && lo < hi && name[0] != '\0');
            low[count] = lo;
            high[count++] = hi;
            audit_function(a, name, lo, hi);
        }
    }
    REQUIRE(count == sizeof low / sizeof low[0]);
    for (size_t i = 0; i < a.count; ++i) {
        if (strstr(a.ins[i].args, "%ymm") == nullptr) continue;
        size_t matches = 0;
        for (size_t j = 0; j < count; ++j) matches += low[j] <= a.ins[i].pc && a.ins[i].pc < high[j];
        REQUIRE(matches == 1);
    }
    free(dwarf.data);
}

void wav_audit(void) {
    Path work, image, path;
    work_dir(work, "build/m14c", "audit");
    static const struct { const char *isa, *arch, *feature; } targets[] = {
        { "sse2", "--target=x86_64-linux-gnu", "--cpu-features=sse2" },
        { "avx2", "--target=x86_64-linux-gnu", "--cpu-features=avx2" },
        { "neon-linux", "--target=aarch64-linux-gnu", nullptr },
        { "neon-macos", "--target=aarch64-macos", nullptr },
    };
    for (size_t t = 0; t < 4; ++t) {
        bool arm = t >= 2, avx = t == 1;
        path_format(image, "%s/%s", work, targets[t].isa);
        Args args = {};
        append_args(&args, (const char *const[]){ compiler, "build", "--backend=native", targets[t].arch,
            "-o", image, nullptr });
        if (!arm) append_args(&args, (const char *const[]){ targets[t].feature, "-g", nullptr });
        if (t == 3) add_arg(&args, "tests/m14c/macho-entry.sc");
        else append_args(&args, (const char *const[]){ "tools/sc_wav/main.sc", "tools/sc_wav/riff.sc", nullptr });
        add_arg(&args, "tools/sc_wav/dsp.sc");
        command_ok(args.items);
        Blob dump = command_output((const char *const[]){ "llvm-objdump", "-d", "--print-imm-hex", image, nullptr });
        path_format(path, "%s.dis", image);
        put_blob(path, dump);
        Assembly a = instructions(dump);
        free(dump.data);
        path_format(path, "%s.bodies", image);
        FILE *body = fopen(path, "wb");
        REQUIRE(body != nullptr);
        unsigned gains = 0, dots = 0;
        for (size_t last = 0; last < a.count; ++last) {
            if (!op_is(&a.ins[last], arm ? "b.lo" : "jb")) continue;
            size_t first = destination(a, &a.ins[last]);
            if (first >= last) continue;
            unsigned gain = 0, dot = 0;
            for (size_t i = first; i < last; ++i) {
                const Instruction *ins = &a.ins[i];
                gain += arm ? op_is(ins, "fmul.4s") || (op_is(ins, "fmul") && strstr(ins->args, ".4s") != nullptr)
                            : op_is(ins, avx ? "vmulps" : "mulps") && strstr(ins->args, avx ? "%ymm" : "%xmm") != nullptr;
                dot += arm ? op_is(ins, "smlal") || prefix(ins->op, "smlal.")
                           : op_is(ins, avx ? "vpmuldq" : "pmuludq") && strstr(ins->args, avx ? "%ymm" : "%xmm") != nullptr;
            }
            if (gain != 0) {
                REQUIRE(gain == 1 && dot == 0);
                check_loop(a, first, last, arm, avx, true, ++gains, body);
            }
            if (dot != 0) {
                REQUIRE(dot == (arm ? 1u : 2u));
                check_loop(a, first, last, arm, avx, false, ++dots, body);
            }
        }
        REQUIRE(gains == 2 && dots == 1 && fclose(body) == 0);
        if (avx) avx_functions(a, image);
        free(a.ins);
    }
    Path linux_path, darwin_path;
    path_format(linux_path, "%s/neon-linux.bodies", work);
    path_format(darwin_path, "%s/neon-macos.bodies", work);
    Blob linux = read_file(linux_path), darwin = read_file(darwin_path);
    REQUIRE(blob_equal(linux, darwin));
    free(linux.data);
    free(darwin.data);
    printf("PASS [M14c] 12 vector bodies and 3/3 identical ELF/Mach-O NEON bodies (%s)\n", work);
}

static void named_range(const char *image, const char *function, uint64_t *lo, uint64_t *hi) {
    Path option;
    path_format(option, "--name=%s", function);
    Blob dwarf = command_output((const char *const[]){ "llvm-dwarfdump", option, image, nullptr });
    const char *low = strstr(dwarf.data, "DW_AT_low_pc"), *high = strstr(dwarf.data, "DW_AT_high_pc");
    REQUIRE(low != nullptr && high != nullptr && sscanf(low, "DW_AT_low_pc (%" SCNx64, lo) == 1 &&
            sscanf(high, "DW_AT_high_pc (%" SCNx64, hi) == 1 && *lo < *hi);
    free(dwarf.data);
}

static bool planar_op(const Instruction *i, bool arm) {
    if (arm) {
        return prefix(i->op, "ld3") || prefix(i->op, "ld4") || prefix(i->op, "ucvtf.") ||
               prefix(i->op, "fcvtzu.") || prefix(i->op, "fmul.4s") || prefix(i->op, "fadd.4s") ||
               ((op_is(i, "ucvtf") || op_is(i, "fcvtzu") || op_is(i, "fmul") || op_is(i, "fadd")) &&
                prefix(i->args, "v"));
    }
    return op_is(i, "cvtdq2ps") || op_is(i, "vcvtdq2ps") || op_is(i, "packuswb") ||
           op_is(i, "vpackuswb") || op_is(i, "mulps") || op_is(i, "vmulps") ||
           op_is(i, "addps") || op_is(i, "vaddps");
}

static bool pack_range_test(const Instruction *i, bool arm) {
    return arm ? prefix(i->op, "cmhi") : op_is(i, "movmskps") || op_is(i, "vmovmskps");
}

static void planar_loops(Assembly a, bool arm, unsigned wanted, FILE *bodies) {
    unsigned count = 0;
    for (size_t last = 0; last < a.count; ++last) {
        if (!op_is(&a.ins[last], arm ? "b.lo" : "jb")) continue;
        size_t first = destination(a, &a.ins[last]);
        if (first >= last) continue;
        bool planar = false, truncates = false;
        for (size_t i = first; i < last; ++i) {
            planar |= planar_op(&a.ins[i], arm);
            truncates |= pack_range_test(&a.ins[i], arm);
        }
        if (!planar || truncates) continue;
        size_t loads = 0, stores = 0;
        for (size_t i = first; i <= last; ++i) {
            const Instruction *ins = &a.ins[i];
            REQUIRE(strstr(ins->args, "(%rbp") == nullptr && strstr(ins->args, "(%rsp") == nullptr &&
                    strstr(ins->args, "[sp") == nullptr && strstr(ins->args, "[x29") == nullptr);
            REQUIRE((i == last || !branch(ins)) && !op_is(ins, "brk") && !op_is(ins, "ud2") && !op_is(ins, "int3"));
            if (strpbrk(ins->args, "[(") != nullptr && !prefix(ins->op, "lea")) {
                if (arm) {
                    bool load = prefix(ins->op, "ld"), store = prefix(ins->op, "st");
                    REQUIRE(load || store);
                    REQUIRE(ins->args[0] == 'q' || ins->args[0] == 'd' || ins->args[0] == '{');
                    loads += load;
                    stores += store;
                } else {
                    REQUIRE(strstr(ins->args, "%xmm") != nullptr || strstr(ins->args, "%ymm") != nullptr);
                    loads += ins->args[0] != '%';
                    stores += ins->args[0] == '%';
                }
            }
            fputs(ins->bytes, bodies);
        }
        REQUIRE(loads != 0 && stores != 0);
        fputc('\n', bodies);
        printf("  body %u at 0x%" PRIx64 ": %zu instructions, %zu vector loads, %zu vector stores\n",
               ++count, a.ins[first].pc, last - first + 1, loads, stores);
    }
    REQUIRE(count == wanted);
}

static void planar_negative(Assembly a, const char *image, bool arm) {
    const char *const negatives[] = { "other_clamp", "signed_widen", "padded4" };
    for (size_t i = 0; i < sizeof negatives / sizeof *negatives; ++i) {
        uint64_t lo, hi;
        named_range(image, negatives[i], &lo, &hi);
        for (size_t j = locate(a, lo); j < locate(a, hi); ++j) {
            const Instruction *ins = &a.ins[j];
            REQUIRE(!planar_op(ins, arm) && strstr(ins->args, "%ymm") == nullptr);
        }
        printf("  %s stays scalar\n", negatives[i]);
    }
}

static void planar_avx(Assembly a, const char *image, bool tool) {
    const char *const production[] = { "img_unpack", "img_transform", "serialize_bgra", "img_pack", nullptr };
    const char *const fixtures[] = { "clamp_bytes", "unsigned_widen", "wide4", "transform", nullptr };
    const char *const *names = tool ? production : fixtures;
    uint64_t low[4], high[4];
    size_t count = 0;
    for (; names[count] != nullptr; ++count) {
        named_range(image, names[count], &low[count], &high[count]);
        audit_function(a, names[count], low[count], high[count]);
    }
    for (size_t i = 0; i < a.count; ++i) {
        if (strstr(a.ins[i].args, "%ymm") == nullptr) continue;
        size_t matches = 0;
        for (size_t j = 0; j < count; ++j) matches += low[j] <= a.ins[i].pc && a.ins[i].pc < high[j];
        REQUIRE(matches == 1);
    }
}

void img_audit(void) {
    Path work;
    make_dir("build/m16c");
    work_dir(work, "build/m16c", "audit");
    const char *const isa[] = { "sse2", "avx2", "neon-linux", "neon-macos" };
    for (unsigned tool = 0; tool < 2; ++tool) {
        for (size_t t = 0; t < sizeof isa / sizeof *isa; ++t) {
            bool arm = t >= 2, darwin = t == 3;
            Path image, path;
            path_format(image, "%s/%s-%s", work, tool ? "img" : "planar", isa[t]);
            Args args = {};
            append_args(&args, (const char *const[]){ compiler, "build", "--backend=native",
                darwin ? "--target=aarch64-macos" : arm ? "--target=aarch64-linux-gnu" : "--target=x86_64-linux-gnu",
                "-o", image, nullptr });
            if (!darwin) add_arg(&args, "-g");
            if (t == 1) add_arg(&args, "--cpu-features=avx2");
            if (tool != 0) {
                if (darwin) add_arg(&args, "tests/m16c/macho-entry.sc");
                else append_args(&args, (const char *const[]){ "tools/sc_img/main.sc", "tools/sc_img/codec.sc", nullptr });
                add_arg(&args, "tools/sc_img/pixels.sc");
            } else if (darwin) {
                append_args(&args, (const char *const[]){ "tests/m16c/macho-entry.sc", "tests/m16c/kernels.sc", nullptr });
            } else add_arg(&args, "tests/m16c/planar.sc");
            command_ok(args.items);
            Blob dump = command_output((const char *const[]){ "llvm-objdump", "-d", "--print-imm-hex", image, nullptr });
            path_format(path, "%s.dis", image);
            put_blob(path, dump);
            Assembly a = instructions(dump);
            free(dump.data);
            printf("%s\n", image);
            path_format(path, "%s.bodies", image);
            FILE *body = fopen(path, "wb");
            REQUIRE(body != nullptr);
            planar_loops(a, arm, tool ? 7 : 5, body);
            REQUIRE(fclose(body) == 0);
            if (!tool && !darwin) planar_negative(a, image, arm);
            if (t == 1) planar_avx(a, image, tool != 0);
            free(a.ins);
        }
        Path elf, macho;
        path_format(elf, "%s/%s-neon-linux.bodies", work, tool ? "img" : "planar");
        path_format(macho, "%s/%s-neon-macos.bodies", work, tool ? "img" : "planar");
        Blob linux = read_file(elf), darwin = read_file(macho);
        REQUIRE(blob_equal(linux, darwin));
        free(linux.data);
        free(darwin.data);
    }
    printf("PASS [M16c] 48 vector bodies, 12 identical ELF/Mach-O NEON loops, scalar controls and AVX2 cold paths (%s)\n", work);
}

static void metrics_loops(Assembly a, bool arm, unsigned wanted, FILE *bodies) {
    unsigned count = 0;
    for (size_t last = 0; last < a.count; ++last) {
        if (!op_is(&a.ins[last], arm ? "b.lo" : "jb")) continue;
        size_t first = destination(a, &a.ins[last]);
        if (first >= last) continue;
        bool range = false, reduce = false;
        for (size_t i = first; i < last; ++i) {
            range |= pack_range_test(&a.ins[i], arm);
            reduce |= arm ? prefix(a.ins[i].op, "uadalp") : op_is(&a.ins[i], "psadbw") || op_is(&a.ins[i], "vpsadbw");
        }
        if (!range && !reduce) continue;
        size_t loads = 0, stores = 0, cold = 0;
        bool tested_range = false, stored = false;
        for (size_t i = first; i <= last; ++i) {
            const Instruction *ins = &a.ins[i];
            REQUIRE(strstr(ins->args, "(%rbp") == nullptr && strstr(ins->args, "(%rsp") == nullptr &&
                    strstr(ins->args, "[sp") == nullptr && strstr(ins->args, "[x29") == nullptr);
            REQUIRE(!op_is(ins, "brk") && !op_is(ins, "ud2") && !op_is(ins, "int3"));
            tested_range |= pack_range_test(ins, arm);
            if (i != last && branch(ins)) {
                /* Only the exceptional conversion edge leaves the vector
                 * body. All descriptor checks precede the first load. */
                size_t target = destination(a, ins);
                REQUIRE(tested_range && !stored && !prefix(ins->op, "call") && !prefix(ins->op, "bl") &&
                        target > last && target < a.count && !op_is(&a.ins[target], "ud2") &&
                        !op_is(&a.ins[target], "brk"));
                ++cold;
            }
            if (strpbrk(ins->args, "[(") != nullptr && !prefix(ins->op, "lea")) {
                if (arm) {
                    bool store = prefix(ins->op, "st"), load = prefix(ins->op, "ld");
                    REQUIRE((store || load) && (ins->args[0] == 'q' || ins->args[0] == 'd' ||
                            ins->args[0] == 's' || ins->args[0] == '{'));
                    loads += load;
                    stores += store;
                    stored |= store;
                } else {
                    REQUIRE(strstr(ins->args, "%xmm") != nullptr || strstr(ins->args, "%ymm") != nullptr);
                    loads += ins->args[0] != '%';
                    stores += ins->args[0] == '%';
                    stored |= ins->args[0] == '%';
                }
            }
            fputs(ins->bytes, bodies);
        }
        fputc('\n', bodies);
        REQUIRE(loads != 0 && (stores != 0) == range && cold == (range ? 1u : 0u));
        printf("  body %u at 0x%" PRIx64 ": %zu instructions, %zu loads, %zu stores, %zu conversion exits\n",
               ++count, a.ins[first].pc, last - first + 1, loads, stores, cold);
    }
    REQUIRE(count == wanted);
}

static void metrics_avx(Assembly a, const char *image) {
    const char *const names[] = { "trunc_bytes", "trunc_with_call", "byte_stats",
                                 "img_unpack", "img_transform", "serialize_bgra", "img_pack" };
    uint64_t lows[7], highs[7];
    for (size_t j = 0; j < sizeof names / sizeof *names; ++j) {
        named_range(image, names[j], &lows[j], &highs[j]);
        audit_function(a, names[j], lows[j], highs[j]);
        if (j == 1) {
            bool direct = false, indirect = false, vector = false;
            for (size_t i = locate(a, lows[j]); i < locate(a, highs[j]); ++i) {
                const Instruction *ins = &a.ins[i];
                vector |= strstr(ins->args, "%ymm") != nullptr;
                direct |= prefix(ins->op, "call") && prefix(ins->args, "0x");
                indirect |= prefix(ins->op, "call") && prefix(ins->args, "*");
            }
            REQUIRE(direct && indirect && vector);
        }
    }
    for (size_t i = 0; i < a.count; ++i) {
        if (strstr(a.ins[i].args, "%ymm") == nullptr) continue;
        size_t found = 0;
        for (size_t j = 0; j < sizeof names / sizeof *names; ++j) found += lows[j] <= a.ins[i].pc && a.ins[i].pc < highs[j];
        REQUIRE(found == 1);
    }
}

static void metrics_negative(Assembly a, const char *image, bool arm) {
    const char *const names[] = { "trunc_other_bound", "trunc_unsigned", "weighted_stats", "index_step_peak" };
    for (size_t j = 0; j < sizeof names / sizeof *names; ++j) {
        uint64_t lo, hi;
        named_range(image, names[j], &lo, &hi);
        for (size_t i = locate(a, lo); i < locate(a, hi); ++i) {
            const Instruction *ins = &a.ins[i];
            REQUIRE(!pack_range_test(ins, arm) && !planar_op(ins, arm) && !prefix(ins->op, "uadalp") &&
                    !op_is(ins, "psadbw") && !op_is(ins, "vpsadbw") && strstr(ins->args, "%ymm") == nullptr);
        }
        printf("  %s stays scalar\n", names[j]);
    }
}

void img_metrics_audit(void) {
    Path work;
    make_dir("build/m16c2");
    work_dir(work, "build/m16c2", "audit");
    const char *const isa[] = { "sse2", "avx2", "neon-linux", "neon-macos" };
    for (size_t t = 0; t < sizeof isa / sizeof *isa; ++t) {
        bool arm = t >= 2, darwin = t == 3;
        Path image, path;
        path_format(image, "%s/%s", work, isa[t]);
        Args args = {};
        append_args(&args, (const char *const[]){ compiler, "build", "--backend=native",
            darwin ? "--target=aarch64-macos" : arm ? "--target=aarch64-linux-gnu" : "--target=x86_64-linux-gnu",
            "-o", image, nullptr });
        if (darwin) append_args(&args, (const char *const[]){ "tests/m16c2/macho-entry.sc", "tests/m16c2/kernels.sc", nullptr });
        else append_args(&args, (const char *const[]){ "-g", "tests/m16c2/metrics.sc", nullptr });
        if (t == 1) add_arg(&args, "--cpu-features=avx2");
        add_arg(&args, "tools/sc_img/pixels.sc");
        command_ok(args.items);
        Blob dump = command_output((const char *const[]){ "llvm-objdump", "-d", "--print-imm-hex", image, nullptr });
        path_format(path, "%s.dis", image);
        put_blob(path, dump);
        Assembly a = instructions(dump);
        free(dump.data);
        printf("%s\n", image);
        path_format(path, "%s.bodies", image);
        FILE *body = fopen(path, "wb");
        REQUIRE(body != nullptr);
        metrics_loops(a, arm, 6, body);
        REQUIRE(fclose(body) == 0);
        if (!darwin) metrics_negative(a, image, arm);
        if (t == 1) metrics_avx(a, image);
        free(a.ins);
    }
    Path linux_path, macho_path;
    path_format(linux_path, "%s/neon-linux.bodies", work);
    path_format(macho_path, "%s/neon-macos.bodies", work);
    Blob linux = read_file(linux_path), macho = read_file(macho_path);
    REQUIRE(blob_equal(linux, macho));
    free(linux.data);
    free(macho.data);
    printf("PASS [M16c2] 24 vector bodies, six identical ELF/Mach-O pairs, scalar negatives and AVX2 direct/indirect cold paths (%s)\n", work);
}
