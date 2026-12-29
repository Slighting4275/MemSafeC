# String Interner Hardening and Unified Inductive Proof (`WF(ScInterner)`)

The 11.4b candidate implements obligation `06b` of row `P06` through
`intern_host.c`, `intern.sc`, `arena_host.c` and `arena.sc`. The C twins
remain independent Stage 0 references. The original argument below
describes their algorithm. Section 4 relates it to the linked units.

## 1. Hazards Closed by Hardening `src/common/intern.c`

1. **Unbounded `sc_next_pow2` / `cap * 2` wrap**: Calling `sc_intern_init` with `initial_cap > (1U << 30)` previously wrapped `sc_next_pow2` or `cap * 2` in `uint32_t` to `0`, violating the power-of-two non-zero `bucket_cap` invariant. Fixed by enforcing `SC_INTERN_MAX_CAP = 1U << 30` in both `sc_next_pow2` and `sc_intern_init`, plus `ckd_mul` on `bucket_cap = cap * 2U`.
2. **Narrow `uint32_t` addition & unchecked byte-size multiplications**: `(uint64_t)(intern->count + 1)` previously added in `uint32_t` before widening, and `entry_cap * 2` / `new_cap * sizeof(ScInternEntry)` / `bucket_cap * sizeof(ScSymId)` lacked checked multiplication. Fixed by computing `uint64_t next_count = (uint64_t)intern->count + 1ULL`, bounding `bucket_cap <= SC_INTERN_MAX_BUCKET_CAP = 1U << 31`, and guarding `entry_cap` doubling and every `entries`/`buckets` byte-size multiplication with `ckd_mul`.
3. **Provisional-count / unmatched-inverse publication window**: Previously `ScSymId id = ++intern->count` executed before `sc_arena_strndup`, initializing `entries[id]`, and writing `buckets[slot] = id`. Fixed by enforcing transactional publication order: `sc_arena_strndup` -> `entries[id] = ...` -> `buckets[slot] = id` -> `intern->count = id` last.
4. **Implicit borrowed-arena lifetime**: Documented explicitly on `ScInterner` and `sc_intern_init`: the borrowed `ScArena *arena` must remain live and append-only (no `sc_arena_reset` or `sc_arena_destroy`) until `sc_intern_destroy`.

## 2. Monotonicity and Global Invariant `WF(ScInterner)`

Let `committed(A)` denote the set of committed byte slices `[c->data, c->data + c->used)` across all chunks in `ScArena A` (which is append-only under the caller precondition: `sc_arena_alloc_aligned` only advances `used` or prepends a fresh chunk without moving or mutating existing committed bytes).

**Monotonicity (`MONO_intern(I, I')`):** Every successful `sc_intern_n` call preserves all existing IDs:
- `I.count <= I'.count`,
- `committed(I.arena) ⊆ committed(I'.arena)`, and
- for every `1 <= id <= I.count`, `I'.entries[id]` has the exact same `(str, len, hash)` pointer and bytes as `I.entries[id]` (value-copied on `realloc` of `entries`; backing bytes untouched in `committed(arena)`).

**Well-Formedness (`WF(I)`):** Holds after `sc_intern_init` and at every boundary between operations until `sc_intern_destroy`:

1. **Power-of-two capacities & bounds (`WF_cap`)**:
   - `entry_cap` is a power of two in `[SC_INTERN_MIN_CAP, SC_INTERN_MAX_BUCKET_CAP]` (`[16, 2^31]`).
   - `bucket_cap` is a power of two in `[32, SC_INTERN_MAX_BUCKET_CAP]` (`[32, 2^31]`).
   - `entries` points to an allocated buffer of at least `entry_cap * sizeof(ScInternEntry)` bytes; `buckets` points to an allocated buffer of at least `bucket_cap * sizeof(ScSymId)` bytes; `entries` and `buckets` are disjoint from each other and from `I.arena` chunks.
   - `count < entry_cap`.
