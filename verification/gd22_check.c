#include <stdio.h>
#include <string.h>
#include "common/intern.h"
#include "affine_consequence.h"

#define ROW(...) ((Form){{__VA_ARGS__}})

static bool entail(const unsigned char **cursor, Form goal, Form left, Form right) {
    const unsigned char *operand = *cursor;
    *cursor += 2;
    return consequence(goal, (Form[]){left, right},
        (unsigned[]){operand[0], operand[1]}, 2);
}

static bool check(const unsigned char *w) {
    /* For each row variables are universally quantified. Coefficient
       subtraction is over mathematical integers, independent of C widths. */
    const unsigned char *p = w;
    /* Coordinates (1,id,count,entry_cap). */
    Form positive = ROW(-1,1), upper = ROW(0,-1,1), slack = ROW(-1,0,-1,1);
    if (!entail(&p, ROW(-1,0,1), positive, upper) ||
        !entail(&p, ROW(-1,-1,0,1), upper, slack)) return false;
    /* Rehash prefix of m entries. Next ID m+1 is within count. */
    /* Coordinates (1,m,count,entry_cap). */
    if (!entail(&p, ROW(-2,-1,0,1), ROW(-1,-1,1), ROW(-1,0,-1,1)))
        return false;
    /* m<count<B implies the replacement has space after placement. */
    /* Coordinates (1,m,count,bucket_cap). */
    if (!entail(&p, ROW(-2,-1,0,1), ROW(-1,-1,1), ROW(-1,0,-1,1)))
        return false;
    /* Insertion separation. For any old ID id<=count, id<count+1. */
    if (!entail(&p, ROW(1,-1,1), upper, ROW(1))) return false;
    /* Realloc extends storage for each already initialized ID. */
    /* Coordinates (1,id,old_cap,new_cap). */
    if (!entail(&p, ROW(-1,-1,0,1), ROW(-1,-1,1), ROW(0,0,-1,1)))
        return false;
    /* Cursor with start s, displacement d, wrapped position s+d-B.
       The wrap portion remains strictly below s for every d<B. */
    /* Coordinates (1,s,d,B). */
    if (!entail(&p, ROW(-1,0,-1,1), ROW(0,1), ROW(-1,-1,-1,1)))
        return false;
    /* A wrapped address is nonnegative if s+d>=B, and B>0. */
    if (!entail(&p, ROW(-1,1,1), ROW(0,1,1,-1), ROW(-1,0,0,1)))
        return false;
    /* Logical byte prefix. Requested length is bounded by initialized
       bytes when it equals the recorded length, which fits the copy. */
    /* Coordinates (1,requested,recorded,initialized). */
    if (!entail(&p, ROW(0,-1,0,1), ROW(0,-1,1), ROW(0,0,-1,1)))
        return false;
    for (unsigned equal = 0; equal < 2; ++equal)
        for (unsigned old = 0; old < 2; ++old)
            for (unsigned replacement = 0; replacement < 2; ++replacement) {
                const unsigned value[] = {old, replacement};
                if (p[equal] > 1 || value[p[equal]] != (equal ? replacement : old))
                    return false;
            }
    p += 2;
    /* Vacant placement extends the image by one fresh identifier.
       2 means equality of old preimages, a free Boolean operand. */
    for (unsigned a = 0; a < 2; ++a)
        for (unsigned b = 0; b < 2; ++b)
            for (unsigned same = 0; same < 2; ++same) {
                unsigned relation = p[2*a+b];
                if (relation > 2) return false;
                bool image_equal = relation == 2 ? same != 0 : relation != 0;
                bool index_equal = a && b ? true : (a || b) ? false : same != 0;
                if (image_equal != index_equal) return false;
            }
    return true;
}

static bool source_cuts(const char *path) {
    static char text[262144];
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    size_t n = fread(text, 1, sizeof text, file);
    bool failed = ferror(file);
    if (fclose(file) || failed || n == sizeof text) return false;
    const char *cuts[] = {
        "ScSymId *new_buckets = calloc(new_bucket_cap, sizeof(ScSymId));",
        "for (uint32_t id = 1; id <= intern->count; ++id)",
        "new_buckets[slot] = id;",
        "free(intern->buckets);",
        "intern->buckets = new_buckets;",
        "intern->count = 0;",
        "intern->entries = calloc(cap, sizeof(ScInternEntry));",
        "intern->buckets = calloc(intern->bucket_cap, sizeof(ScSymId));",
        "while (intern->buckets[slot] != SC_SYM_NONE)",
        "ScSymId existing = intern->buckets[slot];",
        "const ScInternEntry *e = &intern->entries[existing];",
        "memcmp(e->str, s, len)",
        "intern->entries = new_entries;",
        "ScSymId id = ++intern->count;",
        "char *copy = sc_arena_strndup(intern->arena, s, len);",
        "intern->entries[id] = (ScInternEntry)",
        "intern->buckets[slot] = id;"
    };
    const char *cursor = text;
    for (size_t i = 0; i < sizeof cuts / sizeof cuts[0]; ++i) {
        cursor = strstr(cursor, cuts[i]);
        if (!cursor) return false;
        cursor += strlen(cuts[i]);
    }
    return SC_SYM_NONE == 0 && SIZE_MAX / sizeof(ScInternEntry) >= UINT32_MAX;
}

int main(int argc, char **argv) {
    if (argc != 3 || !source_cuts(argv[2])) return 2;
    FILE *file = fopen(argv[1], "rb");
    if (!file) return 2;
    unsigned char witness[25];
    size_t size = fread(witness, 1, sizeof witness, file);
    bool error = ferror(file);
    if (fclose(file) || error) return 2;
    if (size != sizeof witness - 1 || !check(witness)) return 1;
    for (size_t i = 0; i < size; ++i) {
        witness[i] ^= 255;
        if (check(witness)) return 1;
        witness[i] ^= 255;
    }
    puts("GD22\tindexed-storage operand replay\t24 refusals\tproduction caller and history proof open");
    return 0;
}
