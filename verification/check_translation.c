#include "evidence.h"
#include "translation_model.h"
#include "translation_x86.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

enum { REGISTER_LIMIT = 256, INSTRUCTION_LIMIT = 1024, LINE_LIMIT = 192, LOCAL_WORDS = 256, WORD_BYTES = 8 };

typedef enum Status { VERIFIED, INVALID, UNSUPPORTED } Status;
typedef enum Kind { UNDEFINED, WORD, ADDRESS } Kind;

typedef struct Register {
    TvAffine value;
    Kind kind;
    unsigned base, length, offset;
} Register;

typedef struct Machine {
    Register reg[REGISTER_LIMIT];
    TvAffine local[LOCAL_WORDS];
    bool initialized[LOCAL_WORDS];
    unsigned vregs, arguments, captured, allocated;
} Machine;

typedef struct Observation {
    TvAffine value;
    unsigned arguments;
    bool trapped;
} Observation;

static bool define(Machine *m, uint64_t dst, Register value) {
    if (dst >= m->vregs || m->reg[dst].kind != UNDEFINED) return false;
    m->reg[dst] = value;
    return true;
}

static bool word(const Machine *m, uint64_t id) {
    return id < m->vregs && m->reg[id].kind == WORD;
}

static bool local_index(const Machine *m, uint64_t id, unsigned *index) {
    if (id >= m->vregs || m->reg[id].kind != ADDRESS) return false;
    const Register address = m->reg[id];
    if (address.offset % WORD_BYTES != 0 || address.offset / WORD_BYTES >= address.length) return false;
    *index = address.base + address.offset / WORD_BYTES;
    return true;
}

/* Decode canonical unsigned decimal without accepting signs, scanf overflow,
 * or a partially consumed token. */
static bool number(const char *text, uint64_t *value) {
    if (*text == '\0' || (text[0] == '0' && text[1] != '\0')) return false;
    uint64_t out = 0;
    for (; *text != '\0'; ++text) {
        if (*text < '0' || *text > '9') return false;
        const unsigned digit = (unsigned)(*text - '0');
        if (out > (UINT64_MAX - digit) / 10) return false;
        out = out * 10 + digit;
    }
    *value = out;
    return true;
}

