#include <limits.h>
#include <stdio.h>
#include <string.h>

static_assert(CHAR_BIT == 8);
static_assert(UINT_MAX == 4294967295ULL);
static_assert('0' == 48 && '9' == 57);

#include "translation_input.h"

static bool space(char byte) {
    return byte == ' ' || byte == '\t' || byte == '\n' ||
           byte == '\r' || byte == '\f' || byte == '\v';
}

bool tv_split_record(char *line, TvFields *fields) {
    fields->count = 0;
    for (;;) {
        while (space(*line)) ++line;
        if (*line == '\0') return true;
        if (fields->count == TV_FIELDS) return false;
        fields->part[fields->count++] = line;
        while (*line != '\0' && !space(*line)) ++line;
        if (*line == '\0') return true;
        *line++ = '\0';
    }
}

bool tv_number(const char *text, uint64_t *value) {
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

TvOpcode tv_opcode(const char *text) {
    static const char *const names[] = {
        "ARG", "CONST", "SLOT", "COPY", "LOAD", "STORE", "ADD", "SUB", "MUL", "SHL", "SHR",
        "RET", "TRAP", "UNSUPPORTED",
    };
    static_assert(sizeof names / sizeof names[0] == TV_UNKNOWN_OP);
    for (unsigned i = 0; i < TV_UNKNOWN_OP; ++i)
        if (strcmp(text, names[i]) == 0) return (TvOpcode)i;
    return TV_UNKNOWN_OP;
}

bool tv_slot_index(unsigned base, unsigned length, unsigned offset, unsigned *index) {
    if (offset % TV_WORD_BYTES != 0 || offset / TV_WORD_BYTES >= length) return false;
    *index = base + offset / TV_WORD_BYTES;
    return true;
}

bool tv_slot_displace(unsigned length, unsigned offset, uint64_t displacement, unsigned *next) {
    if (displacement > length * TV_WORD_BYTES - offset) return false;
    *next = offset + (unsigned)displacement;
    return true;
}

bool tv_slot_allocate(unsigned allocated, uint64_t words, unsigned *next) {
    if (words == 0 || words > TV_LOCAL_WORDS - allocated) return false;
    *next = allocated + (unsigned)words;
    return true;
}

TvStatus tv_eval_word(TvOpcode op, TvAffine left, TvAffine right, TvAffine *value) {
    switch (op) {
        case TV_ADD:
            *value = tv_add(left, right);
            return TV_VERIFIED;
        case TV_SUB:
            *value = tv_add(left, tv_scale(right, UINT64_MAX));
            return TV_VERIFIED;
        case TV_MUL:
            if (tv_constant(right)) {
                *value = tv_scale(left, right.constant);
                return TV_VERIFIED;
            }
            if (tv_constant(left)) {
                *value = tv_scale(right, left.constant);
                return TV_VERIFIED;
            }
            return TV_UNSUPPORTED;
        case TV_SHL:
            if (!tv_constant(right) || right.constant >= 64) return TV_UNSUPPORTED;
            *value = tv_scale(left, (uint64_t)1 << right.constant);
            return TV_VERIFIED;
        case TV_SHR:
            if (!tv_constant(right) || right.constant >= 64 || !tv_constant(left)) return TV_UNSUPPORTED;
            *value = (TvAffine){ .constant = left.constant >> right.constant };
            return TV_VERIFIED;
        default:
            return TV_UNSUPPORTED;
    }
}

enum TvReaderLimits { INSTRUCTION_LIMIT = 1024, LINE_LIMIT = 192 };

typedef enum Kind { UNDEFINED, WORD, ADDRESS } Kind;

typedef struct Register {
    TvAffine value;
    Kind kind;
    unsigned base, length, offset;
} Register;

typedef struct Machine {
    Register reg[TV_REGISTER_LIMIT];
    TvAffine local[TV_LOCAL_WORDS];
    bool initialized[TV_LOCAL_WORDS];
    unsigned vregs, arguments, captured, allocated;
} Machine;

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
    return tv_slot_index(address.base, address.length, address.offset, index);
}

