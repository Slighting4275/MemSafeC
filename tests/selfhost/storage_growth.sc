#include "storage_api.h"

/* Grow the exposed slices on each retry. Keep the immutable key material
 * separate from the mutable append destination and check every copied byte. */
int main(void) {
    struct StoragePlan p = storage_plan(5, 18, 32, 3, 4, 3, false);
    if (p.status != ST_OK || p.offset != 6 || p.end != 18 || p.size != 12) return 1;
    p = storage_plan(5, 17, 8, 3, 4, 3, true);
    if (p.status != ST_SLAB || p.capacity != 13 || p.end != 13) return 2;
    p = storage_plan(0, 0, 4, SIZE_MAX, 2, 1, false);
    if (p.status != ST_INVALID) return 3;
    p = storage_plan(0, 0, 4, 1, SIZE_MAX, 1, true);
    if (p.status != ST_INVALID) return 4;
    p = storage_plan(SIZE_MAX, SIZE_MAX, 4, 1, 1, 2, false);
    if (p.status != ST_INVALID) return 5;
    p = storage_plan(SIZE_MAX, SIZE_MAX, 4, 1, 1, 1, false);
    if (p.status != ST_SLAB || p.capacity != 4 || p.end != 1) return 6;

    struct StorageTables sizes = storage_init(1, sizeof(struct StorageEntry));
    if (sizes.entries != 16 || sizes.buckets != 32) return 7;
    uint32_t cap = sizes.entries;
    uint32_t slots = sizes.buckets;
    struct StorageEntry live[128] = {};
    uint32_t buckets[256] = {};
    uint8_t bytes[4096] = {};
    const uint8_t[_Slice] keys = "A\0BCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789..................";
    size_t used = 0;
    size_t available = 1;
    uint32_t count = 0;
    uint32_t probes = 0;
    uint32_t rehashes = 0;
    uint32_t grows = 0;
    uint32_t slabs = 0;

    while (count < 80) {
        size_t n = count;
        uint64_t hash = 14695981039346656037ULL;
        for (size_t i = 0; i < n; ++i) hash = (hash ^ keys[i]) * 1099511628211ULL;
        bytes[used] = 99;
        struct StorageResult r = storage_intern(live[..count + 1], count, cap, sizeof(struct StorageEntry),
            buckets[..slots], bytes[..available], used, 64, keys[..n]);
        if (r.status == ST_BUCKETS) {
            if (bytes[used] != 99 || r.growth.buckets != slots * 2 ||
                r.growth.bucket_bytes != slots * 2 * sizeof(uint32_t)) return 8;
            slots = r.growth.buckets;
            for (uint32_t i = 0; i < slots; ++i) buckets[i] = 0;
            if (!storage_rehash(live[..count + 1], buckets[..slots])) return 9;
            uint32_t expected[256] = {};
            for (uint32_t id = 1; id <= count; ++id) {
                uint32_t home = (uint32_t)(live[id].hash % slots);
                while (expected[home] != 0) home = (home + 1) % slots;
                expected[home] = id;
            }
            for (uint32_t i = 0; i < slots; ++i) if (buckets[i] != expected[i]) return 17;
            ++rehashes;
            continue;
        }
        if (r.status == ST_ENTRIES) {
            if (bytes[used] != 99 || r.growth.entries != cap * 2 ||
                r.growth.entry_bytes != cap * 2 * sizeof(struct StorageEntry)) return 10;
            cap = r.growth.entries;
            ++grows;
            continue;
        }
        if (r.status == ST_SLAB) {
            if (bytes[used] != 99 || r.append.end != n + 1 || used + n + 1 <= available) return 11;
            available += r.append.capacity;
            ++slabs;
            continue;
        }
        uint32_t slot = (uint32_t)(hash % slots);
        while (buckets[slot] != 0) {
            if (++probes > 6400) return 12;
            slot = (slot + 1) % slots;
        }
        if (r.status != ST_OK || r.id != count + 1 || r.slot != slot || r.hash != hash ||
            r.append.offset != used || r.append.end != used + n + 1 || bytes[used+n] != 0) return 13;
        for (size_t i = 0; i < n; ++i) if (bytes[used+i] != keys[i]) return 14;
        used = r.append.end;
        ++count;
        live[count].text = keys[..n];
        live[count].hash = hash;
        buckets[slot] = count;
        sc_print_u64(hash);
        sc_print(" ");
        sc_print_u64(slot);
        sc_print("\n");
    }
    for (uint32_t id = 1; id <= count; ++id) {
        struct StorageResult found = storage_intern(live[..count + 1], count, cap, sizeof(struct StorageEntry),
            buckets[..slots], bytes[..used], used, 64, keys[..id - 1]);
        if (found.status != ST_FOUND || found.id != id || found.hash != live[id].hash) return 15;
    }
    if (probes == 0 || rehashes != 2 || grows != 3 || slabs == 0 || used != 3240) return 16;
    sc_print("80 keys, 80 hits, 3240 bytes\n");
    return 0;
}
