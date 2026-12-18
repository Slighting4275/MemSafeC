#include "translation_x86.h"
#include "evidence.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { RAX = 0, RSP = 4, RBP = 5, STACK_TOP = 4096, WORD = 8, IMAGE_LIMIT = 1024 * 1024 };
typedef enum Kind { UNKNOWN, INTEGER, STACK_ADDRESS } Kind;
typedef struct Value { TvAffine form; int64_t address; Kind kind; } Value;
typedef struct Cpu {
    Value reg[16], stack[STACK_TOP / WORD];
    bool zero_known, zero;
} Cpu;
typedef struct Bytes { const uint8_t *begin; size_t length, pc; } Bytes;
typedef struct LinkedCode { Bytes text, frames; uint64_t address; } LinkedCode;
typedef struct Operand { unsigned reg; int64_t address; bool memory; } Operand;

static uint64_t little(const uint8_t *bytes, size_t width) {
    uint64_t out = 0;
    for (size_t i = 0; i < width; ++i) out |= (uint64_t)bytes[i] << (i * 8u);
    return out;
}

static bool within(uint64_t offset, uint64_t width, uint64_t length) {
    return offset <= length && width <= length - offset;
}

static bool take(Bytes *code, size_t width, uint64_t *out) {
    if (!within(code->pc, width, code->length)) return false;
    *out = little(code->begin + code->pc, width);
    code->pc += width;
    return true;
}

static int64_t signed_immediate(uint64_t value, unsigned width) {
    const int64_t wide = INT64_C(1) << (width * 8u);
    return value < (uint64_t)(wide / 2) ? (int64_t)value : (int64_t)value - wide;
}

/* Check file and virtual mappings against loadable segments. Unwind records
 * supply a second linked-image description of the chosen function extent. */
static bool linked_code(const uint8_t *image, size_t length, LinkedCode *code) {
    static const uint8_t ident[] = { 0x7f, 'E', 'L', 'F', 2, 1, 1 };
    if (length < 64 || memcmp(image, ident, sizeof ident) != 0 ||
        little(image + 16, 2) != 2 || little(image + 18, 2) != 62) return false;
    const uint64_t ph = little(image + 32, 8), sh = little(image + 40, 8);
    const unsigned pcount = (unsigned)little(image + 56, 2), scount = (unsigned)little(image + 60, 2);
    const unsigned names_index = (unsigned)little(image + 62, 2);
    if (pcount > 32 || little(image + 54, 2) != 56 || little(image + 58, 2) != 64 || names_index >= scount ||
        !within(ph, pcount * 56u, length) || !within(sh, scount * 64u, length)) return false;
    for (unsigned i = 0; i < pcount; ++i) {
        const uint8_t *p = image + ph + i * 56u;
        const uint64_t type = little(p, 4);
        if (type == 2 || type == 3) return false; /* dynamic linking and interpreter are outside the model */
        if (type != 1) continue;
        const uint64_t start = little(p + 16, 8), size = little(p + 40, 8);
        if (!within(start, size, UINT64_MAX) ||
            !within(little(p + 8, 8), little(p + 32, 8), length) ||
            little(p + 32, 8) > size) return false;
        for (unsigned j = 0; j < i; ++j) {
            const uint8_t *other = image + ph + j * 56u;
            if (little(other, 4) != 1) continue;
            const uint64_t base = little(other + 16, 8), extent = little(other + 40, 8);
            if (size != 0 && extent != 0 && start < base + extent && base < start + size) return false;
        }
    }
    const uint8_t *names = image + sh + names_index * 64u;
    const uint64_t strings = little(names + 24, 8), string_length = little(names + 32, 8);
    if (little(names + 4, 4) != 3 || !within(strings, string_length, length)) return false;
    for (unsigned i = 0; i < scount; ++i) {
        const uint8_t *s = image + sh + i * 64u;
        const uint64_t name = little(s, 4);
        const bool text = within(name, sizeof ".text", string_length) &&
                          memcmp(image + strings + name, ".text", sizeof ".text") == 0;
        const bool frames = within(name, sizeof ".eh_frame", string_length) &&
                            memcmp(image + strings + name, ".eh_frame", sizeof ".eh_frame") == 0;
        if (!text && !frames) continue;
        Bytes *bytes = text ? &code->text : &code->frames;
        const uint64_t addr = little(s + 16, 8), off = little(s + 24, 8), size = little(s + 32, 8);
        if (bytes->begin != nullptr || little(s + 4, 4) != 1 ||
            little(s + 8, 8) != (text ? 6u : 2u) || size == 0 || !within(off, size, length)) return false;
        for (unsigned j = 0; j < pcount; ++j) {
            const uint8_t *p = image + ph + j * 56u;
            const uint64_t file_offset = little(p + 8, 8), virtual_base = little(p + 16, 8);
            const uint64_t file_size = little(p + 32, 8), memory_size = little(p + 40, 8);
            if (little(p, 4) != 1 || little(p + 4, 4) != (text ? 5u : 4u) ||
                off < file_offset || addr < virtual_base ||
                addr - virtual_base != off - file_offset || !within(file_offset, file_size, length) ||
                !within(off - file_offset, size, file_size) || !within(addr - virtual_base, size, memory_size))
                continue;
            *bytes = (Bytes){ image + off, (size_t)size, 0 };
            if (text) code->address = addr;
            break;
        }
        if (bytes->begin == nullptr) return false;
    }
    return code->text.begin != nullptr && code->frames.begin != nullptr;
}

