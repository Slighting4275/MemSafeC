/* Focused white-box + black-box invariant test for the production storage bundle:
 *  - Power-of-two capacity bounds and SC_INTERN_MAX_CAP / overflow abort guards
 *  - Full WF(ScInterner) invariant checks (power-of-two caps, <70% load factor,
 *    vacant bucket guarantee, exact [1..count] <-> occupied-bucket bijection,
 *    linear-probe reachability, hash integrity, committed ScArena backing)
 *  - Multi-rehash and entry_cap doubling stress + hash-bucket collision clustering
 *  - Duplicate lookup stability (ID + arena pointer monotonicity) and binary/empty keys
 *  - Transactional publication order (no provisional count before checked append,
 *    exact WF preservation if checked append aborts)
 */
#include "common/arena.h"
#include "common/intern.h"

#include <fcntl.h>
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static void fail_at(const char *expr, int line) {
    fprintf(stderr, "FAIL [intern_wf_test:%d]: %s\n", line, expr);
    exit(1);
}

#define CHECK(cond) do { if (!(cond)) fail_at(#cond, __LINE__); } while (0)

static void check_wf_interner(const ScInterner *intern);

static ScInterner *g_observed_intern = nullptr;
static uint32_t g_expected_count_in_copy = 0;
static bool g_copy_hook_fired = false;
static bool g_abort_copy_next = false;
static jmp_buf g_copy_abort_jmp;

/* Keep reference-only arithmetic and hash oracles out of the production namespace. */
#define sc_intern_init reference_sc_intern_init
#define sc_intern_destroy reference_sc_intern_destroy
#define sc_intern_n reference_sc_intern_n
#define sc_intern reference_sc_intern
#define sc_intern_str reference_sc_intern_str
#define sc_intern_len reference_sc_intern_len
#include "../src/common/intern.c"
#undef sc_intern_init
#undef sc_intern_destroy
#undef sc_intern_n
#undef sc_intern
#undef sc_intern_str
#undef sc_intern_len

/* Only the two observed calls use an instrumented host. All other calls
 * resolve to the same four release objects linked into the compiler. */
bool sc_storage_observe = true;
void sc_storage_before_copy(const ScInterner *table) {
    CHECK(table == g_observed_intern);
    CHECK(table->count == g_expected_count_in_copy);
    check_wf_interner(table);
    g_copy_hook_fired = true;
    if (g_abort_copy_next) {
        g_abort_copy_next = false;
        longjmp(g_copy_abort_jmp, 1);
    }
}

#define SC_STORAGE_TEST
#define sc_intern_init observed_sc_intern_init
#define sc_intern_destroy observed_sc_intern_destroy
#define sc_intern_n observed_sc_intern_n
#define sc_intern observed_sc_intern
#define sc_intern_str observed_sc_intern_str
#define sc_intern_len observed_sc_intern_len
#include "../src/common/intern_host.c"
#undef sc_intern_init
#undef sc_intern_destroy
#undef sc_intern_n
#undef sc_intern
#undef sc_intern_str
#undef sc_intern_len
#undef SC_STORAGE_TEST

static bool is_pow2_u32(uint32_t v) {
    return v != 0U && (v & (v - 1U)) == 0U;
}

static bool ptr_in_arena(const ScArena *arena, const void *ptr, size_t len) {
    if (arena == nullptr || ptr == nullptr) {
        return false;
    }
    const uint8_t *p = (const uint8_t *)ptr;
    for (const ScArenaChunk *c = arena->head; c != nullptr; c = c->next) {
        if (p >= c->data && p <= c->data + c->used) {
            size_t rem = (size_t)((c->data + c->used) - p);
            if (len <= rem) {
                return true;
            }
        }
    }
    return false;
}

