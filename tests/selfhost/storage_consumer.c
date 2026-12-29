/* Linked separately against the C reference, split bundle and unified
 * bundle. Emit only deterministic observations, never process addresses. */
#include "common/intern.h"
#include "selfhost_intern.h"
#include "test_process.h"

#include <setjmp.h>
#include <stdlib.h>
#include <string.h>

#ifdef SC_STORAGE_CHECKED
#include "intern_sc.h"
#endif

static void arena_cases(void) {
    ScArena a = {};
    sc_arena_init(&a, 17);
    sc_arena_reset(&a);
    REQUIRE(!a.head && a.default_chunk_size == 4096);
    uint8_t *first = sc_arena_alloc_aligned(&a, 0, 0);
    REQUIRE(a.head->used == 1 && a.total_allocated == 1);
    *first = 99;
    sc_arena_reset(&a);
    REQUIRE(sc_arena_calloc_aligned(&a, 0, SIZE_MAX, 1) == first && *first == 99);
    REQUIRE(sc_arena_alloc_aligned(&a, 2, 3) == first + 3);
    REQUIRE(sc_arena_alloc_aligned(&a, 1, 0) == first + alignof(max_align_t));
    REQUIRE(a.total_allocated == 4);
    int *one = sc_arena_alloc(&a, int);
    double *array = sc_arena_alloc_array(&a, double, 100);
    REQUIRE(!*one && (uintptr_t)array % alignof(double) == 0);
    for (size_t i = 0; i < 100; ++i) REQUIRE(array[i] == 0.0);
    array[99] = 3.14;
    char *bin = sc_arena_strndup(&a, "a\0b!", 3);
    REQUIRE(!memcmp(bin, "a\0b", 4) && !*sc_arena_strndup(&a, nullptr, 0));
    REQUIRE(!strcmp(sc_arena_strdup(&a, "hello"), "hello"));
    REQUIRE(a.total_allocated == 4 + sizeof(int) + 100 * sizeof(double) + 4 + 1 + 6);
    printf("arena %zu %zu\n", a.head->used, a.total_allocated);
    uint8_t *big = sc_arena_alloc_array(&a, uint8_t, 8192);
    REQUIRE(a.head->cap == 8192 && a.head->used == 8192 && a.head->next->data == first);
    REQUIRE(array[99] == 3.14 && !memcmp(bin, "a\0b", 4));
    memset(big, 42, 8192);
    ScArenaChunk *newest = a.head;
    sc_arena_reset(&a);
    REQUIRE(a.head == newest && !newest->next && !newest->used && !a.total_allocated);
    REQUIRE(sc_arena_calloc_aligned(&a, 4096, 2, 1) == big);
    for (size_t i = 0; i < 8192; ++i) REQUIRE(!big[i]);
    /* The old interval cannot represent its end. A new default slab can. */
    newest->used = SIZE_MAX;
    REQUIRE(sc_arena_alloc_aligned(&a, 2, 1) != big);
    REQUIRE(a.head->next == newest && a.head->cap == 4096 && a.head->used == 2);
    REQUIRE(a.total_allocated == 8194);
    sc_arena_destroy(&a);
    REQUIRE(!a.head && !a.total_allocated && a.default_chunk_size == 4096);
    sc_arena_init(&a, 5001);
    REQUIRE(sc_arena_strdup(&a, "x") && a.head->cap == 5001);
    sc_arena_destroy(&a);
}

static uint64_t fnv(const char *s, size_t n) {
    uint64_t hash = 14695981039346656037ULL;
    for (size_t i = 0; i < n; ++i) hash = (hash ^ (uint8_t)s[i]) * 1099511628211ULL;
    return hash;
}

static void snapshot(const ScInterner *t) {
    REQUIRE(t->count < t->entry_cap && t->count * 10 < t->bucket_cap * 7);
    printf("table %u %u %u %zu\n", t->count, t->entry_cap, t->bucket_cap, t->arena->total_allocated);
    uint32_t occupied = 0, mask = t->bucket_cap - 1;
    for (uint32_t i = 0; i < t->bucket_cap; ++i) {
        uint32_t id = t->buckets[i];
        REQUIRE(id <= t->count);
        if (id) {
            printf("%u=%u ", i, id);
            ++occupied;
        }
    }
    REQUIRE(occupied == t->count);
    putchar('\n');
    for (uint32_t id = 1; id <= t->count; ++id) {
        ScInternEntry e = t->entries[id];
        REQUIRE(e.str && !e.str[e.len] && e.hash == fnv(e.str, e.len));
        REQUIRE(sc_intern_str(t, id) == e.str && sc_intern_len(t, id) == e.len);
        uint32_t slot = (uint32_t)e.hash & mask;
        for (uint32_t n = 0; t->buckets[slot] != id; ++n) {
            REQUIRE(t->buckets[slot] && n < t->count);
            slot = (slot + 1) & mask;
        }
    }
}