/* DWARF32 .eh_frame with a version-1 zR/absolute-64 CIE at offset zero.
 * Only the location and range matter here. CFA programs remain unmodeled. */
static bool frame_extent(LinkedCode code, uint64_t offset, uint64_t *size) {
    Bytes frames = code.frames;
    static const uint8_t cie[] = { 0, 0, 0, 0, 1, 'z', 'R', 0, 1, 0x78, 16, 1, 0 };
    uint64_t length;
    if (!take(&frames, 4, &length) || length < sizeof cie || !within(frames.pc, length, frames.length) ||
        memcmp(frames.begin + frames.pc, cie, sizeof cie) != 0) return false;
    frames.pc += (size_t)length;
    uint64_t previous_end = 0;
    bool matched = false;
    while (take(&frames, 4, &length)) {
        if (length == 0) return frames.pc == frames.length && matched;
        if (length < 21 || !within(frames.pc, length, frames.length)) return false;
        const size_t cie_distance = frames.pc, record_end = frames.pc + (size_t)length;
        uint64_t reference, address, extent, augmentation;
        if (!take(&frames, 4, &reference) || reference != cie_distance ||
            !take(&frames, 8, &address) || !take(&frames, 8, &extent) ||
            !take(&frames, 1, &augmentation) || augmentation != 0 || address < code.address || extent == 0)
            return false;
        const uint64_t start = address - code.address;
        if (start < previous_end || !within(start, extent, code.text.length)) return false;
        if (start == offset) {
            *size = extent;
            matched = true;
        }
        previous_end = start + extent;
        frames.pc = record_end;
    }
    return false;
}

static bool frame_matches(LinkedCode code, uint64_t offset, uint64_t size) {
    uint64_t observed;
    return frame_extent(code, offset, &observed) && observed == size;
}

#include "arena_x86_model.h"

