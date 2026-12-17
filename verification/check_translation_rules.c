#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Normal forms in (Z/2^64)[a,b,c,d,x]. An exponent occupies two bits.
 * Multiplication rejects degree overflow instead of carrying into another variable. */
enum { VARIABLES = 5, TERMS = 1 << (2 * VARIABLES), DEPTH = 12 };
typedef struct Polynomial { uint64_t coefficient[TERMS]; } Polynomial;
typedef struct Rule { const char *name, *left, *right; } Rule;

static const Rule rules[] = {
    { "add-base", "ab+", "ba+" },
    { "add-step", "ab+cd+x*+", "acx*+bdx*++" },
    { "sub-step", "ab-cd-x*+", "acx*+bdx*+-" },
    { "scale-step", "ab*cb*x*+", "acx*+b*" },
    { "add-zero", "a0+", "a" },
    { "scale-zero", "a0*", "0" },
    { "scale-one", "a1*", "a" },
    { "sub-as-add", "ab-", "ab01-*+" },
};

static bool multiply(Polynomial *left, const Polynomial *right) {
    Polynomial out = {};
    for (unsigned i = 0; i < TERMS; ++i) {
        if (left->coefficient[i] == 0) continue;
        for (unsigned j = 0; j < TERMS; ++j) {
            if (right->coefficient[j] == 0) continue;
            for (unsigned shift = 0; shift < 2 * VARIABLES; shift += 2) {
                if (((i >> shift) & 3u) + ((j >> shift) & 3u) > 3u) return false;
            }
            out.coefficient[i + j] += left->coefficient[i] * right->coefficient[j];
        }
    }
    *left = out;
    return true;
}

static bool normalize(const char *postfix, Polynomial *result) {
    static const char variables[] = "abcdx";
    Polynomial stack[DEPTH];
    unsigned count = 0;
    for (; *postfix != '\0'; ++postfix) {
        const char symbol = *postfix;
        const char *variable = strchr(variables, symbol);
        if (variable != nullptr || symbol == '0' || symbol == '1') {
            if (count == DEPTH) return false;
            Polynomial *p = &stack[count++];
            *p = (Polynomial){};
            if (variable != nullptr) p->coefficient[1u << (2 * (variable - variables))] = 1;
            else p->coefficient[0] = (unsigned)(symbol - '0');
        } else {
            if (count < 2) return false;
            const Polynomial *right = &stack[--count];
            Polynomial *left = &stack[count - 1];
            if (symbol == '*') {
                if (!multiply(left, right)) return false;
            } else if (symbol == '+' || symbol == '-') {
                const uint64_t scale = symbol == '+' ? 1 : UINT64_MAX;
                for (unsigned i = 0; i < TERMS; ++i) left->coefficient[i] += scale * right->coefficient[i];
            } else return false;
        }
    }
    if (count != 1) return false;
    *result = stack[0];
    return true;
}

static bool proves(const char *left, const char *right) {
    Polynomial a, b;
    if (!normalize(left, &a) || !normalize(right, &b)) return false;
    for (unsigned i = 0; i < TERMS; ++i) if (a.coefficient[i] != b.coefficient[i]) return false;
    return true;
}

static bool check(FILE *file) {
    char name[32], left[64], right[64], extra;
    if (fscanf(file, "%31s", name) != 1 || strcmp(name, "tv-ring-rules-v1") != 0) return false;
    for (size_t i = 0; i < sizeof rules / sizeof rules[0]; ++i) {
        if (fscanf(file, "%31s %63s %63s", name, left, right) != 3 ||
            strcmp(name, rules[i].name) != 0 || strcmp(left, rules[i].left) != 0 ||
            strcmp(right, rules[i].right) != 0 || !proves(left, right)) return false;
    }
    return fscanf(file, " %c", &extra) == EOF && !ferror(file);
}

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    FILE *file = fopen(argv[1], "r");
    if (file == nullptr) return 2;
    const bool ok = check(file);
    if (fclose(file) != 0 || !ok || proves("ab+", "ab-") || proves("aa*aa**", "a")) return 1;
    printf("PASS %zu universally quantified affine transfer identities; 2 false or out-of-kernel derivations rejected\n",
           sizeof rules / sizeof rules[0]);
}
