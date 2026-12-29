#include "storage_api.h"

static constexpr uint32_t MAX_INITIAL = 1073741824U;
static constexpr uint32_t MAX_TABLE = 2147483648U;

static bool power_of_two(size_t n) {
    return n != 0 && n <= MAX_TABLE && (n & (n - 1)) == 0;
}

/* Zero bytes signal an unrepresentable allocation. The host supplies the
 * combined width of the public record and its checked spelling view. */
static size_t allocation(size_t count, size_t width) {
    if (width == 0 || count > SIZE_MAX / width) return 0;
    return count * width;
}

struct StorageTables storage_init(uint32_t requested, size_t stride) {
    struct StorageTables sizes = {};
    if (requested > MAX_INITIAL) return sizes;
    uint32_t cap = 16;
    while (cap < requested) cap *= 2;
    sizes.entries = cap;
    sizes.buckets = cap * 2;
    sizes.entry_bytes = allocation(cap, stride);
    sizes.bucket_bytes = allocation(sizes.buckets, sizeof(uint32_t));
    return sizes;
}

static uint64_t spelling_hash(const uint8_t[_Slice] text) {
    uint64_t hash = 14695981039346656037ULL;
    for (size_t i = 0; i < text.len; ++i) {
        hash ^= text[i];
        hash *= 1099511628211ULL;
    }
    return hash;
}

static bool same_text(const uint8_t[_Slice] a, const uint8_t[_Slice] b) {
    if (a.len != b.len) return false;
    for (size_t i = 0; i < a.len; ++i) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

/* live includes the unused record at index zero. Rebuild in ID order. */
bool storage_rehash(const struct StorageEntry[_Slice] live, uint32_t[_Slice] fresh) {
    if (!power_of_two(fresh.len) || live.len == 0 || live.len > fresh.len) return false;
    uint32_t mask = (uint32_t)fresh.len - 1;
    for (uint32_t id = 1; id < live.len; ++id) {
        uint32_t slot = (uint32_t)live[id].hash & mask;
        size_t steps = 0;
        while (fresh[slot] != 0) {
            if (++steps == fresh.len) return false;
            slot = (slot + 1) & mask;
        }
        fresh[slot] = id;
    }
    return true;
}

struct StorageResult storage_intern(const struct StorageEntry[_Slice] live, uint32_t count,
                                    size_t capacity, size_t stride, const uint32_t[_Slice] buckets,
                                    uint8_t[_Slice] bytes, size_t used, size_t standard,
                                    const uint8_t[_Slice] text) {
    struct StorageResult r = { .status = ST_INVALID };
    uint64_t next = (uint64_t)count + 1ULL;
    if (!power_of_two(buckets.len) || !power_of_two(capacity)) return r;
    /* A duplicate at the threshold must replace the buckets too. */
    if (next * 10ULL >= (uint64_t)buckets.len * 7ULL) {
        if (buckets.len > MAX_TABLE / 2) return r;
        r.growth.buckets = (uint32_t)buckets.len * 2;
        if (r.growth.buckets <= count) return r;
        r.growth.bucket_bytes = allocation(r.growth.buckets, sizeof(uint32_t));
        if (r.growth.bucket_bytes != 0) r.status = ST_BUCKETS;
        return r;
    }
    if (live.len != next || count >= capacity) return r;
    r.hash = spelling_hash(text);
    uint32_t mask = (uint32_t)buckets.len - 1;
    uint32_t slot = (uint32_t)r.hash & mask;
    size_t steps = 0;
    while (buckets[slot] != 0) {
        uint32_t id = buckets[slot];
        if (id > count || ++steps > count) return r;
        if (live[id].hash == r.hash && same_text(live[id].text, text)) {
            r.status = ST_FOUND;
            r.id = id;
            return r;
        }
        slot = (slot + 1) & mask;
    }
    if (next >= capacity) {
        if (capacity > MAX_TABLE / 2) return r;
        r.growth.entries = (uint32_t)capacity * 2;
        if (next >= r.growth.entries) return r;
        r.growth.entry_bytes = allocation(r.growth.entries, stride);
        if (r.growth.entry_bytes != 0) r.status = ST_ENTRIES;
        return r;
    }
    r.id = (uint32_t)next;
    r.slot = slot;
    r.append = arena_append(bytes, used, standard, text);
    r.status = r.append.status;
    return r;
}
