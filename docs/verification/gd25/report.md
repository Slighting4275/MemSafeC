# MSC-024 GD25 qualification decision

1. **NO** for B. The lifetime derivation still assumes that every actual dynamic query, writer and last read belongs to the framed transition system.
2. **YES** for A under the [stated host and source-decoding foundations](rules.md). R01–R13 start with the actual private objects and finish at all three member bindings.
3. **YES** for all six initializer orders and applicable failure prefixes. No full-route failure qualification follows.
4. **YES** for ownership, literal lifetime and preservation through the initial calls. **NO** for unrestricted later preservation.
5. **NO** across B. **YES** for A. All 18 initial dynamic positions use 78→83. Growth is excluded there. General dynamic applicability is open.
6. **NO** for all consumers. The ten direct comparisons are identified. Both operands and the lifetime of every comparison still need proof in general.
7. **NO** for universal insertion. There are 0 fully established sites among 40.
8. **YES** for six local writer frames among the historical 52 candidates. **NO** for a universal interner storage writer. The distinction is material to primitive h.
9. **NO** for T2 Class 6 and **NO** for Class 7. The two Class 5 results remain T2 and sc_pp_text under their original contracts.
10. **NO** for historical elimination. The named interner leaves external-writers, caller-inputs and last-uses remain. No original h leaf has been removed.
11. **NO** for closure of an original primitive h obligation or MSC-024 acceptance requirement.

## Production result

[The implementation](ancestry.txt) is c947dfbddde9114cf1d10102324f758ef8db03fc. Its sole parent is 739e4cc02ed7ad4e2195f02e44a42c3eaf009668 on the GD24 composition branch. The newly isolated verification/msc024-bindgen-route branch preserves the exact GD23 implementation, GD23 documentation, GD24 implementation and GD24 documentation sequence. The two earlier documentation steps changed only documentation. The reference replay used a detached ce79946f22365500de5aea3a9b9b884255e42298 checkout with review-only inputs kept separately. No source from any prior worktree was replaced.