static void check_wf_interner(const ScInterner *intern) {
    CHECK(intern != nullptr);
    CHECK(intern->arena != nullptr);
    CHECK(intern->entries != nullptr);
    CHECK(intern->buckets != nullptr);

    /* WF_cap */
    CHECK(is_pow2_u32(intern->entry_cap));
    CHECK(intern->entry_cap >= SC_INTERN_MIN_CAP && intern->entry_cap <= SC_INTERN_MAX_BUCKET_CAP);
    CHECK(is_pow2_u32(intern->bucket_cap));
    CHECK(intern->bucket_cap >= SC_INTERN_MIN_CAP * 2U && intern->bucket_cap <= SC_INTERN_MAX_BUCKET_CAP);
    CHECK(intern->count < intern->entry_cap);

    /* WF_load: strict < 70% load factor guarantees vacant slots */
    CHECK((uint64_t)intern->count * 10ULL < (uint64_t)intern->bucket_cap * 7ULL);
    CHECK(intern->count < intern->bucket_cap);

    /* WF_bijection + linear-probe reachability */
    uint8_t *seen = calloc((size_t)intern->count + 1U, 1);
    CHECK(seen != nullptr);
    uint32_t occupied = 0;
    uint32_t vacant = 0;
    uint32_t mask = intern->bucket_cap - 1U;

    for (uint32_t s = 0; s < intern->bucket_cap; ++s) {
        ScSymId id = intern->buckets[s];
        if (id == SC_SYM_NONE) {
            vacant++;
            continue;
        }
        CHECK(id >= 1U && id <= intern->count);
        CHECK(seen[id] == 0);
        seen[id] = 1;
        occupied++;
    }
    CHECK(vacant >= 1U);
    CHECK(occupied == intern->count);

    for (uint32_t id = 1U; id <= intern->count; ++id) {
        CHECK(seen[id] == 1);
        const ScInternEntry *e = &intern->entries[id];
        /* WF_entries */
        CHECK(e->str != nullptr);
        CHECK(ptr_in_arena(intern->arena, e->str, e->len + 1U));
        CHECK(e->str[e->len] == '\0');
        CHECK(e->hash == sc_fnv1a(e->str, e->len));

        /* Probe chain from initial slot must reach id before any SC_SYM_NONE. */
        uint32_t slot = (uint32_t)e->hash & mask;
        uint32_t steps = 0;
        bool found = false;
        while (intern->buckets[slot] != SC_SYM_NONE) {
            if (intern->buckets[slot] == id) {
                found = true;
                break;
            }
            slot = (slot + 1U) & mask;
            steps++;
            CHECK(steps < intern->bucket_cap);
        }
        CHECK(found);
    }
    free(seen);
}

static void expect_abort(const char *label, void (*fn)(void)) {
    fflush(stdout);
    fflush(stderr);
    int pipefd[2] = { -1, -1 };
    CHECK(pipe(pipefd) == 0);
    pid_t pid = fork();
    CHECK(pid >= 0);
    if (pid == 0) {
        close(pipefd[0]);
        dup2(pipefd[1], STDERR_FILENO);
        close(pipefd[1]);
        fn();
        _exit(0);
    }
    close(pipefd[1]);
    char errbuf[512] = {};
    size_t total = 0;
    for (;;) {
        char tmp[128];
        ssize_t n = read(pipefd[0], tmp, sizeof(tmp));
        if (n <= 0) break;
        size_t copy = (size_t)n;
        if (total < sizeof(errbuf) - 1U) {
            size_t space = (sizeof(errbuf) - 1U) - total;
            if (copy > space) copy = space;
            memcpy(errbuf + total, tmp, copy);
            total += copy;
        }
    }
    close(pipefd[0]);
    errbuf[total] = '\0';

    int status = 0;
    CHECK(waitpid(pid, &status, 0) == pid);
    bool aborted = WIFSIGNALED(status) &&
                   (WTERMSIG(status) == SIGABRT || WTERMSIG(status) == SIGILL ||
                    WTERMSIG(status) == SIGTRAP || WTERMSIG(status) == SIGKILL);
    if (!aborted || strstr(errbuf, "safec23: fatal: out of memory in string interner") == nullptr) {
        fprintf(stderr, "FAIL [intern_wf_test] %s: status=0x%x exited=%d code=%d sig=%d err='%s'\n",
                label, status, WIFEXITED(status), WIFEXITED(status) ? WEXITSTATUS(status) : -1,
                WIFSIGNALED(status) ? WTERMSIG(status) : 0, errbuf);
        exit(1);
    }
}

