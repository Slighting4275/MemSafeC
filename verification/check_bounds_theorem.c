#include "core.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

/* For the fixed Core 1 public statement the index domain is the complete
 * Word range. Each proof leaf covers a closed interval of that domain.
 * The read and write rules share byte bounds and dispatch to a trap before
 * address formation when the guard fails. */
typedef struct Leaf {
    uint64_t lo, hi;
    char rule[8];
} Leaf;

static bool proves_leaf(const Leaf *leaf, bool writing) {
    enum { WORD_BYTES = 4 };
    if (leaf->lo > leaf->hi || leaf->hi > UINT32_MAX) return false;
    if (strcmp(leaf->rule, "trap") == 0) return leaf->lo >= CORE_CELL_COUNT;
    if (strcmp(leaf->rule, writing ? "write" : "read") != 0 || leaf->hi >= CORE_CELL_COUNT) return false;

    /* Multiplication and addition are monotone here. Their exact widened
     * upper bound proves containment for the entire interval. */
    const uint64_t last_end = leaf->hi * WORD_BYTES + WORD_BYTES;
    return last_end <= CORE_CELL_COUNT * WORD_BYTES;
}

static bool proves(const Leaf *leaves, size_t count, bool writing) {
    uint64_t next = 0;
    for (size_t leaf = 0; leaf < count; ++leaf) {
        if (!proves_leaf(&leaves[leaf], writing) || leaves[leaf].lo != next) return false;
        next = leaves[leaf].hi + 1;
    }
    return next == (uint64_t)UINT32_MAX + 1;
}

static bool word(const char *digits, uint64_t *out) {
    if (*digits == '\0') return false;
    uint64_t value = 0;
    for (; *digits != '\0'; ++digits) {
        if (*digits < '0' || *digits > '9') return false;
        value = value * 10 + (unsigned)(*digits - '0');
    }
    *out = value;
    return value <= UINT32_MAX;
}

static size_t read_proof(FILE *file, Leaf leaves[8], bool writing) {
    char line[100], lo[11], hi[11], rule[8], extra;
    const char *header = writing ? "core1-fixed-write-v1\n" : "core1-fixed-read-v1\n";
    if (fgets(line, sizeof line, file) == nullptr || strcmp(line, header) != 0)
        return 0;
    size_t count = 0;
    while (fgets(line, sizeof line, file) != nullptr) {
        if (count == 8 || strchr(line, '\n') == nullptr ||
            sscanf(line, "%10s %10s %7s %c", lo, hi, rule, &extra) != 3 ||
            !word(lo, &leaves[count].lo) || !word(hi, &leaves[count].hi)) return 0;
        strcpy(leaves[count++].rule, rule);
    }
    return ferror(file) ? 0 : count;
}

int main(int argc, char **argv) {
    const bool writing = argc == 3 && strcmp(argv[1], "--write") == 0;
    if (argc != 2 && !writing) return 2;
    FILE *file = fopen(argv[writing ? 2 : 1], "r");
    if (file == nullptr) return 2;
    Leaf leaves[8];
    const size_t count = read_proof(file, leaves, writing);
    if (fclose(file) != 0 || !proves(leaves, count, writing)) {
        fputs("fixed-array theorem certificate rejected\n", stderr);
        return 1;
    }

    Leaf gap[] = { { 0, 1, "read" }, { 3, UINT32_MAX, "trap" } };
    Leaf invalid_access[] = { { 0, 3, "read" }, { 4, UINT32_MAX, "trap" } };
    Leaf invalid_trap[] = { { 0, 1, "read" }, { 2, UINT32_MAX, "trap" } };
    if (writing) {
        strcpy(gap[0].rule, "write");
        strcpy(invalid_access[0].rule, "write");
        strcpy(invalid_trap[0].rule, "write");
    }
    if (proves(gap, 2, writing) || proves(invalid_access, 2, writing) ||
        proves(invalid_trap, 2, writing) || proves(leaves, count, !writing)) return 1;
    printf("PASS Core 1 fixed-%s theorem: all 4294967296 Word indices, %zu symbolic leaves, 4 rejected mutations\n",
           writing ? "write" : "read", count);
}