static Status evaluate(Machine *m, const char *op, const uint64_t v[3]) {
    const uint64_t dst = v[0], a = v[1], b = v[2];
    Register result = { .kind = WORD };
    if (strcmp(op, "ARG") == 0) {
        if (a >= m->arguments || b != 0) return INVALID;
        if ((m->captured & (1u << a)) != 0) return INVALID;
        result.value.coefficient[a] = 1;
        m->captured |= 1u << a;
    } else if (strcmp(op, "CONST") == 0) {
        if (b != 0) return INVALID;
        result.value.constant = a;
    } else if (strcmp(op, "SLOT") == 0) {
        if (a == 0 || b != 0 || dst >= m->vregs) return INVALID;
        if (a > LOCAL_WORDS - m->allocated) return UNSUPPORTED;
        result = (Register){ .kind = ADDRESS, .base = m->allocated, .length = (unsigned)a };
        m->allocated += (unsigned)a;
    } else if (strcmp(op, "COPY") == 0) {
        if (a >= m->vregs || m->reg[a].kind == UNDEFINED || b != 0) return INVALID;
        result = m->reg[a];
    } else if (strcmp(op, "LOAD") == 0) {
        unsigned index;
        if (b != 0 || !local_index(m, a, &index) || !m->initialized[index]) return INVALID;
        result.value = m->local[index];
    } else if (strcmp(op, "STORE") == 0) {
        unsigned index;
        if (b != 0 || !word(m, a) || !local_index(m, dst, &index)) return INVALID;
        m->local[index] = m->reg[a].value;
        m->initialized[index] = true;
        return VERIFIED;
    } else if (strcmp(op, "ADD") == 0 && a < m->vregs && m->reg[a].kind == ADDRESS) {
        if (!word(m, b)) return INVALID;
        const TvAffine displacement = m->reg[b].value;
        if (!tv_constant(displacement)) return UNSUPPORTED;
        result = m->reg[a];
        if (displacement.constant > result.length * WORD_BYTES - result.offset) return INVALID;
        result.offset += (unsigned)displacement.constant;
    } else if (strcmp(op, "ADD") == 0 || strcmp(op, "SUB") == 0 ||
               strcmp(op, "MUL") == 0 || strcmp(op, "SHL") == 0 || strcmp(op, "SHR") == 0) {
        if (!word(m, a) || !word(m, b)) return INVALID;
        const TvAffine left = m->reg[a].value, right = m->reg[b].value;
        if (strcmp(op, "ADD") == 0) result.value = tv_add(left, right);
        else if (strcmp(op, "SUB") == 0) result.value = tv_add(left, tv_scale(right, UINT64_MAX));
        else if (strcmp(op, "MUL") == 0) {
            if (tv_constant(right)) result.value = tv_scale(left, right.constant);
            else if (tv_constant(left)) result.value = tv_scale(right, left.constant);
            else return UNSUPPORTED;
        } else {
            if (!tv_constant(right) || right.constant >= 64) return UNSUPPORTED;
            if (strcmp(op, "SHL") == 0) result.value = tv_scale(left, UINT64_C(1) << right.constant);
            else {
                if (!tv_constant(left)) return UNSUPPORTED;
                result.value.constant = left.constant >> right.constant;
            }
        }
    } else {
        return UNSUPPORTED;
    }
    return define(m, dst, result) ? VERIFIED : INVALID;
}

static Status observe(FILE *input, Observation *observation) {
    char line[LINE_LIMIT];
    if (fgets(line, sizeof line, input) == nullptr) return INVALID;
    if (strcmp(line, "unsupported\n") == 0) return fgetc(input) == EOF && !ferror(input) ? UNSUPPORTED : INVALID;
    char target[40], stage[24], args[24], vregs[24], extra;
    if (sscanf(line, "tv-lir-v1 %39s %23s %23s %23s %c", target, stage, args, vregs, &extra) != 4 ||
        strchr(line, '\n') == nullptr) return INVALID;
    if (strcmp(target, "x86_64-linux-gnu") != 0 || strcmp(stage, "first-fold") != 0) return UNSUPPORTED;
    uint64_t n, r;
    if (!number(args, &n) || !number(vregs, &r) || r == 0) return INVALID;
    if (n > TV_ARGUMENTS || r > REGISTER_LIMIT) return UNSUPPORTED;
    Machine m = { .arguments = (unsigned)n, .vregs = (unsigned)r };
    for (unsigned i = 0; i < INSTRUCTION_LIMIT; ++i) {
        if (fgets(line, sizeof line, input) == nullptr || strchr(line, '\n') == nullptr) return INVALID;
        char op[20], token[3][24];
        const int fields = sscanf(line, "%19s %23s %23s %23s %c", op, token[0], token[1], token[2], &extra);
        if (fields <= 0 || fields > 4) return INVALID;
        if (strcmp(op, "UNSUPPORTED") == 0) return UNSUPPORTED;
        if (strcmp(op, "TRAP") == 0 || strcmp(op, "RET") == 0) {
            observation->trapped = strcmp(op, "TRAP") == 0;
            observation->arguments = m.arguments;
            if (observation->trapped) {
                if (fields != 1) return INVALID;
            } else {
                uint64_t id;
                if (fields != 2 || !number(token[0], &id) || !word(&m, id)) return INVALID;
                observation->value = m.reg[id].value;
            }
            return fgetc(input) == EOF && !ferror(input) ? VERIFIED : INVALID;
        }
        uint64_t v[3];
        if (fields != 4) return INVALID;
        for (unsigned j = 0; j < 3; ++j) if (!number(token[j], &v[j])) return INVALID;
        const Status status = evaluate(&m, op, v);
        if (status != VERIFIED) return status;
    }
    return UNSUPPORTED;
}