static void table_cases(void) {
    ScArena a = {};
    ScInterner t = {};
    sc_arena_init(&a, 0);
    const uint32_t requests[] = { 0, 1, 15, 16, 17, 31, 32, 33, 127, 128, 129 };
    for (size_t i = 0; i < sizeof requests / sizeof *requests; ++i) {
        sc_intern_init(&t, &a, requests[i]);
        snapshot(&t);
        sc_intern_destroy(&t);
    }
    sc_intern_init(&t, &a, 0);
    REQUIRE(sc_intern_n(&t, nullptr, 0) == 1 && sc_intern(&t, "") == 1);
    REQUIRE(sc_intern_n(&t, "a\0b", 3) == 2 && sc_intern_n(&t, "a\0c", 3) == 3);
    const uint32_t invalid[] = { 0, 4, UINT32_MAX };
    for (size_t i = 0; i < 3; ++i)
        REQUIRE(!sc_intern_len(&t, invalid[i]) && !*sc_intern_str(&t, invalid[i]));
    sc_intern_destroy(&t);
    sc_intern_init(&t, &a, 16);
    enum { N = 2600 };
    const char *saved[N];
    char key[64];
    for (unsigned i = 0, candidate = 0; i < N; ++i) {
        if (i < 20) {
            do {
                snprintf(key, sizeof key, "cluster_%u", candidate++);
            } while ((fnv(key, strlen(key)) & 31) != 29);
        } else {
            snprintf(key, sizeof key, "symbol_%04u_payload_%u", i, i * 2654435761U);
        }
        if (i == 22) {
            size_t before = a.total_allocated;
            REQUIRE(t.bucket_cap == 32 && sc_intern(&t, saved[0]) == 1);
            REQUIRE(t.bucket_cap == 64 && a.total_allocated == before && t.count == 22);
            snapshot(&t);
        }
        uint32_t entries = t.entry_cap, buckets = t.bucket_cap;
        REQUIRE(sc_intern(&t, key) == i + 1);
        saved[i] = sc_intern_str(&t, i + 1);
        REQUIRE(!strcmp(saved[i], key));
        if (entries != t.entry_cap || buckets != t.bucket_cap || i == 19) snapshot(&t);
    }
    REQUIRE(t.entry_cap == 4096 && t.bucket_cap == 4096 && a.head->next);
    for (unsigned i = N; i > 0; --i) {
        REQUIRE(sc_intern(&t, saved[i - 1]) == i && sc_intern_str(&t, i) == saved[i - 1]);
        printf("%u %s\n", i, saved[i - 1]);
    }
    snapshot(&t);
    sc_intern_destroy(&t);
    REQUIRE(!t.entries && !t.buckets && !t.arena && !t.count && !t.entry_cap && !t.bucket_cap);
    REQUIRE(!*sc_intern_str(&t, 1) && !sc_intern_len(&t, 1) && *saved[0]);
    sc_arena_destroy(&a);
}

#ifdef SC_STORAGE_TEST
/* Only the two separately compiled allocator objects use these substitutes. */
static bool fail_malloc, fail_calloc, fail_realloc, interrupt_slab;
static ScInterner observed;
void sc_storage_before_copy(const ScInterner *t);
void *storage_malloc(size_t n) {
    if (interrupt_slab) sc_storage_before_copy(&observed);
    return fail_malloc ? nullptr : malloc(n);
}
void *storage_calloc(size_t n, size_t size) { return fail_calloc ? nullptr : calloc(n, size); }
void *storage_realloc(void *p, size_t n) { return fail_realloc ? nullptr : realloc(p, n); }

static jmp_buf failed;
static uint32_t expected;
bool sc_storage_observe;

void sc_storage_before_copy(const ScInterner *t) {
    REQUIRE(t == &observed && t->count == expected);
    snapshot(t);
    longjmp(failed, 1);
}

#ifndef SC_STORAGE_CHECKED
/* Only the independent intern.c object redirects strndup, as in intern_wf_test. */
char *reference_copy(ScArena *arena, const char *s, size_t n) {
    if (sc_storage_observe) sc_storage_before_copy(&observed);
    return sc_arena_strndup(arena, s, n);
}
#endif

static void publication(uint32_t count, bool slab) {
    ScArena a = {};
    sc_arena_init(&a, 1);
    sc_intern_init(&observed, &a, 16);
    char keys[22][32];
    const char *saved[22];
    for (unsigned i = 0; i < count; ++i) {
        snprintf(keys[i], sizeof keys[i], "prior_%u", i);
        REQUIRE(sc_intern(&observed, keys[i]) == i + 1);
        saved[i] = sc_intern_str(&observed, i + 1);
    }
    expected = count;
    if (slab) (void)sc_arena_alloc_aligned(&a, a.head->cap - a.head->used, 1);
    size_t used = a.head->used, total = a.total_allocated;
    sc_storage_observe = !slab;
    interrupt_slab = slab;
    if (!setjmp(failed)) {
        (void)sc_intern(&observed, "not_yet");
        REQUIRE(false);
    }
    sc_storage_observe = false;
    interrupt_slab = false;
    REQUIRE(observed.count == count && a.head->used == used && a.total_allocated == total);
    REQUIRE(observed.bucket_cap == (count == 22 ? 64U : 32U) && observed.entry_cap == 32);
    snapshot(&observed);
    for (unsigned i = 0; i < count; ++i) {
        REQUIRE(sc_intern(&observed, keys[i]) == i + 1 && sc_intern_str(&observed, i + 1) == saved[i]);
        REQUIRE(!strcmp(keys[i], saved[i]));
    }
    REQUIRE(sc_intern(&observed, "not_yet") == count + 1);
    snapshot(&observed);
    sc_intern_destroy(&observed);
    sc_arena_destroy(&a);
}