The new guard at [span.c:38](../../../src/common/span.c#L38) prevents an unrepresentable line count from leaving a zero-sized index. See the [specification](rules.md) for the counterexample, proof, host contracts, extent caveats and why no token-vector code was changed. The manifest changes in exactly one of the 55 production units. The new control and source-manager stop call change the effect inventory. The named graph remains at 1,338 definitions and 5,018 rows. No language features, optimization settings, backend selection or replacement order changed.

A means the complete private initializer. B includes malformed, recursive and successful inputs through the last required use and exit. C is global site coverage. A pre-entry CLI failure to open the output produces SC0006 and never calls sc_run_bindgen. Bindgen returns before generic frontend processing and MIR scope entry. The frontend has a distinct owner, subsequent units and, potentially, buffers. It can reuse the shape of the fresh file proof, the indexed prefix, the query and publication lemmas and the frame rules subject to its actual roots and configuration.

### Orders

A, B and C in the sequence column denote .defined, .va_args and .va_opt, respectively. The letters in this table denote calls, independently of the three result scopes. The three IDs are given in fixed field order. K denotes 78→83. Each call publishes E before B. The placement list is in evaluation order. Every final prefix has three entries and 31 used arena bytes.

| Calls | Counts before | E / buckets | IDs | Edges | Published slots | Last consumer | Replay |
|---|---|---|---|---|---|---|---|
| ABC | 0,1,2 | 256 / 512 | 1,2,3 | K K K | 258,336,34 | family checked, B open | pass |
| ACB | 0,1,2 | 256 / 512 | 1,3,2 | K K K | 258,34,336 | family checked, B open | pass |
| BAC | 0,1,2 | 256 / 512 | 2,1,3 | K K K | 336,258,34 | family checked, B open | pass |
| BCA | 0,1,2 | 256 / 512 | 3,1,2 | K K K | 336,34,258 | family checked, B open | pass |
| CAB | 0,1,2 | 256 / 512 | 2,3,1 | K K K | 34,258,336 | family checked, B open | pass |
| CBA | 0,1,2 | 256 / 512 | 3,2,1 | K K K | 34,336,258 | family checked, B open | pass |

See [permutations](permutations.tsv), [the independent prefix](orders.tsv), [the complete checker output](lifetime.tsv), [variadic comparisons](consume.tsv) and [dynamic cuts](scan.tsv). In the review family X differs from defined, the body recognizes __VA_OPT__ after rejecting __VA_ARGS__ at that token and recognizes __VA_ARGS__ on the next identifier. This is a strict subset of actual consumer histories.

### Failure prefixes

[The failure inventory](failures.tsv) separates service calls, null results, terminal stops, ordinary errors and still conditional paths. For any of A, B or C chosen first, header or data allocation may fail before any publication. Failure of data allocation frees the header. There is no allocation left to fail in the other two insertions or between publications. Failures of the initial tables, manager, temporary, copies or index occur earlier. A rejected file open, seek or size emits SC0005 and returns false after cleanup. Subsequent macro-array and EOF reallocations can stop. For arbitrary preprocessing and parsing failure, the caller's false exit and destructor sequence are known. Validity of every resource at that point is open.

### First open connection and counts

The longest common successful segment goes from bindgen.c:57 through the entire initializer, both builtin definitions and the initial root lexer state via pp.c:1043. Load failures, terminal prefixes and a whitespace family reach their applicable exits. The first fork left outside the general committed proof is the non-whitespace branch at lex.c:355. The exact missing implication is preservation of the file, cursor, vector and symbol invariant at lex.c:339–340 for every previous iteration. The review verifies skip arithmetic and the conditional identifier transition at :410–411. It does not establish every predecessor, capacity guard or diagnostic return. The smallest remaining step is to establish the raw push extent and replacement frame at lex.c:21–32 for every possible caller prefix, then compose that postcondition with the scan's back edge. The [capacity boundary](rules.md) is a concrete example of an inequality which does not follow from the file-length bound alone.

[The dashboard](dashboard.tsv) compares unchanged denominators. [Route rows](route-ledger.tsv) R01–R13 are 13 new internal prefix checks, all discharged by direct checks or inherited kernels with substitutions. R14 is the successful builtin segment. R15 supplies restricted exits. R16 is an inductive implication only. R17–R19 map back to the three original open history leaves. R20 retains the separate h dependencies. S01 and S02 document review transfers. These are a decomposition of this milestone, not a replacement for the [original accounting](../gd24/dashboard.tsv). The extra line-index obligation is discharged within R06. The raw vector global extent is a newly identified open subgoal of R17 and R18. Under the stated foundations A has no residual internal premise. B retains at least three independent obligation families. No complete enumeration of dynamic indirect dependencies is claimed. No new assumption has been transferred away from B. The historical interner composite remains one. Gross and net historical eliminations are both zero.

[All 132 sites](sites.tsv) retain their source identifiers, 68 distinct file/caller pairs, 3 initializations, 40 insertion-capable operations, 86 observations and 3 retirements. [The private projection](bindgen-calls.tsv) and [contexts](contexts.tsv) give the narrower applicability. The [writer inventory](writer-candidates.tsv) includes six nonescaping automatic scalar updates in sc_next_pow2 at intern.ast rows 2128, 2130, 2136, 2142, 2148 and 2154. All unsigned shifts are valid and the scalar is passed by value. Even wrap at the upper end cannot change a caller's memory through these six writes. The remaining 46 candidates have no universal frame here. The general h inventory still has 6,716 unresolved candidates, with 27 conditional, 129 selected unresolved and 6,560 unclassified. No credit for unrelated global exclusions follows.

## Historical proofs and acceptance

The [seven dependency views](ledger.tsv), [T1–T10](theorems.tsv), [C01–C30](criteria.tsv), [I01–I26](matrix.tsv) and [A–T](primitive-h.tsv) retain their historical definitions. T6 obtains concrete initial strings and limited subsequent comparisons. The text rule remains conditional on its formatting and noninterference premises. T9 gains a concrete sequence of T2 results with identity transport. T10 has reusable entry and frame arguments and no complete parser implication. MERGE still needs tag and declaration lifetimes across units. PRIOR still needs all intervening writers. NESTED needs recursive ancestry and storage reacquisition. CONTROL needs all entry and restoration paths. CONSUMER needs last use before retirement. The 11 original h subgoals have six earlier local discharges and five still open, one composite, 36 direct and 114 reachable dependencies, ten upstream callers and only A, B, E and T locally checked. Padding remains discharged. Helper-union and helper-assign remain strictly conditional.

| Original package | GD25 decision |
|---|---|
| M1 | Open. Fresh private activation through initial publication is established. Later histories and other callers are pending. |
| M2 | Open. The registration overflow and initial stops are covered. Later partial failures are not universally characterized. |
| P1 | Open. Both source components survive. Production runtime correspondence for the entire original domain is pending. |
| P2 | Open. No private bindgen path enters MIR scope entry. General lowered callers are pending. |
| V1 | Open. Historical resource and failure probes passed locally. Per-runtime failure qualification is incomplete. |
| H1 | Open. Physical Linux x86-64, QEMU Linux AArch64, Wine Windows x86-64 and cross-build-only macOS Intel and Apple Silicon remain distinct. |
| R1 | Open. No external assessment or submission occurred. |

The original 143-byte T2 certificate, 18/18 obligations, eight roots, six alternatives, seven observations and 347 negative derivations are preserved. [Frozen identities](../../../verification/gd25-base.sha256) include the 241/241/294-byte envelopes and the separate 42/62-byte supplements. [Current identities](certificates.sha256) differ for the source-bound GD20 and GD24 records. import25 verifies the manifest substitution and the two changed references, then requires equality of all other envelope bytes. The original six-order, 61-keyword, two initialized query buffers and 36 paired outcomes remain available. The 659-byte prefix is checked at every byte plus duplicate-order rejection. The 533-byte suffix has 533 byte corruptions, all 30 crossed connections between independently valid rows and a rejected prefix-only promotion. The review also checks shifted intervals, aliases, stale replacements and swapped consumers. These negative controls test the checker.

The campaigns retain 28 permanent invariants with ten partial, 23 acceptance refinements, nine dedicated arena helpers and the original 6/9 general functions, 7/7 exit planning and 12/12 move analysis. Seven optimization instances, 83 blocks, 441 instructions, mapping, growth, commitment, eight drains, reset, 14 private slots, 15 symbolic guards, 20 machine guards, 44 scenarios and 16,268 linked steps retain the original register and linked-machine checks. GD16 origins, GD18 and GD19 observations, results 199299399 and 2, GD20 failures, GD21 arithmetic, GD22 interner rules and GD23 size_t lengths remain scoped as before. Replacement still captures the old value, installs the new one and destroys the captured value.

All four solver exports and diagnostics agree with GD24, covering 919, 920, 921 and 512 inputs. The demand partition remains 298 accepted and 214 required rejections with zero missed required conflicts. The graph campaign retains 4,096 graphs and 131,072 endpoint comparisons. The 269 historical borrowing classifications and 2,928 code-generation comparisons agree. The 321 saved decisions have zero mismatches, 261 resolved cases and 60 exclusions. Two production translation subjects and one register-allocation subject remain unsupported. Fresh comparison verified the four [GD24 package hashes](previous.sha256). The GD17 review tarballs and early GD5 executable remain unavailable. Their historical identities are records only.

## Validation and reproduction

[The results ledger](status.tsv) distinguishes individual program and Make exits. The pinned Fil-C driver and all 17 installed components matched. The GD24 policy census was 235 dry-run commands. Adding three GD25 programs and five additional release preprocessing rules gives 243. Ten overrides and two implicit compiler rules were rejected. The recorded command audit found no unintended compiler invocation. There is no independent kernel-level trace of process creation. The 2,472 launch checks, 32 forced relinks and three equal fixed-object links passed.

The [safety report](safety.json) has seven successful local gates. The [cross-enabled report](gates.json) identifies the clean implementation and nine successful gates. No gate omitted cases and there were no unexpected resource-limited outcomes. The cross gate used 127.803 seconds with the original 300-second limit. The safety reporter and Make returned 0. The release reporter returned 1 and Make returned 2 for missing same-source physical qualification. Preparing probes succeeded. The hardware package reconstructed exactly with 234 permission records, 216 payload hashes, 51 image and accompanying file hashes and 17 installed component hashes. The seven fixture outputs matched on each of the three available execution configurations.

[Independent replay](review.md) starts with three byte-identical distributions and two permission-preserving source extractions. The source SHA-256 is 0813821e29376e9ded123033ae386e94dbdbb32d9f5974af4ef6effca5666460. [All 126 deterministic subjects](repro-subjects.sha256) matched. The table compares the original validation checkout and the two extractions. Historical paths are nested.

| Inventory | Paths | Equal in all three | Differing paths | Raw differing instances |
|---|---:|---:|---:|---:|
| Historical | 738 | 562 | 176 | 528 |
| GD21 | 762 | 582 | 180 | 540 |
| GD22 | 783 | 601 | 182 | 546 |
| GD23 | 805 | 620 | 185 | 555 |
| GD24 paths on GD25 | 833 | 646 | 187 | 561 |
| GD25 implementation | 870 | 680 | 190 | 570 |
| GD24 additional review | 37 | 32 | 5 | 15 |
| GD25 variadic review | 8 | 7 | 1 | 3 |
| GD25 cursor review | 5 | 4 | 1 | 3 |
| Disjoint total | 920 | 723 | 197 | 591 |

The earlier GD24 recording remains 643 equal, 190 different and 585 differing instances counting its additional subjects. This run archives all three versions of every difference [without normalization](raw.sha256). The [detached inventory](detached-all.sha256) contains 4,239 hashes. [Comparison totals](reproduction.tsv) include 224 identical historical preprocessing inputs, 44 matching cross-target programs, nine LIR snapshots, the two lifecycle images and 100 object/executable pairs. Fil-C host byte nondeterminism is open. No performance or determinism work was undertaken.

Worktrees under ~/src share the memsafec-msc024- prefix. The branch checkout is bindgen-route, the original replay is gd25-baseline, and gd25-validation, gd25-aliases, gd25-test and gd25-legacy are detached at the implementation. Evidence and local review archives live below gd25-validation/build. No publication or remote operation was performed.

The full legacy test returned Make 2 with zero failures and four unsupported groups. Pre-tag returned Make 2 with zero failures and three unsupported groups. Fuzz replay returned Make 2 for the 60 historical exclusions (33 SC0024, 24 SC0226 and 3 SC0806). Saved decisions returned 0. The 294 compression results matched GD24 byte for byte. All validation and legacy logs were complete before sealing the reviews. The archived report ends here. The documentation follow-up records the resulting archive identities.

## Final sealed reviews

The [package identities](packages.sha256) and [replay records](review-replay.sha256) can be verified with sha256sum -c from the gd25-validation checkout. All four detached package checks and twelve replay record checks passed. Final analysis and legacy logs agree with both extractions. A refresh of the retained incomplete C snapshot encountered already-present read-only files. A full content and mode comparison of the staged analysis directory before sealing confirmed that all copies were identical. No permissions were relaxed.

| Review | Archive bytes | File digests | Mode records | Historical outcomes | Separate GD25 |
|---|---:|---:|---:|---|---|
| Original | 1,891,898,467 | 19,241 | 20,225 | 72 accepted, 12 expected unsupported | pass, B open |
| Compact | 992,552,097 | 19,242 | 20,226 | 72 accepted, 12 expected unsupported | pass, B open |

Each extraction passed its mode checks and byte-for-byte reconstruction. Both passed their own post-replay payload checks and all 4,239 detached checks. The 19,240 shared payload digests agree. The compact copy has its own MODES and retains the original mode list separately. Both extracted roots contain the complete proof and supplemental records. The 591 raw differing instances were rechecked by SHA-256. The GD25 reports from the two extractions agree. All four packages remain local.
