#ifndef SC_COMMON_STORAGE_API_H
#define SC_COMMON_STORAGE_API_H

#ifdef SC_STORAGE_HOST
#include "common/arena.h"
void sc_storage_add_slab(ScArena *arena, size_t capacity);
[[noreturn]] void sc_storage_arena_oom(void);
#else
#include <stddef.h>
#include <stdint.h>

/* Growth requests and results contain only values. No address into a
 * replaceable table or chunk is returned to the caller. */
enum StorageStatus : uint8_t {
    ST_INVALID, ST_OK, ST_SLAB, ST_BUCKETS, ST_ENTRIES, ST_FOUND
};

struct StoragePlan {
    enum StorageStatus status;
    size_t offset;
    size_t end;
    size_t size;
    size_t capacity;
};

struct StorageEntry {
    const uint8_t[_Slice] text;
    uint64_t hash;
};

struct StorageTables {
    uint32_t entries;
    uint32_t buckets;
    size_t entry_bytes;
    size_t bucket_bytes;
};

struct StorageResult {
    enum StorageStatus status;
    uint32_t id;
    uint32_t slot;
    uint64_t hash;
    struct StoragePlan append;
    struct StorageTables growth;
};

struct StoragePlan storage_plan(size_t used, size_t capacity, size_t standard,
                                size_t count, size_t width, size_t alignment, bool terminate);
void storage_copy(uint8_t[_Slice] dst, const uint8_t[_Slice] text);
struct StoragePlan arena_append(uint8_t[_Slice] bytes, size_t used, size_t standard,
                                const uint8_t[_Slice] text);

struct StorageTables storage_init(uint32_t requested, size_t stride);
bool storage_rehash(const struct StorageEntry[_Slice] live, uint32_t[_Slice] fresh);
struct StorageResult storage_intern(const struct StorageEntry[_Slice] live, uint32_t count,
                                    size_t capacity, size_t stride, const uint32_t[_Slice] buckets,
                                    uint8_t[_Slice] bytes, size_t used, size_t standard,
                                    const uint8_t[_Slice] text);

#endif
#endif