2. **Strict `< 70%` load factor & probe vacancy (`WF_load`)**:
   - `(uint64_t)count * 10ULL < (uint64_t)bucket_cap * 7ULL`.
   - Immediate corollary: `count < bucket_cap` (in fact `bucket_cap - count >= ceil(0.3 * bucket_cap) >= 10`), so at least one bucket holds `SC_SYM_NONE`.
   - Immediate ceiling corollary: since `bucket_cap <= 2^31`, `count <= floor((7 * 2^31 - 1) / 10) = 1,503,238,553 < 2^31 <= UINT32_MAX`, so `(uint64_t)count + 1ULL` never overflows `uint32_t` when `WF_load` holds after pre-insertion check.
3. **Exact bijection & linear-probe chain integrity (`WF_bijection`)**:
   - Every slot `s ∈ [0, bucket_cap)` holds either `SC_SYM_NONE` (`0`) or an `id ∈ [1, count]`.
   - Every `id ∈ [1, count]` appears in **exactly one** slot `slot(id) ∈ [0, bucket_cap)` (exact bijection between `[1..count]` and occupied slots `{s : buckets[s] != SC_SYM_NONE}`).
   - **Linear-probe reachability:** For every `id ∈ [1, count]`, starting from `h0 = (uint32_t)entries[id].hash & (bucket_cap - 1)` and stepping `(p + 1) & (bucket_cap - 1)` reaches `slot(id)` without encountering `SC_SYM_NONE` (deletion is not supported).
   - **Key uniqueness:** For all `1 <= i < j <= count`, the byte sequences `(entries[i].str, entries[i].len)` and `(entries[j].str, entries[j].len)` are distinct.
4. **Arena-backed entry integrity (`WF_entries`)**:
   - For every `1 <= id <= count`:
     - `[entries[id].str, entries[id].str + entries[id].len + 1) ⊆ committed(I.arena)`,
     - `entries[id].str[entries[id].len] == '\0'`, and
     - `entries[id].hash == sc_fnv1a(entries[id].str, entries[id].len)`.

## 3. Induction for the Stage 0 C reference

### Base Case: `sc_intern_init(intern, arena, initial_cap)`

- If `initial_cap > SC_INTERN_MAX_CAP` (`2^30`), aborts via `sc_intern_oom()`.
- Otherwise `sc_next_pow2(initial_cap)` returns a power of two `cap ∈ [16, 2^30]` (bit-smearing on `v - 1 ∈ [16, 2^30 - 1]` yields `2^k - 1` with `5 <= k <= 30`, so `v + 1 = 2^k <= 2^30` with no wrap).
- `ckd_mul(&bucket_cap, cap, 2U)` produces exact power of two `bucket_cap ∈ [32, 2^31]`.
- `ckd_mul` guards both `entry_bytes = cap * sizeof(ScInternEntry)` and `bucket_bytes = bucket_cap * sizeof(ScSymId)` before `calloc(1, ...)`; on allocation failure both locals are freed and `sc_intern_oom()` aborts before modifying `*intern`.
- On success: `count = 0 < cap = entry_cap`, `0 * 10 < bucket_cap * 7`, every bucket is `SC_SYM_NONE` (vacuous bijection for `[1..0]`), and `WF_entries` holds vacuously. Hence `WF(I_0)` holds.

### Inductive Step: `sc_intern_rehash(intern, new_bucket_cap)`

Called only when `WF(I)` holds and `new_bucket_cap = I.bucket_cap * 2U <= SC_INTERN_MAX_BUCKET_CAP`.
- Locally checks `new_bucket_cap` is a non-zero power of two, `new_bucket_cap > I.count`, and `ckd_mul(&bucket_bytes, new_bucket_cap, sizeof(ScSymId))` does not overflow; allocates zeroed `new_buckets` (aborting via `sc_intern_oom()` before modifying `intern` on failure).
- Loop `for (uint32_t id = 1; id <= intern->count; ++id)`:
  - Loop invariant before iteration `id`: `new_buckets` contains each of `{1 .. id - 1}` in exactly one slot, all other slots are `SC_SYM_NONE`, and every placed `k < id` is reachable from `(uint32_t)entries[k].hash & mask` without hitting `SC_SYM_NONE`.
  - Since `id - 1 < count < new_bucket_cap`, at least one slot is `SC_SYM_NONE`; stepping `(slot + 1) & mask` over a power-of-two ring visits all `new_bucket_cap` residues and therefore terminates at a vacant slot in `<= id` steps.
  - Writing `new_buckets[slot] = id` preserves uniqueness and establishes probe reachability for `id` without breaking reachability for any earlier `k < id` (no slot is cleared).