TvStatus tv_x86_arena_image(const char *path) {
    FILE *file = fopen(path, "rb");
    if (file == nullptr) return TV_INVALID;
    uint8_t *image = malloc(IMAGE_LIMIT);
    if (image == nullptr) { fclose(file); return TV_INVALID; }
    size_t length = fread(image, 1, IMAGE_LIMIT, file);
    bool complete = feof(file) && !ferror(file);
    bool closed = fclose(file) == 0;
    LinkedCode code = {};
    /* The static Linux entry stub loads arguments, aligns the stack, calls
     * main, and forwards its return to exit_group. Check those exact bytes
     * and obtain main's extent independently from the linked unwind table. */
    static const uint8_t prefix[] = {0x48,0x8b,0x3c,0x24,0x48,0x8d,0x74,0x24,0x08,0x48,0x83,0xe4,0xf0,0xe8};
    static const uint8_t suffix[] = {0x89,0xc7,0xb8,0xe7,0,0,0,0x0f,0x05,0x0f,0x0b};
    TvStatus status = TV_INVALID;
    if (complete && closed && linked_code(image,length,&code) && little(image+24,8) == code.address &&
        within(0,sizeof prefix+4+sizeof suffix,code.text.length) &&
        memcmp(code.text.begin,prefix,sizeof prefix) == 0 &&
        memcmp(code.text.begin+sizeof prefix+4,suffix,sizeof suffix) == 0 &&
        frame_matches(code,0,sizeof prefix+4+sizeof suffix)) {
        int64_t start = (int64_t)(sizeof prefix+4) + signed_immediate(little(code.text.begin+sizeof prefix,4),4);
        uint64_t size;
        if (start > 0 && frame_extent(code,(uint64_t)start,&size) && within((uint64_t)start,size,code.text.length)) {
            Bytes function = {code.text.begin+start,(size_t)size,0};
            size_t scenarios = 0, instructions = 0;
            status = TV_VERIFIED;
            for (unsigned layout = 0; layout < 2 && status == TV_VERIFIED; ++layout) {
                for (unsigned failure = 0; failure <= sizeof lifecycle_services/sizeof lifecycle_services[0]; ++failure) {
                    size_t steps = 0;
                    status = arena_execute(function,layout,failure,&steps);
                    if (status != TV_VERIFIED) {
                        fprintf(stderr,"arena instruction replay failed: layout %u, failure %u, executed %zu instructions\n",layout,failure,steps);
                        break;
                    }
                    instructions += steps;
                    ++scenarios;
                }
            }
            if (status == TV_VERIFIED) {
                printf("PASS linked arena instruction replay: %zu scenarios, %zu instruction steps, 5 map and 5 release positions\n",scenarios,instructions);
                puts("PASS symbolic linked arena guards: all Word64 results at 5 map and 5 release event positions");
                uint8_t *body = image + (function.begin-image);
                static const uint8_t protection[] = {0xba,3,0,0,0,0x41,0xba,0x22};
                size_t steps = 0;
                bool changed = false;
                for (size_t at = 0; within(at,sizeof protection,function.length); ++at) {
                    if (memcmp(body+at,protection,sizeof protection) != 0) continue;
                    body[at+1] = 1;
                    status = arena_execute(function,0,0,&steps) == TV_INVALID ? TV_VERIFIED : TV_INVALID;
                    body[at+1] = 3;
                    changed = true;
                    break;
                }
                if (!changed) status = TV_INVALID;
                static const uint8_t map_call[] = {0xb8,9,0,0,0,0x0f,0x05};
                bool inverted = false;
                for (size_t at = 0; within(at,sizeof map_call,function.length); ++at) {
                    if (memcmp(body+at,map_call,sizeof map_call) != 0) continue;
                    Bytes guard = function;
                    guard.pc = at+sizeof map_call;
                    size_t branch;
                    uint64_t bp = arena_stack_entry()-8;
                    if (arena_guard(guard,true,65536,arena_stack_base,bp,&branch) != TV_VERIFIED) break;
                    body[branch] ^= 1u;
                    if (arena_guard(guard,true,65536,arena_stack_base,bp,nullptr) != TV_INVALID) status = TV_INVALID;
                    body[branch] ^= 1u;
                    inverted = true;
                    break;
                }
                if (!inverted) status = TV_INVALID;
                uint8_t original = body[0];
                body[0] = 0xcc; /* outside the decoder's admitted instruction set */
                if (arena_execute(function,0,0,&steps) != TV_UNSUPPORTED) status = TV_INVALID;
                body[0] = original;
                if (status == TV_VERIFIED) puts("PASS arena instruction negative controls: 2 rejected and 1 unsupported");
            }
        }
    }
    free(image);
    return status;
}

static Value constant(uint64_t word) {
    return (Value){ .kind = INTEGER, .form.constant = word };
}