static void abort_next_pow2_over_max(void) {
    (void)sc_next_pow2(SC_INTERN_MAX_CAP + 1U);
}

static void abort_next_pow2_u32_max(void) {
    (void)sc_next_pow2(UINT32_MAX);
}

static void abort_init_over_max(void) {
    ScArena arena = {};
    sc_arena_init(&arena, 4096);
    ScInterner intern = {};
    sc_intern_init(&intern, &arena, SC_INTERN_MAX_CAP + 1U);
}

static void abort_init_u32_max(void) {
    ScArena arena = {};
    sc_arena_init(&arena, 4096);
    ScInterner intern = {};
    sc_intern_init(&intern, &arena, UINT32_MAX);
}

static void abort_rehash_zero(void) {
    ScArena arena = {};
    sc_arena_init(&arena, 4096);
    ScInterner intern = {};
    reference_sc_intern_init(&intern, &arena, 16);
    sc_intern_rehash(&intern, 0U);
}

static void abort_rehash_non_pow2(void) {
    ScArena arena = {};
    sc_arena_init(&arena, 4096);
    ScInterner intern = {};
    reference_sc_intern_init(&intern, &arena, 16);
    sc_intern_rehash(&intern, 48U);
}

static void abort_rehash_at_max_bucket_cap(void) {
    /* Synthetic boundary state at bucket_cap == 2^31 right at the 70% threshold:
     * 1503238554 * 10 = 15032385540 >= 2147483648 * 7 = 15032385536.
     * Must abort on bucket_cap ceiling without wrapping uint32_t. */
    ScInterner intern = {
        .count = 1503238553U,
        .entry_cap = SC_INTERN_MAX_BUCKET_CAP,
        .bucket_cap = SC_INTERN_MAX_BUCKET_CAP,
    };
    (void)reference_sc_intern_n(&intern, "overflow", 8);
}

static void abort_count_u32_max_no_wrap(void) {
    /* Verify (uint64_t)count + 1ULL widens BEFORE adding 1 so UINT32_MAX
     * cannot wrap to 0 and bypass the load-factor check. */
    ScInterner intern = {
        .count = UINT32_MAX,
        .entry_cap = SC_INTERN_MAX_BUCKET_CAP,
        .bucket_cap = SC_INTERN_MAX_BUCKET_CAP,
    };
    (void)reference_sc_intern_n(&intern, "wrap", 4);
}

