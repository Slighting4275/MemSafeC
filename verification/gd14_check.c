#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Fix one arbitrary allocation generation and one reference leaf. Each
 * coordinate is its support bit. A selected store replaces that leaf.
 * Other activations sharing its static row have to survive a weak store.
 * Apply the destructor write to the post-store state, never to the capture. */
static bool transfer(void) {
    enum { OLD = 1, RHS = 2, EFFECT = 4, PEER = 8 };
    for (unsigned aliases = 0; aliases < 64; ++aliases) {
        bool selected = aliases & 1, written = aliases & 2;
        bool may_store = aliases & 4, may_write = aliases & 8;
        bool unique_store = aliases & 16, unique_write = aliases & 32;
        if ((selected && !may_store) || (written && !may_write)) continue;
        if ((unique_store && !selected) || (unique_write && !written)) continue;
        for (unsigned facts = 0; facts < 16; ++facts) {
            if ((facts & PEER) && (unique_store || unique_write)) continue;
            bool concrete = facts & OLD;
            if (selected) concrete = facts & RHS;
            if (written) concrete = facts & EFFECT;
            bool row = facts & (OLD | PEER);
            bool saved = may_store && row;
            row = (!unique_store && row) || (may_store && (facts & RHS));
            row = (!unique_write && row) || (may_write && (facts & EFFECT));
            if ((concrete || (facts & PEER)) && !row) return false;
            for (unsigned uses = 0; uses < 4; ++uses) {
                bool drop = uses & 1, future = uses & 2;
                bool observed = (drop && selected && (facts & OLD)) ||
                                (future && (concrete || (facts & PEER)));
                /* Transpose the two updates, then add capture demand. */
                unsigned demand = future && may_write ? EFFECT : 0;
                if (future && !unique_write) {
                    if (may_store) demand |= RHS;
                    if (!unique_store) demand |= OLD | PEER;
                }
                if (drop && may_store) demand |= OLD | PEER;
                bool conflict = (drop && saved) || (future && row);
                if (conflict != ((facts & demand) != 0) || (observed && !conflict)) return false;
            }
        }
    }
    return true;
}

enum { OK, INVALID, MISSING, RESOURCE, UNSUPPORTED, DERIVATION };
static int replay(const char *bytes, size_t size) {
    if (size < 7 || memcmp(bytes, "GD14/", 5)) return INVALID;
    if (bytes[5] != '1') return UNSUPPORTED;
    if (!transfer()) return DERIVATION;
    char expected[1024];
    int length = snprintf(expected, sizeof expected, "GD14/1\nobservations\n");
    if (length < 0) return RESOURCE;
    /* Independent interpretation of gd14.sc. The old Watch sees p,
     * redirects cell.ref to outside, and the new Watch reads outside. */
    for (unsigned generation = 1; generation <= 3; ++generation) {
        int added = snprintf(expected + length, sizeof expected - length,
            "claim %u 4 4 4096\nread %u %u\nread %u 9\nread %u 9\nrelease %u 4096\n",
            generation, generation, generation, generation, generation, generation);
        if (added < 0 || (size_t)added >= sizeof expected - length) return RESOURCE;
        length += added;
    }
    const char end[] = "release 3 0\n";
    if (size != (size_t)length + sizeof end - 1) return INVALID;
    if (memcmp(bytes, expected, length) || memcmp(bytes + length, end, sizeof end - 1))
        return DERIVATION;
    return OK;
}

int main(int argc, char **argv) {
    if (argc != 2) return MISSING;
    FILE *file = fopen(argv[1], "rb");
    if (!file) return MISSING;
    char bytes[1024];
    size_t size = fread(bytes, 1, sizeof bytes, file);
    bool failed = ferror(file);
    if (fclose(file) || failed || size == sizeof bytes) return RESOURCE;
    int result = replay(bytes, size);
    if (result != OK) return result;
    for (size_t i = 0; i < size; ++i) {
        bytes[i] ^= 1;
        result = replay(bytes, size);
        bytes[i] ^= 1;
        if (result == OK || replay(bytes, i) == OK) return DERIVATION;
    }
    printf("GD14 %zu bytes, %zu refusals, capture and effect transpose passed\n", size, 2 * size);
    return OK;
}