static Value symbol(unsigned index) {
    Value value = { .kind = INTEGER };
    value.form.coefficient[index] = 1;
    return value;
}

static bool operand(Bytes *code, const Cpu *cpu, unsigned rex, uint64_t modrm, Operand *out) {
    const unsigned mod = (unsigned)modrm >> 6;
    unsigned base = (unsigned)modrm & 7u;
    if (mod == 3) {
        *out = (Operand){ .reg = base + ((rex & 1u) << 3) };
        return true;
    }
    if (base == 4) {
        uint64_t sib;
        if (!take(code, 1, &sib) || sib != 0x24 || (rex & 2u) != 0) return false; /* no index */
        base = 4;
    }
    if ((mod == 0 && base == 5) || cpu->reg[base + ((rex & 1u) << 3)].kind != STACK_ADDRESS) return false;
    const unsigned width = mod == 1 ? 1 : mod == 2 ? 4 : 0;
    uint64_t displacement = 0;
    if (!take(code, width, &displacement)) return false;
    const int64_t address = cpu->reg[base + ((rex & 1u) << 3)].address +
                            (width != 0 ? signed_immediate(displacement, width) : 0);
    *out = (Operand){ .memory = true, .address = address };
    return true;
}

static Value *location(Cpu *cpu, Operand operand) {
    if (!operand.memory) return &cpu->reg[operand.reg];
    const int64_t address = operand.address;
    if (cpu->reg[RSP].kind != STACK_ADDRESS || address < cpu->reg[RSP].address ||
        address < 0 || address >= STACK_TOP || address % WORD != 0) return nullptr;
    return &cpu->stack[(unsigned)address / WORD];
}

static bool set_register(Cpu *cpu, unsigned reg, Value value) {
    if (value.kind == UNKNOWN) return false;
    if (value.kind == STACK_ADDRESS && (value.address < 0 || value.address > STACK_TOP)) return false;
    if (reg == RSP && (value.kind != STACK_ADDRESS || value.address % WORD != 0)) return false;
    cpu->reg[reg] = value;
    return true;
}

static bool same_result(const Cpu *cpu, TvAffine expected) {
    static const unsigned saved[] = { 3, RBP, 12, 13, 14, 15 };
    if (cpu->reg[RSP].kind != STACK_ADDRESS || cpu->reg[RSP].address != STACK_TOP ||
        cpu->reg[RAX].kind != INTEGER || !tv_same(cpu->reg[RAX].form, expected)) return false;
    for (unsigned i = 0; i < sizeof saved / sizeof saved[0]; ++i) {
        Value reg = cpu->reg[saved[i]];
        if (reg.kind != INTEGER || !tv_same(reg.form, symbol(TV_ARGUMENTS + i).form)) return false;
    }
    return true;
}

