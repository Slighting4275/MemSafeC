#include "evidence.h"
#include "translation_input.h"
#include "translation_x86.h"

#include <stdio.h>
#include <string.h>

/* Independent reader and verifier for allocated scalar SysV LIR. */
enum { VALUES = 256, BLOCKS = 64, OPS = 2048, ARGS = 6, NO_VALUE = VALUES };
typedef unsigned _BitInt(256) Set;
typedef struct Equality { Set row[VALUES]; } Equality;
typedef enum Op {
    ARG, CONST, COPY, ADD, SUB, MUL, AND, OR, XOR, SHL, SHR,
    CMP_EQ, CMP_NE, CMP_LT, CMP_LE, CMP_GT, CMP_GE, UCMP_LT, UCMP_LE, UCMP_GT, UCMP_GE,
    CALL, ALLOCA, LOAD, STORE, JUMP, BRANCH, RETURN, UNREACHABLE, OP_COUNT
} Op;
static const char *const names[] = {
    "ARG", "CONST", "COPY", "ADD", "SUB", "MUL", "AND", "OR", "XOR", "SHL", "SHR",
    "CMP_EQ", "CMP_NE", "CMP_LT", "CMP_LE", "CMP_GT", "CMP_GE", "UCMP_LT", "UCMP_LE", "UCMP_GT", "UCMP_GE",
    "CALL", "ALLOCA", "LOAD", "STORE", "JUMP", "BRANCH", "RETURN", "UNREACHABLE",
};
typedef enum HomeKind { REGISTER, SPILL, REMATERIALIZED } HomeKind;
typedef struct Home { HomeKind kind; uint64_t data; uint32_t object_depth; } Home;
typedef struct Instruction { Op op; uint32_t dst, arity, input[ARGS]; uint64_t extra; } Instruction;
typedef struct Block {
    size_t start, end;
    Instruction term;
    Set use, def, in, out;
    bool reachable;
} Block;
typedef struct Program {
    unsigned arguments, values, blocks, frame, saved;
    Home home[VALUES];
    Instruction instr[OPS];
    Block block[BLOCKS];
} Program;
typedef struct Counts { unsigned iterations, reachable, call_live, remat_uses; } Counts;
static const uint8_t arg_reg[ARGS] = {7, 6, 2, 1, 8, 9};
static const uint8_t saved_reg[] = {3, 12, 13, 14, 15};

