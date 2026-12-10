# Loop guards stay in the matchers: range analysis does not absorb them

**Status: accepted (2026-12-10).**

An architecture review (Candidate 7) proposed that range analysis discharge the bounds the native loop matchers check at run time, so the matchers in `src/backend/lir_loops.c` could drop their own guard logic. That could not be settled on paper, so a throwaway census measured it. Most of the guards protect facts that the function does not contain, so no range analysis can prove them. We keep the guards in the matchers and do not merge them into range analysis. One small piece, the backend's own proof for lookahead subscripts, moves into range analysis as a separate change.

## The census

A temporary probe in `lir_loops.c` logged every runtime guard a loop matcher emits and, for the slice it protects, whether range analysis had already proved every subscript of that slice in the loop (`bounds_elided`). It was reverted afterwards and never committed.

- **Baseline:** `bdf9569`.
- **Corpus:** the 111 codegen-identity units outside `tests/fail`, which include the benchmark program (`tests/m10b/bench.sc`) and all four shipping tools (`sc_inspect`, `sc_wav`, `sc_img`, `sc_pack`). 86 of them reach native lowering; the other 25 are checker rejections or Backend A programs. A unit that fails only at link (no `main`) was still lowered and is counted.
- **Targets:** native SSE2, AVX2 and AArch64. The three logs were byte-identical: the guards do not depend on the ISA.
- **Duplicates:** `tests/m16c/planar.sc` includes `tests/m16c/kernels.sc` and `tests/m18a/bounds.sc` includes the `sc_pack` codec, so some loops are counted twice. Counted over distinct source loops, the length guards still split evenly (14 proven, 13 dynamic).

### Loops each matcher lowers

| Family | Loops |
|---|---|
| Vector | 94 |
| Narrow PCM | 25 |
| Byte window | 12 |
| Byte (planar widen and pack) | 9 |
| Lookahead | 5 statements |
| Planar transform | 3 |
| Truncating pack | 3 |
| Byte metrics | 1 |
| Guarded pack | 0 |

The vector and narrow PCM matchers already accept a loop only when range analysis proved every subscript: all 237 of their slice uses are proven. Their runtime checks are only for aliasing and address wrap, so the premise that the matchers prove vector bounds on their own holds only for the versioned families.

### Guards against range analysis

| Guard | Total | Proven today | Local extension | Dynamic regardless |
|---|---|---|---|---|
| Length (`count * stride <= len`; byte, truncating pack, planar) | 39 | 18 | 0 | 21 |
| Byte-window extent | 24 | 1 | 4 | 19 |
| Lookahead subscripts the backend proves itself | 9 | 2 | 7 | 0 |
| **All bounds guards** | **72** | **21 (29%)** | **11 (15%)** | **40 (56%)** |
| Wrap (`count * bytes` overflow, end below base) | 228 | 207 on proven slices | | 21 |
| Alias (slices that may overlap) | 185 | 0 | 0 | 185 |

## Decisions

1. **The matchers keep their guards.** 56% of the bounds guards, and every alias guard, check a fact that is not in the function:
   - **independent slices:** `clamp_bytes`, `wide4`, `transform` and `trunc_bytes` take two slices whose lengths nothing relates;
   - **a fact in the caller:** `img_unpack` and `img_pack` in `sc_img` rely on `main.sc` passing `bytes = pixels * channels`, and nothing inside them ties `input.len` to `red.len`;
   - **data:** `input[source + length]` in `pack_find_matches` reads a position from the match table;
   - **aliasing:** whether two slices overlap is known only at run time.
   Every byte-window loop keeps at least one such access, so no window loop could drop its versioning. The runtime guard is also what lets the fast version keep the scalar loop's behaviour: the scalar continuation still traps at the first out-of-bounds access.
2. **What the merge would delete is small, and runs once per loop.** Of the 2438 lines in `lir_loops.c`, only the lookahead proof (about 100 lines with its `guarded_indices` plumbing in `lir.c`) would go. The 18 proven length guards would need a new condition to skip them, not less code, and `lir_planar_guard` still needs the check for the unproven slices beside them. The 207 wrap checks on proven slices follow from a valid slice never wrapping the address space, but `lir_planar_guard` and the narrow matcher still need them for unproven slices. All of these guards run once on loop entry, not per iteration, so removing them gains no measurable time.
3. **One extraction is worth doing: the lookahead proof moves into range analysis.** After an access `s[c]` succeeds, range analysis records `c < s.len`, and a remaining-length test `s.len - c >= k` then proves `s[c + j]` for each constant `j < k`. That covers the 7 lookahead subscripts the backend now proves on its own (the `sc_pack` decoder and `pack_find_matches`), and the backend's second proof engine, which has to agree with range analysis's rules, goes away. It may also prove 4 of the byte-window extents (`emit_literals`' output, `pack_find_matches`' `at + length`), but their loops keep window versioning for their other access. It is its own change, built test-first. As built, the proof is a native-only mark (`bounds_after_check`), not `bounds_elided`: it holds only for operands evaluated after `s[c]`, and Backend A's C leaves the operands of `|` unsequenced.

## Considered options

- **Merge the matchers' guards into range analysis (the Candidate 7 redesign):** rejected on the numbers above; at most about 4% of `lir_loops.c` would go, and no runtime gain.
- **Interprocedural range analysis**, which would reach the `sc_img` facts in the caller: rejected as far larger than the guards it would remove, which run once per loop.
- **Skip the proven length guards in `lir_planar_guard`:** rejected for now; it adds a condition to save a few instructions on loop entry.

## Consequences

- Future architecture reviews should not propose merging the loop matchers' guards into range analysis without new data: a corpus where the dynamic share is much lower.
- The matchers stay the place where loop versioning, aliasing and wrap guards live.
- **Guarded pack** (`lir_lower_guarded_pack` and its `lir_checked_*` helpers, about 145 lines, added in M16c `cd7be9c`) lowered no loop in the census, and no test or document names it. Truncating pack, added in M16c2 (`8c30e54`), is tried first on the same loops: compiled as of `cd7be9c`, `sc_img`'s packing loop is lowered by truncating pack, not guarded pack. It looks superseded. Whether it is dead needs a coverage run over the whole test suite, not just the identity corpus, before it is removed.
  - **Coverage run (after `3b453b5`):** a temporary probe over the whole `make -j4 test` suite counted 4,069 calls into guarded pack, from about 385 distinct loops, and 0 loops lowered by it. Guarded pack, `guarded_indices` and `lir_loop_index_proven` were then removed (about 175 lines), with every codegen-identity unit byte-identical.

## Delivery

1. This ADR.
2. Range analysis proves lookahead subscripts, and the backend's lookahead proof is deleted.
3. Guarded pack is removed after the full-suite coverage run found it never lowers a loop.
