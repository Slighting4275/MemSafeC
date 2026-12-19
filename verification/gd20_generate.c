/* Witnesses only. The checker supplies the inequalities, structural
 * semantics and the accepted proof interfaces. */
#include "backend/sha256.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void write8(unsigned x) {
    if (x > 255 || putchar((int)x) == EOF)
        exit(4);
}
int main(int argc, char **argv) {
    if (argc != 10)
        return 4;
    fputs("GD20h", stdout);
    for (int i = 1; i < argc; i++) {
        FILE *f = fopen(argv[i], "rb");
        if (!f || fseek(f, 0, SEEK_END))
            return 4;
        long n = ftell(f);
        if (n < 1 || fseek(f, 0, SEEK_SET))
            return 4;
        unsigned char *data = malloc(n), digest[32];
        if (!data)
            return 3;
        if (fread(data, 1, n, f) != (size_t)n || fclose(f))
            return 4;
        sc_sha256(data, n, digest);
        free(data);
        if (fwrite(digest, 1, 32, stdout) != 32)
            return 4;
    }
    /* Premise subsets for the nonnegative linear combinations. */
    const unsigned terms[] = {3, 7, 15, 31, 6, 7, 7, 3, 3, 7, 3, 7};
    for (size_t i = 0; i < sizeof terms / sizeof *terms; i++)
        write8(terms[i]);
    /* Mark a freely chosen byte by reachable, occupied, initialized,
       protected, header. Each row is a characteristic function value. */
    for (unsigned x = 0; x < 32; x++) {
        bool legal = (!(x & 2) || (x & 1)) && (!(x & 4) || (x & 2)) && (!(x & 8) || (x & 4)) &&
                     (!(x & 16) || x == 17);
        write8(legal);
    }
    /* null, live, terminated, then table outcomes for empty/fail/live */
    write8(1);
    write8(2);
    write8(4);
    write8(0);
    write8(4);
    write8(2);
    /* Source parent, delta, published top, restored parent, word length. */
    write8(1);
    write8(1);
    write8(2);
    write8(1);
    write8(0);
    /* Three separation cases plus overlap permitted only outside the frame. */
    for (unsigned i = 0; i < 4; i++)
        write8(i != 3);
    /* Record entry depth relative to the dispatcher at each recursive call. */
    const unsigned child[] = {1, 0, 0, 0, 0, 1, 1, 0, 0, 1};
    for (size_t i = 0; i < sizeof child / sizeof *child; i++)
        write8(child[i]);
    write8(1);
    write8(0);
    write8(1);
    /* Topological proof operands. No evidence for the last five premises. */
    FILE *f = fopen(argv[7], "r");
    char line[1024], names[32][48] = {};
    if (!f || !fgets(line, sizeof line, f))
        return 4;
    unsigned n = 0;
    while (fgets(line, sizeof line, f)) {
        char *tab = strchr(line, '\t'), *end = strrchr(line, '\t');
        if (!tab || n >= 32 || tab - line >= 48)
            return 5;
        memcpy(names[n], line, tab - line);
        unsigned mask = 0;
        for (char *p = strtok(end + 1, " \n"); p; p = strtok(nullptr, " \n")) {
            if (!strcmp(p, "-"))
                continue;
            unsigned k = 0;
            while (k < n && strcmp(names[k], p))
                k++;
            if (k == n)
                return 1;
            mask |= 1u << k;
        }
        for (unsigned j = 0; j < 4; j++)
            write8((mask >> (8 * j)) & 255);
        n++;
    }
    if (ferror(f) || fclose(f))
        return 4;
    write8(5);
    write8(0);
    return fflush(stdout) != 0 ? 4 : 0;
}
