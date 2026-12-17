#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Each row denotes a nonnegative affine polynomial over mathematical
 * integers. Coefficients are ordered as constant, n, i, lo, hi, j, k. */
enum { COEFFICIENTS = 7, PREMISES = 9, MAX_WEIGHT = 9 };
typedef struct Affine { int64_t coefficient[COEFFICIENTS]; } Affine;
typedef struct Goal { const char *name; Affine conclusion; } Goal;

static const Affine premises[PREMISES] = {
    {{ 0, 0,  1,  0, 0,  0, 0 }},       /* i */
    {{-1, 1, -1,  0, 0,  0, 0 }},       /* n-i-1 */
    {{UINT32_MAX, -1, 0, 0, 0, 0, 0}},  /* Word bound on n */
    {{ 0, 0,  0,  1, 0,  0, 0 }},       /* lo */
    {{ 0, 0,  0, -1, 1,  0, 0 }},       /* hi-lo */
    {{ 0, 1,  0,  0,-1,  0, 0 }},       /* n-hi */
    {{ 0, 0,  0,  0, 0,  1, 0 }},       /* j */
    {{-1, 0,  0, -1, 1, -1, 0 }},       /* hi-lo-j-1 */
    {{-1, 0, -1,  0, 0,  0, 1 }},       /* k-i-1 */
};

static const Goal goals[] = {
    { "word-start",       {{ 0, 0, 4, 0, 0,  0, 0 }} },
    { "word-end",         {{-4, 4,-4, 0, 0,  0, 0 }} },
    { "word-extent",      {{INT64_C(4) * UINT32_MAX, -4, 0, 0, 0, 0, 0}} },
    { "word-write-frame", {{-4, 0,-4, 0, 0,  0, 4 }} },
    { "subslice-start",   {{ 0, 0, 0, 4, 0,  0, 0 }} },
    { "subslice-length",  {{ 0, 0, 0,-1, 1,  0, 0 }} },
    { "subslice-end",     {{ 0, 4, 0, 0,-4,  0, 0 }} },
    { "subindex-start",   {{ 0, 0, 0, 1, 0,  1, 0 }} },
    { "subindex-end",     {{-1, 1, 0,-1, 0, -1, 0 }} },
    { "word-conversion",  {{UINT32_MAX, 0, -1, 0, 0, 0, 0}} },
    { "packed-end",       {{-9, 9,-9, 0, 0,  0, 0 }} },
    { "packed-disjoint",  {{-9, 0,-9, 0, 0,  0, 9 }} },
    { "packed-extent",    {{INT64_C(9) * UINT32_MAX, -9, 0, 0, 0, 0, 0}} },
};

static bool proves(const Goal *goal, const unsigned weights[PREMISES], unsigned constant) {
    if (constant > MAX_WEIGHT) return false;
    Affine sum = {{ (int64_t)constant }};
    for (size_t i = 0; i < PREMISES; ++i) {
        if (weights[i] > MAX_WEIGHT) return false;
        for (size_t j = 0; j < COEFFICIENTS; ++j)
            sum.coefficient[j] += (int64_t)weights[i] * premises[i].coefficient[j];
    }
    for (size_t j = 0; j < COEFFICIENTS; ++j)
        if (sum.coefficient[j] != goal->conclusion.coefficient[j]) return false;
    return true;
}

static bool check(FILE *certificate) {
    char name[32];
    if (fscanf(certificate, "%31s", name) != 1 || strcmp(name, "core-affine-v1") != 0) return false;
    for (size_t i = 0; i < sizeof goals / sizeof goals[0]; ++i) {
        unsigned constant, weights[PREMISES];
        if (fscanf(certificate, "%31s %1u", name, &constant) != 2 ||
            strcmp(name, goals[i].name) != 0) return false;
        for (size_t j = 0; j < PREMISES; ++j)
            if (fscanf(certificate, " %1u", &weights[j]) != 1) return false;
        if (!proves(&goals[i], weights, constant)) return false;
    }
    char extra;
    return fscanf(certificate, " %c", &extra) == EOF && !ferror(certificate);
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    FILE *certificate = fopen(argv[1], "r");
    if (certificate == nullptr) return 2;
    const bool accepted = check(certificate);
    if (fclose(certificate) != 0 || !accepted) {
        fputs("affine safety certificate rejected\n", stderr);
        return 1;
    }
    const unsigned bad_weight[PREMISES] = { 0, 3 };
    const unsigned negative_weight[PREMISES] = { 0, UINT32_MAX };
    if (proves(&goals[1], bad_weight, 0) || proves(&goals[1], negative_weight, 0) ||
        proves(&goals[8], bad_weight, 0)) return 1;
    printf("PASS %zu universally quantified affine obligations; 3 false derivations rejected\n",
           sizeof goals / sizeof goals[0]);
}
