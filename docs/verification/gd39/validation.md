# GD39 qualification of 3a311f0fafe04d71c988aa882b33be715436503e

The [mathematical result](report.md) uses the unchanged production source from GD38. This report concerns engineering checks on the committed verification implementation. See [the storage register](storage.md) for staging and retention.

## U · Historical and new checks

|Evidence|Scope preserved|
|---|---|
|Prior mathematical families|[GD37 Table Q](../gd37/validation.md#table-q--historical-regressions) and [GD38](../gd38/validation.md#t--preservation-and-negative-checks). Preserve 101 call occurrences, 76 pairs and 22 bodies, 199,680 processing cells, 6,723 private writes across 55 units and the separate 240 direct calls. No inference of indirect-effect completeness.|
|Spelling and output|Full-width preprocessing length 4,294,967,296 and offset 4,294,967,297. Separate diagnostic span limits. 500,000 stars with 24,000,259 expected bytes. All 256 octets. Four exact drafts, four returning stream errors and three empty failures supersede the frozen 3/3/3 description.|
|Push and GD30|44 complete and 44 partial traces, two refusals, 129 self-appends and 26 rejection cases. Separately 320 transitions, 1,024 compactions, 64 guards, 24 temporary scans, 76 nested returns, 70 resumed pops, six exits and 120 operand permutations.|
|Interner and GD32|356, 357 and 358. Eleven abstract entries, 127 control facts, six marked failures and five conditional child outcomes.|
|GD33 and nested family|126 ordered events, six frames, 42 occurrences, eleven allocated, ten retired, one transferred. Separate 5,306 records, 252 snapshots, 21 folds, 35 pastes, 28 scans and 14 resumed pops.|
|GD35|15 live and 14 lifetime negatives. Eight certificate identities. Two consistent renamings, six initializer orders and native execution, seventeen event-order rejections. Cleanup 8/8 and 7/7. Embedded 7/7 at two destinations. Edges 41 → 42 → 43. J sequences 62/61/60/59, 64/63/62/61, 65/64/63/62.|
|GD36|24+5 negatives. 165 replay inputs across two layouts. Retain 22 projections, 16 operations and 13 guarded combinations.|
|GD37–38|21 argument controls, four finite executions with ten refusals, ten non-EOF emitting cases, sixteen lexical rejections and separate I/O check. Historical GD38 stream and decision bytes match.|
|GD39|18 isolated proof mutations plus the separate I/O check. Missing parent, incorrect RHS identity and stale successor generation are independently rejected. Earlier diagnostic classes retained.|
|Diagnostics|73 hide union, 74 input, 75 weaker implication, 76 output, 77 duplicate, 78 interior retained, 79 read-only left, 80 stale operand, 81 stale spelling, 82 occurrence, 83 generation, 84 lifecycle, 86 unmet stronger demand. Good31, Escape31, NoWrite31 and Stale31 are judgments.|
|Dependencies|Historical 22 corrected relationships, 21 executable audits, 28, 31 and 35 decision comparisons retain their domains. The [new Make entry](../../../verification/gd39.mk) adds three tools. The checker links two units, with 15 dependency checks and 13 explicit subject change checks. Runtime imports are ordered after the earlier aggregate.|

A separate private Fil-C control compiled the unaltered source manager, lexer, interner, arena, diagnostics and preprocessor from the exact implementation. It loaded the root file with the same initial capacities and required successful preprocessing, no error diagnostics, exactly the specified stars, the interned identifier, and EOF. The one-hop example returned widz. A → B → C → K on `A(*** wiid)` returned three stars and wiidz. `#define M *K` with the same K definition and M(wid) returned one star and widz. M000000 → *M000001 → K with twelve argument stars returned thirteen and widz. The [one-argument continuation](acceptance.md#exact-continuation) returned widz too. These are finite endpoint observations. Their counts do not measure internal reallocations, and the fifth case has no GD39 acceptance proof.

## V · Reviews and diagnosis

|Priority and perspective|Finding and disposition|
|---|---|
|High · initial specification|GD38's direct certificate rejects even the isolated two-charge increment at row 28. The scheduled head has distinct BOL, spelling, hide and constructor. Derive its actual guard and restrict to the shared consumer. Preserve the direct certificate.|
|High · mathematics|Hide depth alone admitted an unrelated parent. Require the exact parent/member pair, null RHS, successor and distinct earlier ranks. Check interner growth thresholds and variable RHS positions.|
|High · architecture|An early version discarded frame successors before applying the consumer. Retain the checked successor, distinguish failed cleanup, commit the second store on the spare path too, and compare spare and grown projections after checking both live events.|
|High · repeated review|The optional star belongs only to hop zero. Separate first emission, induction over current events and the final guard. No surviving logical star at K. Rechecked by three separate read-only reviewers.|
|Medium · standards|Explicitly qualify name alphabet and width in status. Isolate the charge mutation. Replace a compiler-diagnosed tautological uint32 comparison with an LP64 static bound and actual capacity thresholds. Retain the failed compilation log.|
|Architecture decision|Reuse GD38's ordered reader, loan and consumer and GD36 substitutions. The extension derives the missing rescan frame in the existing heap algebra. Without it the direct checker has no way to join the prior 598. The discovery code has no acceptance role.|
|Final disposition|The last documentation pass clarified the separate execution roots and restricted inputs, per-query source lookup and the order and charge boundary for the proposed continuation. No outstanding material review finding at the stated scope. Retain source interpretation, projected identities, distinct-output append at 600 and limits on general recursion. Internal reviews give no external assessment credit.|

## W · Exact-revision results

See the [preflight](preflight.md), [ordered exit records](workflows.tsv) and [incremental decisions](incremental.sha256). A is the clean committed checkout. B and C are independent extractions. Each gate cell is its observed exit status. For A use the [release reporter](validation.json), for B and C the first nine entries for each in the ordered records. Both extracted transcripts passed the separate omission inspector.

|Gate|A|B|C|
|---|---:|---:|---:|
|verify-invariants|0|0|0|
|verify-semantics|0|0|0|
|verify-proofs|0|0|0|
|verify-backends|0|0|0|
|verify-optimizations|0|0|0|
|verify-coverage|0|0|0|
|safety-test|0|0|0|
|verify-cross-targets|0|0|0|
|verify-vector-targets|0|0|0|
|Passed with no omissions|9/9|9/9|9/9|

**27/27** final gate executions. The cross limit stayed 300 seconds. A took 142.148 seconds for that gate. Retained QEMU guest diagnostics, SSE2 coverage and the separate AVX2 and NEON checks. No resource-limited final gate result.

* The [first safety plan](safety-attempt1.json) had six passes and a timeout in verify-proofs, exit 124 after 300.004 seconds during GD39 rejection testing. The reporter exited 1 and Make exited 2. Competing work was present. The [full safety retry](safety.json) with lower contention passed 7/7, zero omissions, Make 0 and 191.910 seconds for proofs. The source and timeout stayed fixed. This supports a scheduling diagnosis without identifying a unique cause.
* The separate `VERIFY_CROSS=1 make -j6 release-validation` ran all nine successfully. The report records stable inputs, clean commit and local gates passed, with full_target_evidence missing and fully_validated false. Its same-source target evidence requirement remains unmet. Reporter 1 and Make 2 record incomplete qualification. No release is authorized.
* The focused A commands, storage guard tests, base check, interner checks and hardware preparation passed. The GD2 through GD39 checks and aliases ran in an additional isolated extraction. Both B and C also checked derivation, replay and the exact historical demand failures. The two private refusals in the ordered records are expected negative controls. The separate successful incremental phase compared 37 decision files across clean, touched and regenerated runs including all 35 earlier decisions.
* Fil-C policy counted 330 dry-run commands. The historical counts were 304 corrective, 311 GD37, 324 storage and 327 GD38. GD39 adds the generator, independent checker and regression driver. Ten overrides and two implicit rules were rejected. All 17 component hashes matched. No new implementation language or production behavior was added.
* The corpus prerequisite preceded the private comparisons. Checks retained 1,433 subject identities, four solver exports and diagnostics, 294 comparison inputs and eight historical ABI negatives. The separate inventories include 269 earlier decisions (136 accepted and 133 rejected), 2,928 code-generation comparisons, 2,472 concurrent launches, 32 forced relinks and three fixed-object relinks.

### Legacy classifications

The legacy environment was a separate extraction with the prepared historical inputs, native coverage, saved decisions and QEMU_LOG=guest_errors. The workflows TSV records the first safety invocation and each original workflow. The separate repeated safety invocation is recorded in [its own report](safety.json). The local executable link and concurrent publication tests affect only private build outputs.

|Command|Make exit|Evidence|
|---|---:|---|
|make test|2|Zero failures, four unsupported groups. Four foreign record-dump targets form one group. The other three are the Mach-O groups below.|
|make pre-tag|2|Zero failures, three unsupported Linux trampoline groups for Mach-O runtime, argv and owned arrays. No tag.|
|make fuzz-replay|2|Direct runner 1. Each of the three targets resolved 87/107. Separate stdout and stderr from both direct and Make invocations gave the same [261 resolutions, 60 exact exclusions, stages 33/24/3](fuzz.tsv) as GD38.|
|make verify-saved-decisions|0|321 rows, 57 diagnostics, three unsupported, zero mismatches.|
|Compression|Comparison 0|294/294 byte-identical to [the original results](../gd35/compression.tsv), including the exact decision identities. File SHA-256 1fd6477eafc9ae694b4f9b16a99509021f45161c7379945f0d38cd3961cbfba7.|

## X · Reproduction and wider qualification

See the [four package identities](packages.sha256), [three independent distribution records](distributions.sha256) and [verified historical identities](history.tsv). The distribution record names distinguish the three producers. Only one canonical source archive is retained. The package paths refer to the private evidence root.

|Material|Verification and scope|
|---|---|
|Source|Three independent dist invocations with separate package-tool builds, pairwise identical to the first by cmp. Extracted the second and third independently with modes preserved. All 2,956 files matched A, B and C. Matching 3,087 mode/type entries for B and C, no multiply linked regular file, independent writable fixtures. Rechecked source identities before retirement.|
|Review|GD37 had 9,221 hashes, 9,674 mode entries and 170 reviewed paths. Final GD38 had 9,550, 10,021 and 190. GD39 has 9,661, 10,141 and 204. Each of three staged roots has exactly 3,217 files. The 14 additional review paths cover the shared kernel, five GD39 source and build files, three executables, three preprocessed units, certificate and decision. The full file inventory also reflects the intervening GD38 documentation.|
|Reconstruction|Extract each package preserving permissions. Recreate the review39 tree archive with sorted GNU tar entries, epoch mtime, numeric uid/gid zero and gzip -n -1. Both reconstructions matched byte for byte. Compact sharing is confined to staged test executables. In each review39 run guarded `make -rR -j3 --output-sync=target -f replay.mk all` with separate writable subject copies. Both layouts passed all 165 standalone inputs per subject, historical replay and GD39 independent replay. Full SHA256SUMS and MODES verified after replay. [Each original matched both restorations](restored.tsv) on 204/204 paths.|
|Hardware|Rebuilt the archive and compared bytes. Checked 431 payload hashes, 51 hardware identities, 17 runtime identities and 464 modes. Repeated integrity checks after probe execution. Seven probes per executable environment, including Linux x86-64, Linux AArch64 via QEMU and Windows via Wine. Cross-built the two macOS targets.|
|Host differences|[174/204 reviewed](review.tsv) and [1,135/1,371 extended](extended.tsv) paths identical across all three. The historical comparator labels this file family gd35. Its mask 7 means all pairs agree. Retained 708 differing ELF instances (141 objects and 567 executables), [165 raw syntax dumps](ast.tsv) and 558 preprocessed units. [Three label bijections](labels.tsv) each covered 11,516 lines, 14,156 label occurrences and 11,221 distinct labels. Verified lossless retention and original comparisons before scratch retirement.|
|Historical comparison|Differing ELF instances were 696 in GD35, 687 corrective, 693 GD36, 705 GD37 and 732 GD38. Each had 165 differing raw syntax dumps. GD37 matched 146/170 and 1,102/1,337. GD38 matched 162/190 and 1,113/1,357. Comparison domains differ. No executable determinism conclusion.|
|Historical archives|Rehashed 24 source, review and hardware files spanning GD35, corrective, GD36, GD37, the four identical retrospective copies and GD38. GD17 reviews and the early GD5 executable remain unavailable.|

|Requirement|Current assessment|
|---|---|
|A, B and C|Three-literal initialization retained under its host contract. Full private bindgen caller route and universal shared-site coverage open.|
|Class 5|Four local components retained. Interner growth preserves prior meanings under sc_intern_n. The first two sc_pp_text queries use registered spellings. sc_pp_push supplies the represented append and growth steps. Stringification's byte loop is outside the new grammar.|
|Coverage|6/52 local scalar frames, 0/52 universal shared writers, 0/40 universal insertion sites and 0/2 global T2 edges. Class 6, Class 7, universal primitive h and MSC-024 remain open.|
|M1 and M2|A joint activation heap for all executions and shared writer and failure framing remain open.|
|P1 and P2|Complete production correspondence and the ten upstream MIR callers remain separate outstanding criteria, distinct from P01 and P02.|
|V1|Retained references through last use and terminal exits remain open.|
|H1|Only Linux x86-64 has local physical execution. Physical Linux AArch64, Windows x86-64, Intel macOS and Apple Silicon macOS remain outstanding.|
|R1|Independent external assessment outstanding. Local read-only review confers no external qualification.|