- Replacing `intern->buckets` and `intern->bucket_cap` preserves `entries`, `count`, `WF_cap`, `WF_bijection`, `WF_entries`, and halves load factor (strengthening `WF_load`).

### Inductive Step: `sc_intern_n(intern, s, len)` (and `sc_intern`)

Assume `WF(I)` holds on entry and `(s, len)` is readable (`len == 0` never dereferences `s`).
1. **Hash & load-factor pre-check:** Computes `h = sc_fnv1a(s, len)` and `uint64_t next_count = (uint64_t)I.count + 1ULL` (exact in `uint64_t`; no 32-bit wrap).
   - If `next_count * 10ULL >= (uint64_t)I.bucket_cap * 7ULL`: if `I.bucket_cap > SC_INTERN_MAX_BUCKET_CAP / 2U` (i.e., already at `2^31`), aborts via `sc_intern_oom()`; otherwise rehashes to `2 * I.bucket_cap`, which satisfies `next_count * 10ULL < (2 * I.bucket_cap) * 7ULL` (since `count * 10 < bucket_cap * 7` and `bucket_cap >= 32` implies `(count + 1) * 10 < bucket_cap * 7 + 10 < 2 * bucket_cap * 7`).
   - Thus after step 1, `next_count * 10ULL < (uint64_t)bucket_cap * 7ULL`, so `I.count < next_count < bucket_cap <= 2^31`, guaranteeing both a vacant bucket AND `next_count <= UINT32_MAX`.
2. **Linear-probe lookup:** Starting at `slot = (uint32_t)h & (bucket_cap - 1)`:
   - **Termination:** By `WF_load` (`count < bucket_cap`), at least one bucket is `SC_SYM_NONE`, so the loop visits at most `count + 1` slots and terminates.
   - **Hit (`return existing`):** For every occupied bucket, `WF_bijection` gives `1 <= existing <= count < entry_cap`, and `WF_entries` guarantees `entries[existing].str` is readable for `entries[existing].len` bytes in `committed(arena)`. If `(hash, len, bytes)` match, returns `existing`; state is unchanged (or merely rehashed), so `WF` and `MONO_intern` hold.
   - **Miss (loop exits at `buckets[slot] == SC_SYM_NONE`):** By `WF_bijection` linear-probe reachability, no existing `id ∈ [1..count]` equals `(s, len)` (otherwise it would have been visited before `SC_SYM_NONE`).
3. **Entry table growth (miss only):**
   - If `next_count >= (uint64_t)I.entry_cap`: guards `ckd_mul(&new_cap, I.entry_cap, 2U)`, `next_count < new_cap`, and `ckd_mul(&new_bytes, new_cap, sizeof(ScInternEntry))` before `realloc(I.entries, new_bytes)`. On failure, `realloc` leaves `I.entries` intact and `sc_intern_oom()` aborts. On success, `entries[0..count]` are preserved, `entry_cap = new_cap` is a power of two `<= 2^31`, and `next_count < entry_cap`.
4. **Transactional publication (miss only):**
   - `ScSymId id = (ScSymId)next_count;` (exact since `1 <= next_count < entry_cap <= 2^31`). `intern->count` is still `id - 1`.
   - `char *copy = sc_arena_strndup(intern->arena, s, len);`: allocates `[copy, copy + len + 1) ⊆ committed(arena')` with `copy[len] == '\0'`. On OOM, `sc_arena_oom()` aborts with `count`, `entries[1..count]`, and `buckets` untouched. Existing `entries[1..count].str` remain valid by arena monotonicity.
   - `intern->entries[id] = { .str = copy, .len = len, .hash = h };`: initializes unused slot `id < entry_cap`.
   - `intern->buckets[slot] = id;`: writes the vacant slot found in step 2 (no rehash occurred since step 2).
   - `intern->count = id;`: single commit step publishing `id` simultaneously in `[1..count]` and the occupied-bucket bijection.
   - Post-state satisfies `WF_cap` (`id < entry_cap`), `WF_load` (`next_count * 10 < bucket_cap * 7`), `WF_bijection` (`id` occupies the unique newly-filled slot at the end of its probe chain, distinct from all prior keys), `WF_entries`, and `MONO_intern`.