static void fatal(const char *mode) {
    ScArena a = {};
    ScInterner t = {};
    sc_arena_init(&a, 0);
    if (!strcmp(mode, "multiply")) (void)sc_arena_calloc_aligned(&a, SIZE_MAX, 2, 1);
    if (!strcmp(mode, "terminator")) (void)sc_arena_strndup(&a, "", SIZE_MAX);
    if (!strcmp(mode, "round")) {
        (void)sc_arena_alloc_aligned(&a, 1, 1);
        a.head->used = SIZE_MAX;
        (void)sc_arena_alloc_aligned(&a, 1, 2);
    }
    if (!strcmp(mode, "limit")) sc_intern_init(&t, &a, SC_INTERN_MAX_CAP + 1);
    if (!strcmp(mode, "maximum")) sc_intern_init(&t, &a, UINT32_MAX);
    if (!strcmp(mode, "threshold") || !strcmp(mode, "wrap")) {
        t.count = !strcmp(mode, "threshold") ? 1503238553U : UINT32_MAX;
        t.entry_cap = t.bucket_cap = SC_INTERN_MAX_BUCKET_CAP;
        (void)sc_intern(&t, "overflow");
    }
    fail_calloc = !strcmp(mode, "init");
    sc_intern_init(&t, &a, 16);
    for (unsigned i = 0; i < 22; ++i) {
        if (i == 15) fail_realloc = !strcmp(mode, "entries");
        (void)sc_intern_n(&t, (const char *)&i, sizeof i);
    }
    fail_calloc = !strcmp(mode, "buckets");
    fail_malloc = !strcmp(mode, "slab");
    char large[5000] = {};
    (void)sc_intern_n(&t, large, sizeof large);
    REQUIRE(false);
}
#endif

#ifdef SC_STORAGE_CHECKED
/* Check representability without actually allocating multi-GiB tables.
 * Force equal hashes and lengths with unequal bytes to reach the final
 * spelling comparison independently of the low-bit collision cluster. */
static void checked_boundaries(void) {
    struct StorageTables max = storage_init(SC_INTERN_MAX_CAP, sizeof(ScInternEntry));
    REQUIRE(max.entries == SC_INTERN_MAX_CAP && max.buckets == SC_INTERN_MAX_BUCKET_CAP);
    REQUIRE(storage_init(SC_INTERN_MAX_CAP - 1, 1).entries == max.entries);
    REQUIRE(!storage_init(16, SIZE_MAX).entry_bytes);
    uint32_t buckets[32] = {};
    uint8_t bytes[4] = {};
    const uint8_t a[] = { 255, 0, 1 }, b[] = { 255, 0, 2 };
    uint64_t hash = fnv((const char *)b, sizeof b);
    struct StorageEntry live[2] = { [1] = { { a, sizeof a }, hash } };
    buckets[hash & 31] = 1;
    struct StorageResult r = storage_intern((sc_slice_c_struct_StorageEntry){ live, 2 }, 1, 16, 1,
        (sc_slice_c_uint32_t){ buckets, 32 }, (sc_slice_uint8_t){ bytes, 4 }, 0, 4096,
        (sc_slice_c_uint8_t){ b, sizeof b });
    REQUIRE(r.status == ST_OK && r.id == 2 && r.slot == ((hash + 1) & 31));
    REQUIRE(r.append.end == 4 && !memcmp(bytes, b, 3) && !bytes[3]);
    REQUIRE(!storage_rehash((sc_slice_c_struct_StorageEntry){ live, 2 }, (sc_slice_uint32_t){ buckets, 0 }));
    REQUIRE(!storage_rehash((sc_slice_c_struct_StorageEntry){ live, 2 }, (sc_slice_uint32_t){ buckets, 31 }));
}
#endif

int main(int argc, char **argv) {
#ifdef SC_STORAGE_TEST
    if (argc == 2) fatal(argv[1]);
    publication(15, false);
    publication(20, false);
    publication(22, false);
    publication(22, true);
#else
    (void)argc;
    (void)argv;
#endif
#ifdef SC_STORAGE_CHECKED
    checked_boundaries();
#endif
    arena_cases();
    table_cases();
    FILE *queries = tmpfile();
    REQUIRE(queries && selfhost_intern_cases(queries, stdout) == 136 && !fclose(queries));
    return 0;
}