static TvStatus execute(Bytes code, unsigned arguments, TvAffine expected, bool trapped) {
    static const unsigned arg[] = { 7, 6, 2, 1 }, saved[] = { 3, RBP, 12, 13, 14, 15 };
    Cpu cpu = {};
    cpu.reg[RSP] = (Value){ .address = STACK_TOP, .kind = STACK_ADDRESS };
    for (unsigned i = 0; i < arguments; ++i) cpu.reg[arg[i]] = symbol(i);
    for (unsigned i = 0; i < sizeof saved / sizeof saved[0]; ++i) cpu.reg[saved[i]] = symbol(TV_ARGUMENTS + i);
    while (code.pc < code.length) {
        uint64_t op, next, imm;
        if (!take(&code, 1, &op)) return TV_INVALID;
        unsigned rex = 0;
        if (op >= 0x40 && op <= 0x4f) {
            rex = (unsigned)op;
            if (!take(&code, 1, &op)) return TV_INVALID;
        }
        const bool wide = (rex & 8u) != 0;
        if (rex == 0 && op == 0xc3)
            return !trapped && same_result(&cpu, expected) ? TV_VERIFIED : TV_INVALID;
        if (rex == 0 && (op == 0x55 || op == 0x5d)) {
            Value sp = cpu.reg[RSP];
            if (op == 0x55) {
                sp.address -= WORD;
                if (!set_register(&cpu, RSP, sp)) return TV_INVALID;
                cpu.stack[(unsigned)sp.address / WORD] = cpu.reg[RBP];
            } else {
                if (sp.address >= STACK_TOP ||
                    !set_register(&cpu, RBP, cpu.stack[(unsigned)sp.address / WORD])) return TV_INVALID;
                sp.address += WORD;
                if (!set_register(&cpu, RSP, sp)) return TV_INVALID;
            }
            continue;
        }
        if (rex == 0 && op == 0x90) continue;
        if (op >= 0xb8 && op <= 0xbf) {
            if (!take(&code, wide ? 8 : 4, &imm) ||
                !set_register(&cpu, (unsigned)(op - 0xb8) + ((rex & 1u) << 3), constant(imm))) return TV_INVALID;
            continue;
        }
        if (op == 0x0f) {
            if (!take(&code, 1, &next)) return TV_INVALID;
            if (rex == 0 && next == 0x0b) return trapped ? TV_VERIFIED : TV_INVALID;
            if (rex == 0 && (next == 0x84 || next == 0x85)) {
                if (!take(&code, 4, &imm)) return TV_INVALID;
                if (!cpu.zero_known) return TV_UNSUPPORTED;
                const int64_t displacement = signed_immediate(imm, 4);
                if (displacement < 0 || (uint64_t)displacement >= code.length - code.pc) return TV_UNSUPPORTED;
                if (cpu.zero == (next == 0x84)) code.pc += (size_t)displacement;
                continue;
            }
            if (next != 0xaf) return TV_UNSUPPORTED;
            op = 0x0faf;
        }
        if (!wide || (op != 0x01 && op != 0x29 && op != 0x81 && op != 0x83 &&
                      op != 0x85 && op != 0x89 && op != 0x8b && op != 0x8d && op != 0x0faf)) return TV_UNSUPPORTED;
        uint64_t modrm;
        if (!take(&code, 1, &modrm)) return TV_INVALID;
        const unsigned group = (unsigned)(modrm >> 3) & 7u;
        const unsigned reg = group + ((rex & 4u) << 1);
        Operand rm;
        if (!operand(&code, &cpu, rex, modrm, &rm)) return TV_UNSUPPORTED;
        if (op == 0x8d) {
            if (!rm.memory || !set_register(&cpu, reg, (Value){ .kind = STACK_ADDRESS, .address = rm.address }))
                return TV_INVALID;
            continue;
        }
        Value *other = location(&cpu, rm);
        if (other == nullptr) return TV_INVALID;
        const Value right = cpu.reg[reg], left = *other;
        if (op == 0x8b) {
            if (!set_register(&cpu, reg, left)) return TV_INVALID;
        } else if (op == 0x89) {
            if (right.kind == UNKNOWN) return TV_INVALID;
            if (rm.memory) *other = right;
            else if (!set_register(&cpu, rm.reg, right)) return TV_INVALID;
        } else if (op == 0x85) {
            if (rm.memory || reg != rm.reg || left.kind != INTEGER) return TV_UNSUPPORTED;
            cpu.zero_known = tv_constant(left.form);
            cpu.zero = left.form.constant == 0;
        } else if ((op == 0x81 || op == 0x83) && (group == 0 || group == 5)) {
            const unsigned width = op == 0x81 ? 4 : 1;
            if (rm.memory || !take(&code, width, &imm)) return TV_UNSUPPORTED;
            const int64_t amount = signed_immediate(imm, width) * (group == 5 ? -1 : 1);
            Value value = left;
            if (left.kind == STACK_ADDRESS) value.address += amount;
            else if (left.kind == INTEGER) value.form.constant += (uint64_t)amount;
            if (!set_register(&cpu, rm.reg, value)) return TV_INVALID;
            cpu.zero_known = false;
        } else {
            if (rm.memory || left.kind != INTEGER || right.kind != INTEGER) return TV_UNSUPPORTED;
            Value result = { .kind = INTEGER };
            unsigned destination = rm.reg;
            if (op == 0x01) result.form = tv_add(left.form, right.form);
            else if (op == 0x29) result.form = tv_add(left.form, tv_scale(right.form, UINT64_MAX));
            else if (op == 0x0faf) {
                destination = reg;
                if (tv_constant(left.form)) result.form = tv_scale(right.form, left.form.constant);
                else if (tv_constant(right.form)) result.form = tv_scale(left.form, right.form.constant);
                else return TV_UNSUPPORTED;
            } else return TV_UNSUPPORTED;
            if (!set_register(&cpu, destination, result)) return TV_INVALID;
            cpu.zero_known = false;
        }
    }
    return TV_INVALID;
}

