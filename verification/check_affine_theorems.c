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

/* u: occupied extent, b: object bytes, p: padding, c: capacity,
 * x: mapping base, m: maximum representable address. All are integers. */
static const Affine alignment_premises[PREMISES] = {
    {{ 0,  1,  0,  0,  0,  0,  0 }}, /* u */
    {{ 0,  0,  1,  0,  0,  0,  0 }}, /* b */
    {{ 0,  0,  0,  1,  0,  0,  0 }}, /* p */
    {{ 0, -1, -1, -1,  1,  0,  0 }}, /* c-u-b-p */
    {{ 0,  0,  0,  0, -1, -1,  1 }}, /* m-x-c */
    {{ 0,  0,  0,  0,  0,  1,  0 }}, /* x */
};

static const Goal alignment_goals[] = {
    { "used-within-capacity", {{ 0, -1,  0,  0,  1,  0,  0 }} },
    { "unrounded-end-fits",   {{ 0, -1, -1,  0,  1,  0,  0 }} },
    { "start-address-fits",   {{ 0, -1,  0,  0,  0, -1,  1 }} },
    { "end-address-fits",     {{ 0, -1, -1, -1,  0, -1,  1 }} },
    { "extent-monotone",      {{ 0,  0,  1,  1,  0,  0,  0 }} },
    { "frame-separation",     {{ 0,  0,  0,  1,  0,  0,  0 }} },
    { "nonnegative-address",  {{ 0,  1,  0,  0,  0,  1,  0 }} },
};

static bool proves(const Affine hypotheses[PREMISES], const Goal *goal,
                   const unsigned weights[PREMISES], unsigned constant) {
    if (constant > MAX_WEIGHT) return false;
    Affine sum = {{ (int64_t)constant }};
    for (size_t i = 0; i < PREMISES; ++i) {
        if (weights[i] > MAX_WEIGHT) return false;
        for (size_t j = 0; j < COEFFICIENTS; ++j)
            sum.coefficient[j] += (int64_t)weights[i] * hypotheses[i].coefficient[j];
    }
    for (size_t j = 0; j < COEFFICIENTS; ++j)
        if (sum.coefficient[j] != goal->conclusion.coefficient[j]) return false;
    return true;
}

static bool check(FILE *certificate, const char *schema, const Affine hypotheses[PREMISES],
                  const Goal obligations[], size_t count) {
    char name[32];
    if (fscanf(certificate, "%31s", name) != 1 || strcmp(name, schema) != 0) return false;
    for (size_t i = 0; i < count; ++i) {
        unsigned constant, weights[PREMISES];
        if (fscanf(certificate, "%31s %1u", name, &constant) != 2 ||
            strcmp(name, obligations[i].name) != 0) return false;
        for (size_t j = 0; j < PREMISES; ++j)
            if (fscanf(certificate, " %1u", &weights[j]) != 1) return false;
        if (!proves(hypotheses, &obligations[i], weights, constant)) return false;
    }
    char extra;
    return fscanf(certificate, " %c", &extra) == EOF && !ferror(certificate);
}

/* Induction over the low bits. At the first bit negation (~r + 1)
 * carries one and addition (r + negation) carries zero. At each bit the
 * two carries stay complementary and the emitted sum bit is zero. */
static bool checks_padding_induction(void) {
    for (unsigned negate_carry = 0; negate_carry <= 1; ++negate_carry) {
        unsigned sum_carry = 1 - negate_carry;
        for (unsigned bit = 0; bit <= 1; ++bit) {
            unsigned negate = (1 - bit) + negate_carry;
            unsigned sum = bit + (negate & 1u) + sum_carry;
            if ((sum & 1u) != 0 || (negate >> 1) + (sum >> 1) != 1) return false;
        }
    }
    return true;
}

int main(int argc, char **argv) {
    bool alignment = argc == 3 && strcmp(argv[1], "--alignment") == 0;
    if (argc != 2 && !alignment) return 2;
    FILE *certificate = fopen(argv[alignment ? 2 : 1], "r");
    if (certificate == nullptr) return 2;
    size_t count = alignment ? sizeof alignment_goals / sizeof alignment_goals[0] : sizeof goals / sizeof goals[0];
    const bool accepted = alignment ? check(certificate, "native-alignment-affine-v1", alignment_premises,
                                            alignment_goals, count)
                                    : check(certificate, "core-affine-v1", premises, goals, count);
    if (fclose(certificate) != 0 || !accepted) {
        fputs("affine safety certificate rejected\n", stderr);
        return 1;
    }
    const unsigned bad_weight[PREMISES] = { 0, 3 };
    const unsigned negative_weight[PREMISES] = { 0, UINT32_MAX };
    if (alignment) {
        if (!checks_padding_induction() || proves(alignment_premises, &alignment_goals[3], bad_weight, 0)) return 1;
        printf("PASS native alignment: %zu affine obligations, 4 padding induction cases\n", count);
    } else {
        if (proves(premises, &goals[1], bad_weight, 0) || proves(premises, &goals[1], negative_weight, 0) ||
            proves(premises, &goals[8], bad_weight, 0)) return 1;
        printf("PASS %zu universally quantified affine obligations; 3 false derivations rejected\n", count);
    }
}