static void test_cap_boundaries_and_overflow_guards(void) {
    CHECK(sc_next_pow2(0U) == 16U);
    CHECK(sc_next_pow2(1U) == 16U);
    CHECK(sc_next_pow2(15U) == 16U);
    CHECK(sc_next_pow2(16U) == 16U);
    CHECK(sc_next_pow2(17U) == 32U);
    CHECK(sc_next_pow2(31U) == 32U);
    CHECK(sc_next_pow2(32U) == 32U);
    CHECK(sc_next_pow2(33U) == 64U);
    CHECK(sc_next_pow2(SC_INTERN_MAX_CAP - 1U) == SC_INTERN_MAX_CAP);
    CHECK(sc_next_pow2(SC_INTERN_MAX_CAP) == SC_INTERN_MAX_CAP);

    const uint32_t caps[] = {0, 1, 15, 16, 17, 31, 32, 33, SC_INTERN_MAX_CAP-1, SC_INTERN_MAX_CAP};
    for (size_t i = 0; i < sizeof caps / sizeof *caps; ++i) {
        struct StorageTables sizes = storage_init(caps[i], STRIDE);
        CHECK(sizes.entries == sc_next_pow2(caps[i]));
        CHECK(sizes.buckets == 2U * sizes.entries);
    }
    /* Growth decisions precede every table read. Exercise the actual
     * checked threshold with value-only requests and no backing arrays. */
    for (unsigned i = 0; i < 3; ++i) {
        const uint32_t cap = i ? SC_INTERN_MAX_BUCKET_CAP : SC_INTERN_MAX_CAP;
        uint32_t count = i == 2 ? UINT32_MAX : (uint32_t)((uint64_t)cap * 7 / 10);
        struct StorageResult r = storage_intern((sc_slice_c_struct_StorageEntry){}, count, cap, STRIDE,
            (sc_slice_c_uint32_t){nullptr,cap}, (sc_slice_uint8_t){}, 0, 4096, (sc_slice_c_uint8_t){});
        CHECK(r.status == (i ? ST_INVALID : ST_BUCKETS));
        if (!i) CHECK(r.growth.buckets == SC_INTERN_MAX_BUCKET_CAP &&
                      r.growth.bucket_bytes == (size_t)SC_INTERN_MAX_BUCKET_CAP * sizeof(ScSymId));
    }
    uint32_t bad[48] = {};
    struct StorageEntry sentinel = {};
    CHECK(!storage_rehash((sc_slice_c_struct_StorageEntry){&sentinel, 1}, (sc_slice_uint32_t){bad, 0}));
    CHECK(!storage_rehash((sc_slice_c_struct_StorageEntry){&sentinel, 1}, (sc_slice_uint32_t){bad, 48}));

    expect_abort("next_pow2_over_max", abort_next_pow2_over_max);
    expect_abort("next_pow2_u32_max", abort_next_pow2_u32_max);
    expect_abort("init_over_max", abort_init_over_max);
    expect_abort("init_u32_max", abort_init_u32_max);
    expect_abort("rehash_zero", abort_rehash_zero);
    expect_abort("rehash_non_pow2", abort_rehash_non_pow2);
    expect_abort("rehash_at_max_bucket_cap", abort_rehash_at_max_bucket_cap);
    expect_abort("count_u32_max_no_wrap", abort_count_u32_max_no_wrap);
}

