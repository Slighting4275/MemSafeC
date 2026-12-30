#include "common/intern.h"
#include "intern_sc.h"
#include "storage_keys.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); abort(); } } while (0)

/* Interpose only in this consumer. Allocate before releasing so the host
 * cannot retain even accidentally valid references into the old tables. */
static ScInterner table;
static unsigned moves, replacements, slab_frees;

static void *move_entries(void *old, size_t size) {
    size_t previous = table.entry_cap * (sizeof(ScInternEntry) + sizeof(struct StorageEntry));
    CHECK(old == table.entries && size == 2 * previous);
    void *fresh = malloc(size);
    CHECK(fresh && fresh != old);
    memcpy(fresh, old, previous);
    free(old);
    ++moves;
    return fresh;
}

static void *new_table(size_t n, size_t size) {
    void *p = calloc(n, size);
    CHECK(p);
    if (table.buckets) {
        CHECK(p != table.buckets && n * size == 2 * table.bucket_cap * sizeof(ScSymId));
        ++replacements;
    }
    return p;
}

static void release_slab_part(void *p) {
    ++slab_frees;
    free(p);
}

#define realloc move_entries
#define calloc new_table
#include "common/intern_host.c"
#undef calloc
#undef realloc
#define free release_slab_part
#include "common/arena_host.c"
#undef free

/* The borrowing precondition belongs to the caller. Exercise the refusal
 * without ever resetting a borrowed arena or reading released storage. */
static bool reset_unborrowed(ScArena *a) {
    if (table.arena == a) return false;
    sc_arena_reset(a);
    return true;
}

static void cycles(void) {
    ScArena a;
    sc_arena_init(&a, 1);
    for (unsigned i = 0; i < 12; ++i) {
        sc_intern_init(&table, &a, 1);
        CHECK(!table.count && table.entry_cap == 16 && table.bucket_cap == 32);
        for (unsigned j = 0; j < 32; ++j) CHECK(!table.buckets[j]);
        CHECK(sc_intern(&table, "first") == 1);
        CHECK(sc_arena_alloc_aligned(&a, 5000, 1));
        CHECK(sc_intern(&table, "second") == 2);
        ScArenaChunk *head = a.head;
        uint8_t *data = head->data;
        CHECK(head->next && head->next->next && !head->next->next->next);
        CHECK(!reset_unborrowed(&a) && !strcmp(sc_intern_str(&table, 1), "first"));
        sc_intern_destroy(&table);
        CHECK(!table.entries && !table.buckets && !table.arena && !table.count);
        unsigned before = slab_frees;
        CHECK(reset_unborrowed(&a) && slab_frees == before + 4);
        CHECK(a.head == head && !head->next && !head->used && !a.total_allocated);
        CHECK(sc_arena_alloc_aligned(&a, 1, 1) == data);
    }
    sc_arena_destroy(&a);
    CHECK(!a.head && slab_frees == 50);
}

typedef struct Model {
    uint32_t count, capacity, slots;
    ScSymId *bucket;
    const char **saved;
    Record **records;
    ScArenaChunk *head;
    size_t total, used, limit, probes;
    unsigned slabs;
} Model;

/* Carry the model cursor across typed records and strings, including
 * padding. The arena's published offsets are only read for comparison. */
static void placement(Model *m, const void *p, size_t size, size_t alignment) {
    ScArena *a = table.arena;
    size_t offset = (m->used + alignment - 1) / alignment * alignment;
    if (offset + size > m->limit) {
        CHECK(a->head && a->head->next == m->head);
        m->head = a->head;
        m->limit = size < 4096 ? 4096 : size;
        ++m->slabs;
        offset = 0;
    }
    m->used = offset + size;
    m->total += size;
    CHECK(a->head == m->head && m->head->cap == m->limit && p == m->head->data + offset);
    CHECK(m->head->used == m->used && a->total_allocated == m->total);
}

static uint32_t place_id(Model *m, uint32_t id, uint64_t hash) {
    uint32_t slot = hash % m->slots;
    while (m->bucket[slot]) {
        ++m->probes;
        slot = (slot + 1) % m->slots;
    }
    m->bucket[slot] = id;
    return slot;
}