static bool whitespace(int ch) { return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n'; }

static int next_field(FILE *f) {
    int ch;
    do { ch = fgetc(f); } while (whitespace(ch));
    return ch;
}

static bool token(FILE *f, char s[static 24]) {
    int ch = next_field(f);
    size_t length = 0;
    while (ch != EOF && !whitespace(ch)) {
        if (length == 23 || ch < 33 || ch > 126) return false;
        s[length++] = (char)ch;
        ch = fgetc(f);
    }
    s[length] = '\0';
    return length != 0 && !ferror(f);
}

static bool read_word(FILE *f, uint64_t *out) {
    char s[24];
    return token(f, s) && tv_number(s, out);
}

static bool small(FILE *f, unsigned limit, unsigned *value) {
    uint64_t word;
    if (!read_word(f, &word) || word > limit) return false;
    *value = (unsigned)word;
    return true;
}

static bool eof(FILE *f) {
    return next_field(f) == EOF && feof(f) && !ferror(f);
}

static Op operation(const char *s) {
    for (Op op = ARG; op < OP_COUNT; ++op)
        if (strcmp(names[op], s) == 0) return op;
    return OP_COUNT;
}

static unsigned operands(Op op) {
    if (op == COPY || op == LOAD || op == BRANCH || op == RETURN) return 1;
    if ((op >= ADD && op <= UCMP_GE) || op == STORE) return 2;
    return 0;
}

static bool read_instruction(FILE *f, const Program *p, Instruction *i, bool terminator) {
    char name[24];
    if (!token(f, name) || (i->op = operation(name)) == OP_COUNT ||
        (i->op >= JUMP) != terminator || !small(f, NO_VALUE, &i->dst) ||
        !read_word(f, &i->extra) || !small(f, ARGS, &i->arity)) return false;
    if (terminator || i->op == STORE) {
        if (i->dst != NO_VALUE) return false;
    } else if (i->dst >= p->values) return false;
    if (i->op != CALL && i->arity != operands(i->op)) return false;
    for (unsigned a = 0; a < i->arity; ++a)
        if (!small(f, p->values - 1, &i->input[a])) return false;
    if (i->op == ARG) return i->extra < p->arguments;
    if (i->op == JUMP) return i->extra > 0 && i->extra < p->blocks;
    if (i->op == BRANCH) return i->extra / BLOCKS > 0 && i->extra / BLOCKS < p->blocks &&
                                  i->extra % BLOCKS > 0 && i->extra % BLOCKS < p->blocks;
    if (i->op == ALLOCA) return i->extra > 0 && i->extra <= INT32_MAX && i->extra % 8 == 0;
    if (i->op == CALL) return i->extra > 0 && i->extra <= UINT32_MAX;
    return i->op == CONST || i->extra == 0;
}

static bool read_program(FILE *f, Program *p) {
    char name[24];
    if (!token(f, name)) return false;
    if (strcmp(name, "ra-sysv-v1") != 0 ||
        !small(f, ARGS, &p->arguments) || !small(f, VALUES, &p->values) || p->values == 0 ||
        !small(f, BLOCKS, &p->blocks) || p->blocks == 0) return false;
    size_t used = 0;
    for (unsigned b = 0; b < p->blocks; ++b) {
        Block *block = &p->block[b];
        unsigned count;
        block->start = used;
        if (!small(f, OPS - (unsigned)used, &count)) return false;
        for (unsigned i = 0; i < count; ++i)
            if (!read_instruction(f, p, &p->instr[used++], false)) return false;
        block->end = used;
        if (!read_instruction(f, p, &block->term, true)) return false;
    }
    return eof(f);
}

static bool read_homes(FILE *f, Program *p) {
    char name[24];
    if (!token(f, name) || strcmp(name, "ra-homes-v1") != 0 ||
        !small(f, INT32_MAX, &p->frame) || p->frame % 16 != 0 || !small(f, 31, &p->saved)) return false;
    for (unsigned v = 0; v < p->values; ++v) {
        Home *h = &p->home[v];
        if (!token(f, name) || !read_word(f, &h->data) || !small(f, p->frame, &h->object_depth)) return false;
        if (strcmp(name, "REG") == 0) h->kind = REGISTER;
        else if (strcmp(name, "SPILL") == 0) h->kind = SPILL;
        else if (strcmp(name, "REMAT") == 0) h->kind = REMATERIALIZED;
        else return false;
    }
    return eof(f);
}

static Set bit(unsigned reg) { return (Set)1 << reg; }

static Set uses(const Instruction *i) {
    Set set = 0;
    for (unsigned a = 0; a < i->arity; ++a) set |= bit(i->input[a]);
    return set;
}

static Set definition(const Instruction *i) { return i->dst == NO_VALUE ? 0 : bit(i->dst); }

static unsigned successors(const Block *b, unsigned out[2]) {
    if (b->term.op == JUMP) {
        out[0] = (unsigned)b->term.extra;
        return 1;
    }
    if (b->term.op == BRANCH) {
        out[0] = (unsigned)b->term.extra / BLOCKS;
        out[1] = (unsigned)b->term.extra % BLOCKS;
        return 2;
    }
    return 0;
}

static unsigned infer_liveness(Program *p, Counts *counts) {
    p->block[0].reachable = true;
    bool changed;
    do {
        changed = false;
        for (unsigned b = 0; b < p->blocks; ++b) {
            if (!p->block[b].reachable) continue;
            unsigned edges[2], n = successors(&p->block[b], edges);
            for (unsigned j = 0; j < n; ++j) {
                changed |= !p->block[edges[j]].reachable;
                p->block[edges[j]].reachable = true;
            }
        }
    } while (changed);
    for (unsigned b = 0; b < p->blocks; ++b) {
        Block *block = &p->block[b];
        if (!block->reachable) continue;
        ++counts->reachable;
        for (size_t i = block->start; i < block->end; ++i) {
            block->use |= uses(&p->instr[i]) & ~block->def;
            block->def |= definition(&p->instr[i]);
        }
        block->use |= uses(&block->term) & ~block->def;
    }
    do {
        changed = false;
        for (unsigned b = p->blocks; b > 0; --b) {
            Block *block = &p->block[b - 1];
            if (!block->reachable) continue;
            unsigned edges[2], n = successors(block, edges);
            Set out = 0;
            for (unsigned j = 0; j < n; ++j) out |= p->block[edges[j]].in;
            Set in = block->use | (out & ~block->def);
            changed |= in != block->in;
            block->out = out;
            block->in = in;
        }
        ++counts->iterations;
    } while (changed);
    return p->block[0].in == 0 ? TV_VERIFIED : TV_INVALID;
}

static bool home_ranges(const Program *p) {
    unsigned count = 0;
    for (unsigned r = 0; r < sizeof saved_reg; ++r) count += (p->saved >> r) & 1u;
    uint64_t used = count * 8;
    if (used > p->frame) return false;
    unsigned physical_saved = 0;
    for (unsigned r = 0; r < sizeof saved_reg; ++r)
        if ((p->saved & (1u << r)) != 0) physical_saved |= 1u << saved_reg[r];
    unsigned allowed = (1u << 8) | (1u << 9) | (1u << 10) | (1u << 11) | physical_saved;
    uint64_t extent[VALUES] = {};
    for (unsigned b = 0; b < p->blocks; ++b) {
        for (size_t n = p->block[b].start; n < p->block[b].end; ++n) {
            const Instruction *i = &p->instr[n];
            if (i->op != ALLOCA) continue;
            if (extent[i->dst] != 0) return false;
            extent[i->dst] = i->extra;
        }
    }
    for (unsigned v = 0; v < p->values; ++v) {
        const Home *h = &p->home[v];
        if (h->kind == REGISTER && (h->data >= 16 || (allowed & (1u << h->data)) == 0)) return false;
        if ((h->object_depth == 0) != (extent[v] == 0)) return false;
        if (h->object_depth != 0 && (h->object_depth % 8 != 0 || h->object_depth < used + extent[v])) return false;
        if (h->kind == SPILL && (h->data % 8 != 0 || h->data < used + 8 || h->data > p->frame)) return false;
        for (unsigned w = 0; w < p->values; ++w) {
            const Home *other = &p->home[w];
            if (h->object_depth != 0 && other->object_depth != 0 && v != w &&
                h->object_depth - extent[v] < other->object_depth &&
                other->object_depth - extent[w] < h->object_depth) return false;
            if (h->object_depth != 0 && other->kind == SPILL && other->data >= 8 &&
                h->object_depth - extent[v] < other->data && other->data - 8 < h->object_depth) return false;
        }
    }
    return true;
}

static void equal_transfer(Equality *equal, unsigned values, const Instruction *i) {
    if (i->dst == NO_VALUE) return;
    Set dest = bit(i->dst);
    Set copies = i->op == COPY ? equal->row[i->input[0]] : 0;
    for (unsigned v = 0; v < values; ++v) {
        equal->row[v] &= ~dest;
        if ((copies & bit(v)) != 0) equal->row[v] |= dest;
    }
    equal->row[i->dst] = dest | copies;
}

/* Intersect predecessor facts. Starting at the universal relation computes
 * the greatest fixed point below the entry's reflexive relation. */
static void infer_equalities(const Program *p, Equality entry[BLOCKS]) {
    Equality exit[BLOCKS];
    uint64_t incoming[BLOCKS] = {};
    for (unsigned b = 0; b < p->blocks; ++b) {
        if (!p->block[b].reachable) continue;
        unsigned edges[2], n = successors(&p->block[b], edges);
        for (unsigned j = 0; j < n; ++j) incoming[edges[j]] |= UINT64_C(1) << b;
        for (unsigned v = 0; v < p->values; ++v) {
            entry[b].row[v] = b == 0 ? bit(v) : ~(Set)0;
            exit[b].row[v] = ~(Set)0;
        }
    }
    bool changed;
    do {
        changed = false;
        for (unsigned b = 0; b < p->blocks; ++b) {
            const Block *block = &p->block[b];
            if (!block->reachable) continue;
            for (unsigned pred = 0; pred < p->blocks; ++pred)
                if ((incoming[b] & (UINT64_C(1) << pred)) != 0)
                    for (unsigned v = 0; v < p->values; ++v)
                        entry[b].row[v] &= exit[pred].row[v];
            Equality end = entry[b];
            for (size_t n = block->start; n < block->end; ++n)
                equal_transfer(&end, p->values, &p->instr[n]);
            for (unsigned v = 0; v < p->values; ++v) {
                changed |= exit[b].row[v] != end.row[v];
                exit[b].row[v] = end.row[v];
            }
        }
    } while (changed);
}

static bool separate(const Program *p, Set live, const Equality *equal) {
    for (unsigned v = 0; v < p->values; ++v) {
        if ((live & bit(v)) == 0 || p->home[v].kind == REMATERIALIZED) continue;
        Home h = p->home[v];
        Set distinct = live & ~equal->row[v];
        for (unsigned w = 0; w < v; ++w) {
            if ((distinct & bit(w)) != 0 && p->home[w].kind == h.kind && p->home[w].data == h.data)
                return false;
        }
    }
    return true;
}

static bool calls_preserve(const Program *p, Set across, Counts *counts) {
    for (unsigned v = 0; v < p->values; ++v) {
        if ((across & bit(v)) == 0) continue;
        ++counts->call_live;
        const Home h = p->home[v];
        if (h.kind == REGISTER && h.data >= 8 && h.data <= 11) return false;
    }
    return true;
}

static bool inputs_in_order(const Program *p) {
    unsigned remaining = 0;
    for (unsigned b = 0; b < p->blocks; ++b) {
        bool prefix = b == 0;
        for (size_t n = p->block[b].start; n < p->block[b].end; ++n) {
            const Instruction *i = &p->instr[n];
            if (i->op != ARG) prefix = false;
            else {
                unsigned reg = 1u << arg_reg[i->extra];
                if (!prefix || (remaining & reg) != 0) return false;
                remaining |= reg;
            }
        }
    }
    for (size_t n = p->block[0].start; n < p->block[0].end && p->instr[n].op == ARG; ++n) {
        const Instruction *i = &p->instr[n];
        remaining &= ~(1u << arg_reg[i->extra]);
        Home dst = p->home[i->dst];
        if (dst.kind == REGISTER && (remaining & (1u << dst.data)) != 0) return false;
    }
    return true;
}

static TvStatus allocation(Program *p, Counts *counts) {
    if (!home_ranges(p) || !inputs_in_order(p) || infer_liveness(p, counts) != TV_VERIFIED) return TV_INVALID;
    Equality entry[BLOCKS] = {};
    infer_equalities(p, entry);
    Set literal = 0, used_remat = 0;
    unsigned definitions[VALUES] = {};
    Set objects = 0;
    for (unsigned b = 0; b < p->blocks; ++b) {
        const Block *block = &p->block[b];
        for (size_t n = block->start; n < block->end; ++n) {
            const Instruction *i = &p->instr[n];
            if (i->dst != NO_VALUE) ++definitions[i->dst];
            if (i->op == ALLOCA) objects |= bit(i->dst);
        }
    }
    for (unsigned v = 0; v < p->values; ++v)
        if ((objects & bit(v)) != 0 && definitions[v] != 1) return TV_UNSUPPORTED;
    for (unsigned b = 0; b < p->blocks; ++b) {
        const Block *block = &p->block[b];
        if (!block->reachable) continue;
        if (block->term.op == UNREACHABLE) return TV_UNSUPPORTED;
        if ((uses(&block->term) & objects) != 0) return TV_UNSUPPORTED;
        Set live = block->out | uses(&block->term);
        Set after[OPS];
        for (size_t n = block->end; n > block->start; --n) {
            const Instruction *i = &p->instr[n - 1];
            after[n - 1] = live;
            Set def = definition(i);
            if (i->op == LOAD || i->op == STORE) {
                if ((objects & bit(i->input[0])) == 0 ||
                    (i->op == STORE && (objects & bit(i->input[1])) != 0)) return TV_UNSUPPORTED;
            } else if ((uses(i) & objects) != 0) return TV_UNSUPPORTED;
            if (def != 0 && p->home[i->dst].kind == REMATERIALIZED) {
                if (i->op != CONST || p->home[i->dst].data != i->extra) return TV_INVALID;
                literal |= def;
            }
            Set across = live & ~def;
            if (i->op == CALL && !calls_preserve(p, across | uses(i), counts)) return TV_INVALID;
            live = across | uses(i);
        }
        Equality *equal = &entry[b];
        if (live != block->in || !separate(p, live, equal)) return TV_INVALID;
        used_remat |= block->use;
        for (size_t n = block->start; n < block->end; ++n) {
            const Instruction *i = &p->instr[n];
            equal_transfer(equal, p->values, i);
            if (!separate(p, after[n] | definition(i), equal)) return TV_INVALID;
            used_remat |= uses(i);
        }
        used_remat |= uses(&block->term);
    }
    for (unsigned v = 0; v < p->values; ++v)
        if ((used_remat & bit(v)) != 0 && p->home[v].kind == REMATERIALIZED) {
            if ((literal & bit(v)) == 0) return TV_INVALID;
            ++counts->remat_uses;
        }
    return TV_VERIFIED;
}

static TvStatus affine_result(const Program *p, TvAffine *result) {
    if (p->blocks != 1 || p->arguments > TV_ARGUMENTS || p->block[0].term.op != RETURN) return TV_UNSUPPORTED;
    TvAffine values[VALUES] = {};
    for (size_t n = 0; n < p->block[0].end; ++n) {
        const Instruction *i = &p->instr[n];
        TvAffine value = {};
        switch (i->op) {
            case ARG: value.coefficient[i->extra] = 1; break;
            case CONST: value.constant = i->extra; break;
            case COPY: value = values[i->input[0]]; break;
            case ADD: value = tv_add(values[i->input[0]], values[i->input[1]]); break;
            case SUB: value = tv_add(values[i->input[0]], tv_scale(values[i->input[1]], UINT64_MAX)); break;
            default: return TV_UNSUPPORTED;
        }
        values[i->dst] = value;
    }
    *result = values[p->block[0].term.input[0]];
    return TV_VERIFIED;
}

static TvStatus check(const char *dir, bool machine) {
    char before[EVIDENCE_PATH_CAPACITY], after[EVIDENCE_PATH_CAPACITY], homes[EVIDENCE_PATH_CAPACITY];
    if (!evidence_path(before, sizeof before, dir, "before-allocation.lir") ||
        !evidence_path(after, sizeof after, dir, "after-allocation.lir") ||
        !evidence_path(homes, sizeof homes, dir, "allocation.homes") ||
        !evidence_same_file(before, after)) return TV_INVALID;
    FILE *file = fopen(after, "r");
    if (file == nullptr) return TV_INVALID;
    char marker[24];
    const bool unsupported = token(file, marker) && strcmp(marker, "UNSUPPORTED") == 0 && eof(file);
    if (unsupported) {
        bool closed = fclose(file) == 0;
        return closed ? TV_UNSUPPORTED : TV_INVALID;
    }
    rewind(file);
    Program p = {};
    bool valid = read_program(file, &p);
    if (fclose(file) != 0 || !valid) return TV_INVALID;
    file = fopen(homes, "r");
    if (file == nullptr) return TV_INVALID;
    valid = read_homes(file, &p);
    if (fclose(file) != 0 || !valid) return TV_INVALID;
    Counts counts = {};
    TvStatus status = allocation(&p, &counts);
    if (status != TV_VERIFIED) return status;
    if (machine) {
        TvAffine expected;
        status = affine_result(&p, &expected);
        if (status != TV_VERIFIED) return status;
        status = tv_x86_image(dir, p.arguments, expected, false);
        if (status != TV_VERIFIED) return status;
    }
    printf("PASS allocation %u reachable blocks, %u fixed-point rounds, %u call obligations, %u rematerialized values%s\n",
           counts.reachable, counts.iterations, counts.call_live, counts.remat_uses,
           machine ? ", linked x86-64 Word64 result" : "");
    return TV_VERIFIED;
}

int main(int argc, char **argv) {
    if (argc == 6 && strcmp(argv[1], "--bundle") == 0) {
        if (strcmp(argv[5], "unbound") == 0) return TV_INVALID;
        if (!allocation_evidence(argv[2], argv[3], argv[4], argv[5], false)) return TV_INVALID;
        static const char *const cases[] = {"affine", "pressure", "counter", "relay"};
        for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
            char dir[EVIDENCE_PATH_CAPACITY];
            if (!evidence_path(dir, sizeof dir, argv[2], cases[i])) return TV_INVALID;
            TvStatus wanted = i == 3 ? TV_UNSUPPORTED : TV_VERIFIED;
            if (check(dir, i == 0) != wanted) return TV_INVALID;
        }
        puts("PASS commit-bound allocation manifest and expected subject outcomes");
        return TV_VERIFIED;
    }
    if (argc != 2 && (argc != 3 || strcmp(argv[2], "--machine") != 0)) return TV_INVALID;
    TvStatus status = check(argv[1], argc == 3);
    if (status == TV_UNSUPPORTED) puts("UNSUPPORTED allocation or machine fragment");
    else if (status == TV_INVALID) fputs("REJECT allocation evidence or linked behavior\n", stderr);
    return status;
}