### Pure Readers & Teardown

- **`sc_intern_str` / `sc_intern_len`**: Guard `id == SC_SYM_NONE || id > intern->count`, returning `""` / `0`. Otherwise `1 <= id <= count < entry_cap`, returning the valid `committed(arena)` pointer / exact `size_t` length without mutation.
- **`sc_intern_destroy`**: Frees `entries` and `buckets` and zeroes all fields (`arena = nullptr`, `entries = nullptr`, `buckets = nullptr`, `count = entry_cap = bucket_cap = 0`), after which `sc_intern_str`/`sc_intern_len` safely return `""`/`0` for all `id`.

## 4. Induction for the host and checked partitions

The release decoder reads the four preprocessed files used to compile
the objects. It matches the shared record and slice layouts, complete
function bodies, private callee identities, comparison and division
wrappers, checked subscripts and the sub-slice trap. The two original
C implementations are rejection inputs. Neither can justify a linked
host or partition.

**Representation.** Strengthen `WF_entries` with a second array of
`StorageEntry` views starting at `entries + entry_cap`. Each live
view agrees with the public record on the byte pointer, length and
hash. The alignment assertion and combined stride place the two arrays
in disjoint parts of one allocation. The checked slice has length
`count + 1`. Index zero is never read. Input bytes must remain readable
across retries and cannot depend on a table that may be replaced.

**Initialization and growth.** Starting at 16, doubling until the
requested capacity is reached stops at or below 2^30. A zero width
or a count above `SIZE_MAX / width` yields no allocation request.
The host checks both extents before publishing either allocation.
Threshold arithmetic widens before adding one. Bucket growth precedes
lookup even on a duplicate. A zeroed replacement receives live IDs
in increasing order using the same hash mask and unit probe step as
lookup. The induction in section 3 gives a vacant slot before a full
cycle. The host replaces the old table only after successful rehash.
On entry growth the new capacity exceeds the next ID. After realloc,
the host reconstructs all live views from the preserved public prefix.
Every retry builds fresh slices. Only scalar requests cross a retry.

**Lookup.** The FNV-1a loop reads below the input length. Equal lengths
bound both byte reads during comparison. Rehash reads only IDs from
one through `live.len - 1`. The probe checks each occupied ID against
the count and stops on a hit or a vacancy. A found ID returns directly.
A miss reserves the next ID and the vacant slot as values.

**Append and publication.** The plan rejects product, terminator and
alignment overflow. It tests the aligned start before subtracting it
from capacity. A successful interval starts at or above prior usage
and ends within the slab. A new slab holds at least the requested size,
starts at zero and links the old head. The host retries on growth before
publishing any ID. Only `ST_OK` copies the bytes and terminator into the
checked interval. The host advances usage to the exact end, translates
the offset relative to that same slab and writes the public record,
its view, the vacant bucket and finally the count. Thus earlier IDs
and bytes survive. A failed allocation or interrupted dry append cannot
publish a provisional ID. Readers and teardown preserve section 3's
contract.

## 5. Evidence and assumptions

[The invariant test](../../tests/intern_wf_test.c) uses the release
objects for ordinary calls and an instrumented copy of the same host
at the pre-copy boundary. [The decoder](../../verification/storage_units.h)
checks the release units with targeted mutations and substitutions.
This written induction assumes C23 semantics, the pinned Fil-C toolchain
and allocator, and a live append-only borrowed arena. It does not
establish a general theorem about arbitrary callers or generated C.

With `06a` discharged in [pp-wf-induction.md](pp-wf-induction.md) and `06b` discharged here, parent row `P06` is discharged under this written-induction boundary. `P07` (directive loop), `P10` (`src/front/parse.c`), mechanized proof, and all non-preprocessor MSC-024 runtime/backend/target obligations remain open.
