#include "refinement.h"
#include "evidence.h"
#include "lir_witness.h"

#include <ctype.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* One versioned, bounded decimal record. Parse into uintmax_t before
 * conversion and validate the range of every field in its destination type. */
static bool number(FILE *file, uintmax_t limit, uintmax_t *value) {
    int next;
    do next = fgetc(file); while (isspace(next));
    if (next < '0' || next > '9') return false;
    uintmax_t result = 0;
    unsigned digits = 0;
    do {
        const unsigned digit = (unsigned)(next - '0');
        if (++digits > 20) return false;
        if (digit > limit || result > (limit - digit) / 10) return false;
        result = result * 10 + digit;
        next = fgetc(file);
    } while (next >= '0' && next <= '9');
    if (next != EOF && !isspace(next)) return false;
    *value = result;
    return true;
}

static bool record(FILE *file, const uintmax_t *limits, uintmax_t *values, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        if (!number(file, limits[i], &values[i])) return false;
    }
    return true;
}

static bool load(FILE *file, RefProof *proof) {
    uintmax_t v[8];
    static const uintmax_t header[] = { 1, REF_MAX_TERMS, REF_MAX_STEPS, SIZE_MAX, SIZE_MAX, UINT32_MAX, UINT32_MAX };
    if (!record(file, header, v, 7) || v[0] != 1) return false;
    proof->term_count = v[1];
    proof->step_count = v[2];
    proof->source = v[3];
    proof->target = v[4];
    proof->input = (Interval){ (uint32_t)v[5], (uint32_t)v[6] };
    for (size_t i = 0; i < proof->term_count; ++i) {
        static const uintmax_t term[] = { IF_ZERO, UINT32_MAX, SIZE_MAX, SIZE_MAX, SIZE_MAX, 1, UINT32_MAX, UINT32_MAX };
        if (!record(file, term, v, 8)) return false;
        proof->terms[i] = (RefTerm){ { (CoreOp)v[0], (uint32_t)v[1], v[2], v[3], v[4] }, v[5] != 0 };
        proof->ranges[i] = (ProofStep){ (CoreOp)v[0], { (uint32_t)v[6], (uint32_t)v[7] } };
    }
    for (size_t i = 0; i < proof->step_count; ++i) {
        static const uintmax_t step[] = { REF_BOUNDS, SIZE_MAX, SIZE_MAX, SIZE_MAX, SIZE_MAX, SIZE_MAX };
        if (!record(file, step, v, 6)) return false;
        proof->steps[i] = (RefStep){ (RefRule)v[0], v[1], v[2], v[3], v[4], v[5] };
    }
    char extra[2];
    return fscanf(file, "%1s", extra) == EOF && !ferror(file);
}

int main(int argc, char **argv) {
    char bound_path[EVIDENCE_PATH_CAPACITY];
    const char *certificate = nullptr;
    if (argc == 2) {
        certificate = argv[1];
    } else if (argc == 5 && strcmp(argv[1], "--bundle") == 0) {
        if (!evidence_verify(argv[2], argv[3], argv[4]) ||
            !evidence_path(bound_path, sizeof bound_path, argv[2], "accepted")) {
            fputs("refinement artifact mismatch\n", stderr);
            return 1;
        }
        certificate = bound_path;
    } else {
        fputs("usage: check_refinement CERTIFICATE | --bundle DIRECTORY COMPILER PRODUCER\n", stderr);
        return 2;
    }
    FILE *file = fopen(certificate, "r");
    if (file == nullptr) return 2;
    RefProof proof = {};
    const bool parsed = load(file, &proof);
    if (fclose(file) != 0 || !parsed) {
        fputs("invalid refinement record\n", stderr);
        return 2;
    }
    if (!ref_check(&proof)) {
        fputs("refinement rejected\n", stderr);
        return 1;
    }
    if (argc == 5 && !check_lir_witness(argv[2], &proof)) {
        fputs("Core 1 LIR witness rejected\n", stderr);
        return 1;
    }
    printf("PASS Core 1 refinement %zu -> %zu over [%" PRIu32 ",%" PRIu32 "], %zu steps\n",
           proof.source, proof.target, proof.input.low, proof.input.high, proof.step_count);
}