static void test_rehash_bijection_and_load_factor(void) {
    ScArena arena = {};
    sc_arena_init(&arena, 4096);
    ScInterner intern = {};
    sc_intern_init(&intern, &arena, 0);
    CHECK(intern.entry_cap == 16U);
    CHECK(intern.bucket_cap == 32U);
    check_wf_interner(&intern);

    enum { N = 2600 };
    ScSymId *ids = calloc(N, sizeof(ScSymId));
    const char **ptrs = calloc(N, sizeof(const char *));
    size_t *lens = calloc(N, sizeof(size_t));
    CHECK(ids != nullptr && ptrs != nullptr && lens != nullptr);

    char buf[64] = {};
    uint32_t rehash_count = 0;
    uint32_t entry_grow_count = 0;

    for (uint32_t i = 0; i < N; ++i) {
        int n = snprintf(buf, sizeof(buf), "sym_%04u_payload_%u", i, (i * 2654435761U) & 0xFFFFU);
        CHECK(n > 0);
        uint32_t prev_bcap = intern.bucket_cap;
        uint32_t prev_ecap = intern.entry_cap;

        /* Verify exact 70% threshold for initial bucket_cap == 32:
         * count=22 -> 220 < 224 stays at 32; inserting 23rd -> 230 >= 224 rehashes to 64. */
        if (i == 21U) {
            CHECK(intern.bucket_cap == 32U);
        }

        ScSymId id = sc_intern_n(&intern, buf, (size_t)n);
        CHECK(id == i + 1U);
        ids[i] = id;
        ptrs[i] = sc_intern_str(&intern, id);
        lens[i] = sc_intern_len(&intern, id);
        CHECK(lens[i] == (size_t)n);
        CHECK(memcmp(ptrs[i], buf, (size_t)n + 1U) == 0);

        if (i == 21U) {
            CHECK(intern.bucket_cap == 32U);
        } else if (i == 22U) {
            CHECK(intern.bucket_cap == 64U);
        }

        if (intern.bucket_cap != prev_bcap) {
            CHECK(intern.bucket_cap == prev_bcap * 2U);
            rehash_count++;
            check_wf_interner(&intern);
        }
        if (intern.entry_cap != prev_ecap) {
            CHECK(intern.entry_cap == prev_ecap * 2U);
            entry_grow_count++;
            check_wf_interner(&intern);
        }
        if (i < 160U || (i % 100U) == 0U) {
            check_wf_interner(&intern);
        }
    }

    CHECK(rehash_count >= 7U);     /* 32 -> 64 -> ... -> 4096 */
    CHECK(entry_grow_count >= 8U); /* 16 -> 32 -> ... -> 4096 */
    check_wf_interner(&intern);

    /* Duplicate lookup stability: exact same IDs and unchanged arena pointers across all rehashes. */
    uint32_t count_before = intern.count;
    for (uint32_t i = 0; i < N; ++i) {
        int n = snprintf(buf, sizeof(buf), "sym_%04u_payload_%u", i, (i * 2654435761U) & 0xFFFFU);
        ScSymId again = sc_intern_n(&intern, buf, (size_t)n);
        CHECK(again == ids[i]);
        CHECK(sc_intern_str(&intern, again) == ptrs[i]);
        CHECK(sc_intern_len(&intern, again) == lens[i]);
    }
    for (uint32_t i = N; i > 0; --i) {
        uint32_t idx = i - 1U;
        int n = snprintf(buf, sizeof(buf), "sym_%04u_payload_%u", idx, (idx * 2654435761U) & 0xFFFFU);
        CHECK(n > 0);
        CHECK(sc_intern(&intern, buf) == ids[idx]);
    }
    CHECK(intern.count == count_before);

    /* Empty string, nullptr+0, and embedded-NUL key distinctness. */
    ScSymId empty1 = sc_intern_n(&intern, nullptr, 0);
    ScSymId empty2 = sc_intern(&intern, "");
    CHECK(empty1 != SC_SYM_NONE && empty1 == empty2);
    CHECK(sc_intern_len(&intern, empty1) == 0U);
    CHECK(sc_intern_str(&intern, empty1)[0] == '\0');

    const char bin1[] = {'a', '\0', 'b'};
    const char bin2[] = {'a', '\0', 'c'};
    ScSymId b1 = sc_intern_n(&intern, bin1, sizeof(bin1));
    ScSymId b2 = sc_intern_n(&intern, bin2, sizeof(bin2));
    ScSymId a_only = sc_intern(&intern, "a");
    CHECK(b1 != b2 && b1 != a_only && b2 != a_only);
    CHECK(sc_intern_n(&intern, bin1, sizeof(bin1)) == b1);
    CHECK(sc_intern_n(&intern, bin2, sizeof(bin2)) == b2);
    CHECK(sc_intern_len(&intern, b1) == 3U);
    CHECK(memcmp(sc_intern_str(&intern, b1), bin1, 3U) == 0);
    check_wf_interner(&intern);

    /* Out-of-bounds and SC_SYM_NONE reader safety. */
    CHECK(strcmp(sc_intern_str(&intern, SC_SYM_NONE), "") == 0);
    CHECK(sc_intern_len(&intern, SC_SYM_NONE) == 0U);
    CHECK(strcmp(sc_intern_str(&intern, intern.count + 1U), "") == 0);
    CHECK(sc_intern_len(&intern, intern.count + 1U) == 0U);
    CHECK(strcmp(sc_intern_str(&intern, UINT32_MAX), "") == 0);
    CHECK(sc_intern_len(&intern, UINT32_MAX) == 0U);

    free(ids);
    free(ptrs);
    free(lens);

    sc_intern_destroy(&intern);
    CHECK(intern.arena == nullptr && intern.entries == nullptr && intern.buckets == nullptr);
    CHECK(intern.count == 0U && intern.entry_cap == 0U && intern.bucket_cap == 0U);
    CHECK(strcmp(sc_intern_str(&intern, 1U), "") == 0);
    CHECK(sc_intern_len(&intern, 1U) == 0U);
    sc_arena_destroy(&arena);
}