bool tv_x86_self_test(void) {
    /* Set a known zero flag, skip an unreachable trap, return 42. */
    static const uint8_t branch[] = {
        0xb8, 0, 0, 0, 0,              /* mov eax, 0 */
        0x48, 0x85, 0xc0,             /* test rax, rax */
        0x0f, 0x84, 2, 0, 0, 0,       /* jz over the next instruction */
        0x0f, 0x0b,                   /* ud2 */
        0xb8, 42, 0, 0, 0, 0xc3,      /* mov eax, 42; ret */
    };
    static const uint8_t trap[] = { 0x0f, 0x0b };
    static const uint8_t unknown[] = { 0x0f, 0x05 };
    static const uint8_t caller_stack_write[] = { 0x48, 0x89, 0x3c, 0x24, 0xc3 };
    return execute((Bytes){ branch, sizeof branch, 0 }, 0, (TvAffine){ .constant = 42 }, false) == TV_VERIFIED &&
           execute((Bytes){ branch, sizeof branch, 0 }, 0, (TvAffine){ .constant = 43 }, false) == TV_INVALID &&
           execute((Bytes){ trap, sizeof trap, 0 }, 0, (TvAffine){}, true) == TV_VERIFIED &&
           execute((Bytes){ trap, sizeof trap, 0 }, 0, (TvAffine){}, false) == TV_INVALID &&
           execute((Bytes){ unknown, sizeof unknown, 0 }, 0, (TvAffine){}, false) == TV_UNSUPPORTED &&
           execute((Bytes){ caller_stack_write, sizeof caller_stack_write, 0 }, 1, (TvAffine){}, false) == TV_INVALID;
}

TvStatus tv_x86_image(const char *directory, unsigned arguments, TvAffine expected, bool trapped) {
    char path[EVIDENCE_PATH_CAPACITY];
    if (arguments > TV_ARGUMENTS || !evidence_path(path, sizeof path, directory, "machine-span.txt"))
        return TV_INVALID;
    FILE *file = fopen(path, "r");
    if (file == nullptr) return TV_INVALID;
    uint64_t offset, size;
    char trailing;
    const bool span = fscanf(file, "x86-span-v1 %9" SCNu64 " %9" SCNu64 " %c", &offset, &size, &trailing) == 2 &&
                      feof(file) && !ferror(file);
    char producer_image[EVIDENCE_PATH_CAPACITY];
    if (fclose(file) != 0 || !span || size == 0 ||
        !evidence_path(producer_image, sizeof producer_image, directory, "native-image") ||
        !evidence_path(path, sizeof path, directory, "driver-image") ||
        !evidence_same_file(producer_image, path)) return TV_INVALID;
    file = fopen(path, "rb");
    if (file == nullptr) return TV_INVALID;
    uint8_t *image = malloc(IMAGE_LIMIT);
    if (image == nullptr) { fclose(file); return TV_INVALID; }
    const size_t length = fread(image, 1, IMAGE_LIMIT, file);
    const bool complete = feof(file) && !ferror(file), closed = fclose(file) == 0;
    LinkedCode code = {};
    TvStatus status = TV_INVALID;
    if (complete && closed && linked_code(image, length, &code) && within(offset, size, code.text.length) &&
        frame_matches(code, offset, size)) {
        status = execute((Bytes){ code.text.begin + offset, (size_t)size, 0 }, arguments, expected, trapped);
    }
    free(image);
    return status;
}
