#include "lir_witness.h"
#include "core.h"
#include "evidence.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

enum { REGISTER_LIMIT = 128, WORD_BYTES = 4, MEM_BYTES = CORE_CELL_COUNT * WORD_BYTES };
typedef enum Kind { UNSET, NUMBER, ADDRESS } Kind;
typedef struct Register { Kind kind; uint64_t value; } Register;
typedef struct Witness {
    Register registers[REGISTER_LIMIT];
    uint32_t cells[CORE_CELL_COUNT];
    unsigned initialized;
    bool allocated;
} Witness;

static bool define(Witness *witness, uint64_t id, Register value) {
    if (id >= REGISTER_LIMIT || witness->registers[id].kind != UNSET) return false;
    witness->registers[id] = value;
    return true;
}

static bool execute(Witness *w, const char *line) {
    char op[20], extra;
    uint64_t dst, a, b, imm;
    unsigned width, dead;
    if (sscanf(line, "%19s dst=%10" SCNu64 " a=%10" SCNu64 " b=%10" SCNu64
               " imm=%19" SCNu64 " width=%2u dead=%1u %c", op, &dst, &a, &b, &imm, &width, &dead, &extra) != 7 ||
        dead > 1) return false;
    /* In this witness the projection permits dead scalar constants only. */
    if (dead) return strcmp(op, "CONST") == 0;
    if (strcmp(op, "ALLOCA") == 0) {
        if (w->allocated || imm != MEM_BYTES || width != 8) return false;
        w->allocated = true;
        return define(w, dst, (Register){ ADDRESS, 0 });
    }
    if (strcmp(op, "CONST") == 0)
        return define(w, dst, (Register){ NUMBER, imm });
    if (a >= REGISTER_LIMIT) return false;
    if (w->registers[a].kind == NUMBER) {
        if (b >= REGISTER_LIMIT || w->registers[b].kind != NUMBER || imm != 0 || width != 0) return false;
        const uint64_t left = w->registers[a].value, right = w->registers[b].value;
        if (strcmp(op, "ADD") == 0) return define(w, dst, (Register){ NUMBER, left + right });
        if (right >= 64) return false;
        if (strcmp(op, "SHL") == 0) return define(w, dst, (Register){ NUMBER, left << right });
        if (strcmp(op, "SHR") == 0) return define(w, dst, (Register){ NUMBER, left >> right });
        return false;
    }
    if (w->registers[a].kind != ADDRESS) return false;
    const uint64_t off = w->registers[a].value;
    if (strcmp(op, "ADD") == 0) {
        if (b >= REGISTER_LIMIT || w->registers[b].kind != NUMBER ||
            w->registers[b].value > MEM_BYTES - off) return false;
        return define(w, dst, (Register){ ADDRESS, off + w->registers[b].value });
    }
    if (imm != 0 || width != WORD_BYTES || off % WORD_BYTES != 0 || off > MEM_BYTES - WORD_BYTES) return false;
    const size_t cell = (size_t)(off / WORD_BYTES);
    if (strcmp(op, "STORE") == 0) {
        if (b >= REGISTER_LIMIT || w->registers[b].kind != NUMBER || w->registers[b].value > UINT32_MAX) return false;
        w->cells[cell] = (uint32_t)w->registers[b].value;
        w->initialized |= 1u << cell;
        return true;
    }
    return strcmp(op, "LOAD") == 0 && (w->initialized & (1u << cell)) != 0 &&
           define(w, dst, (Register){ NUMBER, w->cells[cell] });
}

static FILE *artifact(const char *dir, const char *name) {
    char path[EVIDENCE_PATH_CAPACITY];
    return evidence_path(path, sizeof path, dir, name) ? fopen(path, "r") : nullptr;
}