static void test_collision_clustering_and_transactional_publication(void) {
    ScArena arena = {};
    sc_arena_init(&arena, 4096);
    ScInterner intern = {};
    sc_intern_init(&intern, &arena, 16);

    /* Find 20 distinct strings whose low 5 hash bits all collide on slot 7 (mod 32)
     * to heavily exercise linear probing and rehash chain preservation. */
    ScSymId cluster_ids[20] = {};
    char cluster_keys[20][32] = {};
    size_t found = 0;
    for (uint32_t k = 0; found < 20 && k < 100000U; ++k) {
        char cand[32] = {};
        int n = snprintf(cand, sizeof(cand), "cl_%u", k);
        if (((uint32_t)sc_fnv1a(cand, (size_t)n) & 31U) == 7U) {
            memcpy(cluster_keys[found], cand, (size_t)n + 1U);
            g_observed_intern = &intern;
            g_expected_count_in_copy = intern.count;
            g_copy_hook_fired = false;

            cluster_ids[found] = observed_sc_intern_n(&intern, cand, (size_t)n);
            CHECK(g_copy_hook_fired);
            g_observed_intern = nullptr;
            check_wf_interner(&intern);
            found++;
        }
    }
    CHECK(found == 20U);

    /* Simulate OOM abort inside checked append:
     * Because publication is transactional (copy -> entries[id] -> buckets[slot] -> count=id),
     * aborting inside checked append must leave count, entries, and buckets completely intact. */
    uint32_t count_before = intern.count;
    g_observed_intern = &intern;
    g_expected_count_in_copy = count_before;
    g_copy_hook_fired = false;
    g_abort_copy_next = true;
    bool caught = false;
    if (setjmp(g_copy_abort_jmp) == 0) {
        (void)observed_sc_intern(&intern, "aborted_symbol_never_published");
    } else {
        caught = true;
    }
    g_observed_intern = nullptr;
    g_abort_copy_next = false;

    CHECK(caught);
    CHECK(g_copy_hook_fired);
    CHECK(intern.count == count_before);
    check_wf_interner(&intern);

    /* Confirm every existing clustered key still resolves identically, and the
     * aborted key was never published and now cleanly receives id == count_before + 1. */
    for (size_t i = 0; i < found; ++i) {
        CHECK(sc_intern(&intern, cluster_keys[i]) == cluster_ids[i]);
    }
    ScSymId after_abort = sc_intern(&intern, "aborted_symbol_never_published");
    CHECK(after_abort == count_before + 1U);
    CHECK(strcmp(sc_intern_str(&intern, after_abort), "aborted_symbol_never_published") == 0);
    check_wf_interner(&intern);

    /* Force rehash of the collided cluster and verify all keys survive intact. */
    for (int i = 0; i < 40; ++i) {
        char buf[32] = {};
        snprintf(buf, sizeof(buf), "pad_%d", i);
        (void)sc_intern(&intern, buf);
    }
    CHECK(intern.bucket_cap >= 128U);
    check_wf_interner(&intern);
    for (size_t i = 0; i < found; ++i) {
        CHECK(sc_intern(&intern, cluster_keys[i]) == cluster_ids[i]);
    }
    CHECK(sc_intern(&intern, "aborted_symbol_never_published") == after_abort);

    sc_intern_destroy(&intern);
    sc_arena_destroy(&arena);
}

int main(void) {
    test_cap_boundaries_and_overflow_guards();
    test_rehash_bijection_and_load_factor();
    test_collision_clustering_and_transactional_publication();
    puts("PASS [intern_wf_test] cap boundaries, overflow guards, rehash bijection, load factor, transactional publication");
    return 0;
}