static TvStatus evaluate(Machine *m, TvOpcode op, const uint64_t v[3]) {
    const uint64_t dst = v[0], a = v[1], b = v[2];
    Register result = { .kind = WORD };
    if (op == TV_ARG) {
        if (a >= m->arguments || b != 0) return TV_INVALID;
        if ((m->captured & (1u << a)) != 0) return TV_INVALID;
        result.value.coefficient[a] = 1;
        m->captured |= 1u << a;
    } else if (op == TV_CONST) {
        if (b != 0) return TV_INVALID;
        result.value.constant = a;
    } else if (op == TV_SLOT) {
        if (a == 0 || b != 0 || dst >= m->vregs) return TV_INVALID;
        unsigned next;
        if (!tv_slot_allocate(m->allocated, a, &next)) return TV_UNSUPPORTED;
        result = (Register){ .kind = ADDRESS, .base = m->allocated, .length = (unsigned)a };
        m->allocated = next;
    } else if (op == TV_COPY) {
        if (a >= m->vregs || m->reg[a].kind == UNDEFINED || b != 0) return TV_INVALID;
        result = m->reg[a];
    } else if (op == TV_LOAD) {
        unsigned index;
        if (b != 0 || !local_index(m, a, &index) || !m->initialized[index]) return TV_INVALID;
        result.value = m->local[index];
    } else if (op == TV_STORE) {
        unsigned index;
        if (b != 0 || !word(m, a) || !local_index(m, dst, &index)) return TV_INVALID;
        m->local[index] = m->reg[a].value;
        m->initialized[index] = true;
        return TV_VERIFIED;
    } else if (op == TV_ADD && a < m->vregs && m->reg[a].kind == ADDRESS) {
        if (!word(m, b)) return TV_INVALID;
        const TvAffine displacement = m->reg[b].value;
        if (!tv_constant(displacement)) return TV_UNSUPPORTED;
        result = m->reg[a];
        if (!tv_slot_displace(result.length, result.offset, displacement.constant, &result.offset))
            return TV_INVALID;
    } else if (op == TV_ADD || op == TV_SUB || op == TV_MUL || op == TV_SHL || op == TV_SHR) {
        if (!word(m, a) || !word(m, b)) return TV_INVALID;
        const TvStatus status = tv_eval_word(op, m->reg[a].value, m->reg[b].value, &result.value);
        if (status != TV_VERIFIED) return status;
    } else {
        return TV_UNSUPPORTED;
    }
    return define(m, dst, result) ? TV_VERIFIED : TV_INVALID;
}

static TvStatus observe(FILE *input, TvObservation *observation) {
    char line[LINE_LIMIT];
    if (fgets(line, sizeof line, input) == nullptr) return TV_INVALID;
    if (strcmp(line, "unsupported\n") == 0) return fgetc(input) == EOF && !ferror(input) ? TV_UNSUPPORTED : TV_INVALID;
    TvFields fields;
    if (line[0] != 't' || strchr(line, '\n') == nullptr || !tv_split_record(line, &fields) ||
        fields.count != 5 || strcmp(fields.part[0], "tv-lir-v1") != 0) return TV_INVALID;
    if (strcmp(fields.part[1], "x86_64-linux-gnu") != 0 || strcmp(fields.part[2], "first-fold") != 0)
        return TV_UNSUPPORTED;
    uint64_t n, r;
    if (!tv_number(fields.part[3], &n) || !tv_number(fields.part[4], &r) || r == 0) return TV_INVALID;
    if (n > TV_ARGUMENTS || r > TV_REGISTER_LIMIT) return TV_UNSUPPORTED;
    Machine m = { .arguments = (unsigned)n, .vregs = (unsigned)r };
    for (unsigned i = 0; i < INSTRUCTION_LIMIT; ++i) {
        if (fgets(line, sizeof line, input) == nullptr || strchr(line, '\n') == nullptr) return TV_INVALID;
        if (!tv_split_record(line, &fields) || fields.count == 0 || fields.count > 4) return TV_INVALID;
        const TvOpcode op = tv_opcode(fields.part[0]);
        if (op == TV_UNSUPPORTED_OP) return TV_UNSUPPORTED;
        if (op == TV_TRAP || op == TV_RET) {
            observation->trapped = op == TV_TRAP;
            observation->arguments = m.arguments;
            if (observation->trapped) {
                if (fields.count != 1) return TV_INVALID;
            } else {
                uint64_t id;
                if (fields.count != 2 || !tv_number(fields.part[1], &id) || !word(&m, id)) return TV_INVALID;
                observation->value = m.reg[id].value;
            }
            return fgetc(input) == EOF && !ferror(input) ? TV_VERIFIED : TV_INVALID;
        }
        uint64_t v[3];
        if (fields.count != 4) return TV_INVALID;
        for (unsigned j = 0; j < 3; ++j) if (!tv_number(fields.part[j + 1], &v[j])) return TV_INVALID;
        const TvStatus status = evaluate(&m, op, v);
        if (status != TV_VERIFIED) return status;
    }
    return TV_UNSUPPORTED;
}

static TvStatus read_observation(const char *path, TvObservation *out) {
    FILE *file = fopen(path, "r");
    if (file == nullptr) return TV_INVALID;
    const TvStatus status = observe(file, out);
    return fclose(file) == 0 ? status : TV_INVALID;
}

TvStatus tv_lir_pair(const char *before, const char *after, TvPair *pair) {
    *pair = (TvPair){};
    pair->first = read_observation(before, &pair->before);
    pair->second = read_observation(after, &pair->after);
    return tv_translation_decision(pair->first, pair->second, pair->before, pair->after);
}