static bool source_subject(const char *dir, uint32_t cells[CORE_CELL_COUNT], uint32_t operands[2]) {
    FILE *source = artifact(dir, "source.sc");
    if (source == nullptr) return false;
    uint64_t words[CORE_CELL_COUNT], left, right;
    char probe[192], main[64], canonical[sizeof probe];
    bool ok = fgets(probe, sizeof probe, source) != nullptr && fgets(main, sizeof main, source) != nullptr &&
              strcmp(main, "int main(void) { return (int)probe(); }\n") == 0 &&
              fgetc(source) == EOF && !ferror(source);
    if (fclose(source) != 0 || !ok) return false;
    if (sscanf(probe, "unsigned probe(void) { unsigned cells[3] = {%10" SCNu64 "u, %10" SCNu64
                      "u, %10" SCNu64 "u}; return cells[%10" SCNu64 "u + %10" SCNu64 "u]; }",
               &words[0], &words[1], &words[2], &left, &right) != 5 ||
        left > UINT32_MAX || right > UINT32_MAX) return false;
    for (size_t cell = 0; cell < CORE_CELL_COUNT; ++cell) {
        if (words[cell] > UINT32_MAX) return false;
        cells[cell] = (uint32_t)words[cell];
    }
    operands[0] = (uint32_t)left;
    operands[1] = (uint32_t)right;
    const int length = snprintf(canonical, sizeof canonical,
                                "unsigned probe(void) { unsigned cells[3] = {%" PRIu32 "u, %" PRIu32
                                "u, %" PRIu32 "u}; return cells[%" PRIu32 "u + %" PRIu32 "u]; }\n",
                                cells[0], cells[1], cells[2], operands[0], operands[1]);
    return length > 0 && (size_t)length < sizeof canonical && strcmp(probe, canonical) == 0;
}

static bool subject(const char *dir, const RefProof *proof, uint32_t cells[CORE_CELL_COUNT], uint32_t *expected) {
    uint32_t operands[2];
    if (!source_subject(dir, cells, operands)) return false;
    FILE *ast = artifact(dir, "typed-ast.txt");
    if (ast == nullptr) return false;
    uintmax_t words[CORE_CELL_COUNT], left, right;
    char extra;
    const int read = fscanf(ast, "probe() -> Word\ncells[3] = %10ju %10ju %10ju\n"
                                 "read(add(%10ju, %10ju)) bounds_elided=1 %c",
                            &words[0], &words[1], &words[2], &left, &right, &extra);
    if (fclose(ast) != 0 || read != 5 || left != operands[0] || right != operands[1]) return false;
    for (size_t cell = 0; cell < CORE_CELL_COUNT; ++cell) {
        if (words[cell] != cells[cell]) return false;
    }
    const RefTerm source = proof->terms[proof->source], target = proof->terms[proof->target];
    if (source.symbol.op != READ || target.symbol.op != READ || !target.unchecked ||
        proof->input.low != 0 || proof->input.high != UINT32_MAX) return false;
    const Symbol add = proof->terms[source.symbol.first].symbol, folded = proof->terms[target.symbol.first].symbol;
    if (add.op != ADD || folded.op != LITERAL) return false;
    const Symbol a = proof->terms[add.first].symbol, b = proof->terms[add.second].symbol;
    const uint32_t index = (uint32_t)(left + right);
    if (a.op != LITERAL || b.op != LITERAL || a.literal != left || b.literal != right ||
        index >= CORE_CELL_COUNT || folded.literal != index) return false;
    *expected = cells[index];
    return true;
}

static bool check_projection(const char *dir, const char *name, const uint32_t cells[CORE_CELL_COUNT],
                             uint32_t expected) {
    FILE *lir = artifact(dir, name);
    if (lir == nullptr) return false;

    Witness w = {};
    uint64_t ret = REGISTER_LIMIT;
    char line[180];
    bool ok = fgets(line, sizeof line, lir) != nullptr && strcmp(line, "function 0\n") == 0 &&
              fgets(line, sizeof line, lir) != nullptr && strcmp(line, "block 0\n") == 0;
    while (ok && fgets(line, sizeof line, lir) != nullptr) {
        if (strncmp(line, "term ", 5) == 0) {
            char extra;
            ok = sscanf(line, "term 3 cond=0 goto=0 else=0 ret=%10" SCNu64 " %c", &ret, &extra) == 1;
            /* A second block would extend the interpreted probe function. */
            ok = ok && fgets(line, sizeof line, lir) != nullptr && strcmp(line, "function 1\n") == 0;
            break;
        }
        ok = execute(&w, line);
    }
    const bool closed = fclose(lir) == 0;
    return closed && ok && ret < REGISTER_LIMIT && w.registers[ret].kind == NUMBER &&
           w.registers[ret].value == expected && w.initialized == (1u << CORE_CELL_COUNT) - 1u &&
           memcmp(cells, w.cells, sizeof w.cells) == 0;
}

bool check_lir_witness(const char *dir, const RefProof *proof) {
    uint32_t cells[CORE_CELL_COUNT], expected;
    return subject(dir, proof, cells, &expected) &&
           check_projection(dir, "lowered-lir.txt", cells, expected) &&
           check_projection(dir, "optimized-lir.txt", cells, expected);
}