static void snapshot(const Model *m) {
    CHECK(table.entry_cap == m->capacity && table.bucket_cap == m->slots && table.count == m->count);
    CHECK(!memcmp(table.buckets, m->bucket, m->slots * sizeof(ScSymId)));
    const struct StorageEntry *checked = (const struct StorageEntry *)(table.entries + m->capacity);
    for (ScSymId id = 1; id <= m->count; ++id) {
        uint8_t bytes[KEY_MAX];
        size_t n = make_key(id, bytes);
        uint64_t h = reference_hash(bytes, n);
        const char *p = m->saved[id];
        CHECK(sc_intern_str(&table, id) == p && sc_intern_len(&table, id) == n);
        CHECK(table.entries[id].hash == h && !memcmp(p, bytes, n) && !p[n]);
        CHECK(checked[id].text.ptr == (const uint8_t *)p && checked[id].text.len == n && checked[id].hash == h);
        if (id % RECORD_INTERVAL == 0) {
            Record *r = m->records[id / RECORD_INTERVAL];
            CHECK(r->sequence == id && r->inverse == ~id);
        }
    }
}

static void duplicate(const Model *m, ScSymId id) {
    uint8_t bytes[KEY_MAX];
    size_t n = make_key(id, bytes);
    CHECK(sc_intern_n(&table, (const char *)bytes, n) == id);
    CHECK(table.count == m->count && table.arena->head == m->head && m->head->used == m->used);
    CHECK(table.arena->total_allocated == m->total && sc_intern_str(&table, id) == m->saved[id]);
}

static void stress(uint32_t count) {
    ScArena a;
    sc_arena_init(&a, 4096);
    sc_intern_init(&table, &a, 1);
    Model m = { .capacity = 16, .slots = 32 };
    m.bucket = calloc(m.slots, sizeof *m.bucket);
    m.saved = calloc(count + 1, sizeof *m.saved);
    m.records = calloc(count / RECORD_INTERVAL + 1, sizeof *m.records);
    CHECK(m.bucket && m.saved && m.records);
    unsigned growths = 0, rehashes = 0;
    uint8_t bytes[KEY_MAX];
    for (ScSymId id = 1; id <= count; ++id) {
        if (id * 10 >= m.slots * 7) {
            duplicate(&m, 1);
            CHECK(replacements == ++rehashes);
            m.slots *= 2;
            free(m.bucket);
            m.bucket = calloc(m.slots, sizeof *m.bucket);
            CHECK(m.bucket);
            for (ScSymId j = 1; j < id; ++j) {
                size_t n = make_key(j, bytes);
                place_id(&m, j, reference_hash(bytes, n));
            }
            snapshot(&m);
        }
        if (id % RECORD_INTERVAL == 0) {
            Record *r = sc_arena_alloc(&a, Record);
            placement(&m, r, sizeof *r, alignof(Record));
            CHECK(!r->sequence && !r->inverse);
            *r = (Record){ id, ~id };
            m.records[id / RECORD_INTERVAL] = r;
        }
        size_t n = make_key(id, bytes);
        uint64_t hash = reference_hash(bytes, n);
        if (id <= 128) CHECK(hash % 256 == 255);
        uint32_t slot = place_id(&m, id, hash);
        CHECK(sc_intern_n(&table, (const char *)bytes, n) == id);
        m.count = id;
        CHECK(table.count == id && table.buckets[slot] == id);
        m.saved[id] = sc_intern_str(&table, id);
        placement(&m, m.saved[id], n + 1, 1);
        if (id == m.capacity) {
            m.capacity *= 2;
            CHECK(moves == ++growths);
            snapshot(&m);
        }
        if (id % 8 == 0) duplicate(&m, id);
    }
    snapshot(&m);
    CHECK(moves == growths && replacements == rehashes && m.probes >= 8128);
    printf("%u keys, %u oversized, %u records, %u moves, %u duplicate rehashes, "
           "%zu probe steps, %u slabs, %zu bytes\n", count, count / 4093, count / RECORD_INTERVAL,
           moves, replacements, m.probes, m.slabs, m.total);
    free(m.saved);
    free(m.records);
    free(m.bucket);
    sc_intern_destroy(&table);
    sc_arena_destroy(&a);
    CHECK(slab_frees == 50 + 2 * m.slabs);
}

int main(int argc, char **argv) {
    CHECK(argc == 2 && (!strcmp(argv[1], "100000") || !strcmp(argv[1], "1000000")));
    cycles();
    stress(!strcmp(argv[1], "100000") ? 100000 : 1000000);
    return 0;
}