static Status read_observation(const char *path, Observation *out) {
    FILE *file = fopen(path, "r");
    if (file == nullptr) return INVALID;
    const Status status = observe(file, out);
    return fclose(file) == 0 ? status : INVALID;
}

static bool check_interface(const char *directory, unsigned arguments) {
    char path[EVIDENCE_PATH_CAPACITY], function[64], count[24], word_type[16], extra;
    if (!evidence_path(path, sizeof path, directory, "typed-interface.txt")) return false;
    FILE *file = fopen(path, "r");
    if (file == nullptr) return false;
    uint64_t n;
    const bool valid = fscanf(file, "tv-interface-v1 %63s %23s %15s %c", function, count, word_type, &extra) == 3 &&
                       feof(file) && !ferror(file) && strcmp(word_type, "word64") == 0 &&
                       number(count, &n) && n == arguments;
    return fclose(file) == 0 && valid;
}

static int check(const char *before, const char *after, const char *directory, bool machine) {
    Observation a = {}, b = {};
    const Status first = read_observation(before, &a), second = read_observation(after, &b);
    if (first == INVALID || second == INVALID) {
        fputs("INVALID translation artifact\n", stderr);
        return INVALID;
    }
    if (first == UNSUPPORTED || second == UNSUPPORTED) {
        puts("UNSUPPORTED translation fragment");
        return UNSUPPORTED;
    }
    if (a.arguments != b.arguments || a.trapped != b.trapped ||
        (!a.trapped && !tv_same(a.value, b.value))) {
        fputs("REJECT translation changes observable behavior\n", stderr);
        return INVALID;
    }
    if (directory != nullptr && !check_interface(directory, a.arguments)) {
        fputs("INVALID typed interface for translation\n", stderr);
        return INVALID;
    }
    if (machine) {
        const TvStatus status = tv_x86_image(directory, b.arguments, b.value, b.trapped);
        if (status == TV_UNSUPPORTED) puts("UNSUPPORTED x86-64 instruction fragment");
        else if (status == TV_INVALID) fputs("REJECT x86-64 artifact or observable behavior\n", stderr);
        else printf("PASS linked x86-64 image correspondence for %u symbolic Word64 arguments\n", b.arguments);
        return status;
    }
    printf("PASS translation for all Word64 assignments to %u symbolic arguments (%s)\n",
           a.arguments, a.trapped ? "trap preserved" : "return preserved");
    return VERIFIED;
}

int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "--x86-self-test") == 0) {
        if (!tv_x86_self_test()) return INVALID;
        puts("PASS x86 model tests: zero flag, branch, trap, unknown opcode and protected caller stack");
        return VERIFIED;
    }
    if (argc == 3) return check(argv[1], argv[2], nullptr, false);
    const bool machine = argc == 6 && strcmp(argv[1], "--machine") == 0;
    if (argc == 6 && (machine || strcmp(argv[1], "--bundle") == 0)) {
        char before[EVIDENCE_PATH_CAPACITY], after[EVIDENCE_PATH_CAPACITY];
        if (!translation_evidence_verify(argv[2], argv[3], argv[4], argv[5]) ||
            !evidence_path(before, sizeof before, argv[2], "before.lir") ||
            !evidence_path(after, sizeof after, argv[2], "after.lir")) {
            fputs("INVALID translation evidence identity\n", stderr);
            return INVALID;
        }
        return check(before, after, argv[2], machine);
    }
    fputs("usage: check_translation BEFORE AFTER | --bundle DIR COMPILER PRODUCER SOURCE_COMMIT\n"
          "       check_translation --machine DIR COMPILER PRODUCER SOURCE_COMMIT\n", stderr);
    return INVALID;
}
