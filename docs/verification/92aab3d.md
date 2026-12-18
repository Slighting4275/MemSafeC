# MSC-024 destructor observations and deterministic cleanup

The starting branch verification/msc024-interprocedural has validated e374243ed3a1e5eb308e64b3a30a88542df61db0 followed directly by documentation 01d3d2c568b21d29f22861cc528b6082fa182a68. The latter is the sole parent of 92aab3d092379005410a6480790ffd53aa70144d, the implementation tested here. Local branch verification/msc024-destructor-effects lives at ~/src/memsafec-msc024-destructor-effects. Obtain the documentation child and parent with
`git log --diff-filter=A --format="%H %P" -- docs/verification/92aab3d.md`.

[Mathematics and event matrix](../DESTRUCTOR_EFFECTS.md) · [S12.1–18](destructor-effects.tsv) · [S01–29 history](storage-dependencies.tsv) · [S05 and domains](call-domain.tsv) · [S11](call-effects.tsv) · [Measurements](destructor-measurements.json) · [Gate results](92aab3d.json) · [Performance](destructor-performance.md)

## Change in assumptions

|Dependency|Previously supplied|New result|Still required|
|---|---|---|---|
|S05|Origin and backing representation|Use current represented aggregate and target lanes at destruction|Physical aliases, mixed unknown origins, imported relationships, cross-holder coverage and complete targets|
|S06|Relevant use at hidden dispatch|Test exported holders before invalidation|Compatible access modes, surviving descendants and full dynamic ancestry|
|S07–08|Represented statements and monotone block equations|Extra diagnostic observation preserves prior transfer state|Initial relation, faithful events and summary contracts|
|S09|Implicit observation supplied|Positive paired closure derives selected member demand through glue and calls|General hidden uses, backward event extraction and cleanup through opaque effects|
|S10|Old storage mapping for replacement|Overwrite DROP retains storage projection. Scope DROP uses declaration identity|Complete temporaries, indirect mapping and post-installation alias effects|
|S11.10|Cleanup prefix reads supplied|Derive represented parameter read bits through checked self summaries and union|Arbitrary surviving writes, ownership, escapes and complete recursive extraction|
|S12|Selection, eligibility, ordering and effects supplied together|Owned-edge closure, decoded guard and priority rules, token conservation and represented member demand|Full layout-to-glue, flags and registration, external behavior, execution fidelity and progress|
|S14–15|All dependent cleanup precedes release|Plan priority for selected same-scope dependencies plus represented stale arena alarms|Nested lifetime compatibility, allocator epochs and correct runtime release|

The resulting theorem is conditional. On every prefix of the modeled transitions a token has one location, and required represented member observations remain included. A normally completed traversal visits each selected eligible token once, subject to correct registration, projection, runtime flags and body execution. Terminal behavior constrains the prefix only. The checks do not prove an arbitrary destructor body safe. In particular, obtaining a pointer for a write demands its continued validity but says little about subsequent effects on other live objects.

## Production and proof subjects

Fil-C 0.687 at /opt/fil/bin/filcc, bundled 20.1.8 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb, x86_64-unknown-linux-gnu. Compiler SHA-256 3adfd123321cffc83bf9b81f56023afdc3e667247937bde0eee5a1ed3a8635cc. Strict -std=c23 -Wall -Wextra -Werror, -g -fdebug-compilation-dir=. and production -O2 or debug -O0 -fno-inline with Fil-C checks retained.

The [definition inventory](destructor-function-inventory.tsv) retains all 1,312 original file/name pairs and adds sc_region_drop_reads. Older counts 1,294, 1,298, 1,299, 1,300, 1,309 and 1,310 remain historical. Explicit bodies 217 → 218, structural 67 → 72, restricted 58 → 63, conditional whole source 46 → 51, bounded 63 → 68, complete executable 0 → 0. These counts overlap. See the specification for contracts of the five functions and trust limits. The [static function graph](destructor-call-graph.tsv) contains 4,900 distinct file/function/reference triples from the 55 Fil-C AST dumps. It includes address references and does not resolve arbitrary function pointers. The local build/review/references.c reader uses the inventory parser and tests/test_process.c. The authoritative source hashes and raw preprocessed inputs accompany the reports. Changed files are listed in replay/files.txt.

The DROP path now exports hidden reads into region summaries and borrow replay, with conservative selection for incompatible self layouts. There are no new MIR kinds, native changes or language extensions. The proof replay rejected all 20 new mutants. The combined argument reuses the nine origin rules, first-edge conflict induction, 25 statement cases, call prefix closure, ownership, initialization, runtime flags, temporary, exit and arena laws. No complete C semantics or general backend theorem follows.

## Concrete observations

|Group|Accepted|Rejected|
|---|---:|---:|
|Authority|7|12|
|Projected|5|7|
|Origins|14|24|
|Roots|11|11|
|Calls|15|15|
|Historical total|52|69|
|New group on parent|34|2|
|New group on implementation and both rebuilds|18|18|

Every prior decision held, including the original negative buffer fixture and renewed executable slice. New fixture IDs in verification/destructor_cases.h are paired. A conflicting write before an implicit use newly gives SC0401 for 1 (scope), 3 (early return), 5 (nested record), 7 (array), 9 (captured replacement), 11 (consumed argument), 15 (possible remaining owner), 17 (jump), 19 and 21 (loop exits), 23 (conditional origin), 25 (deferred write), 29 (nested exit) and 31 (branch return). IDs 33 and 35 newly give SC0406 after reset and free. Forwarding 13 and explicit deferred use 27 already failed. Even IDs pass. The diagnostic examples include both direct and helper-mediated use. Whole-aggregate forwarding can still demand unused members. The separate forward-unused.sc pilot records this limitation.

The independent interpreter tracks up to 63 token identities with a 512-byte trace. One normal program per backend covers four route inputs, three loop iterations, early exits, deferred late evaluation, replacement, conditional ownership, two elements, a partial pair temporary and an arena. Required and observed normal invocations were 25/25 per backend, plus 16 deferred observations each in exact order. Three terminal modes per backend checked exit during a destructor, exit during defer and a real bounds trap during destruction. Terminal invocation trace entries denote dispatch, without asserting completion. The model checks visible order, not every inaccessible flag or heap effect. The generated C23 and native traces agree in their observation domain.

The rotating caller oracle still has 70 prefixes, 599 return, 1,195 write, 1,195 exit and 641 demand inclusions, plus 16 alias paths. Of 8,749 extra row memberships, 9, 100 and 8,640 arise in the one-, two- and four-function returning rings. Recursive and context-insensitive union of alternative formal origins is counted against each path and leaf. No invalidating diagnostic sites exercise those alternatives in the ring. Attribution to independent branch, unknown or destructor causes is unavailable. In diagnosis/old.sc both versions reject the later use with SC0401 even though the aliased store installs y before reading through the second parameter. A may-effect row retains x. Removing it would require proof of a definite prior write to that same target on every returning path. This precision gap remains. The earlier 48 extra invalidities split into 18 loop, 6 combined and 24 origin merges with eight extra use observations beside four necessary cases, no exclusively conservative site in that subject.

Replay preserved the 41/18/61 historical points, inputs and checks, 38 points with 132 bindings, 28 ancestry and 48 required invalidities, 140 exact and 36 conservative projections and four incoming leaves. It covered 4,096 CFGs, 49,152 boundaries and 196,608 demand queries. Retained 23 direct LIR acceptance paths, 9/9 arena helpers, 6/9 historical general coverage, 7/7 exit and 12/12 move checks. Seven optimization instances retain 83 blocks, 441 instructions, 14 promoted slots, 15 LIR guards, 20 linked positions, 44 scenarios, 16,268 steps and independent register checks. All 183 units × 16 configurations matched the parent.

## Validation

|Command|Exit|Seconds|
|---|---:|---:|
|make verify-destructor-effects|0|2.205|
|make verify-interprocedural|0|1.897|
|make verify-canonical-roots|0|1.867|
|make verify-origin-completeness|0|1.877|
|make verify-alias-correspondence|0|1.885|
|make -j6 verify-proofs|0|18.666|
|make safety-validation|0|98.225|
|make -j6 prepare-hardware-probes|0|1.186|
|VERIFY_CROSS=1 taskset -c 0-3 make -j6 release-validation|2|228.899|

All nine gates in [the raw report](92aab3d.json) returned 0 with zero omitted cases on clean stable inputs. Cross took 135.864 seconds with isolated Wine workers and the original 300-second limit. The report command returned 1 because same-source physical target evidence is missing. Physical Linux x86-64, QEMU Linux AArch64, Wine Windows x86-64 and cross-built only macOS Intel and Apple Silicon retain distinct classifications.

## Reproduction

Use build/review under the candidate worktree. Execute build/package twice in separate output directories with DIST_REV set to the full implementation commit. Compare both archives including release metadata. Extract with tar -xpzf and use REPLAY.md from the review package for Fil-C build and replay commands. The two fresh builds completed with exit 0 in 308.168 and 324.370 seconds. Replay each sealed bundle against its own producer identity.

|Artifact|SHA-256|
|---|---|
|first/safec23-92aab3d092379005410a6480790ffd53aa70144d.tar.gz|a2419bd07d37b80bfb0a7370ea56f68249a434917f700ecf12847ea6f7734f0a|
|msc024-review-92aab3d.tar.gz|f54aef13ad75f199d03b398ddee9dd67b4d2bfe7b8bd376694a874189d01e794|

Both source copies matched. Permission-preserving extraction verified 2,617 checksums and 2,842 mode entries. Independent repacking with epoch 1797616639 matched byte for byte. The previous archive hashes matched [e374243](e374243.md), with 2,550 checksums and 2,775 permissions verified. An initial probe check before copying the rebuilt host tools lacked four paths. After inclusion all 80 manifest entries and 17 installed hashes passed.

* Paired preprocessing matched 224/224. Across three builds all 16 preprocessed validator inputs and 21 borrow subjects (18 prior plus three new) matched. The combined validator manifest including compiled tools matched 25/47. Lifetime 5/6, semantic 6/6 and authority 3/3 matched.
* Across three builds 46/113 host objects, 4/54 historical tools and 4/57 expanded tools matched. 120/170 varied. Raw differences are retained. Supplemental controlled builds matched 100/100 objects and 100/100 images. The separate cleanup trace produced identical native code and generated C, but three different Fil-C executables.
* Both native lifecycle images, nine LIR snapshots, nine drop-flag files and 44 cross-target binaries matched. Host-bound manifests varied. Pairwise agreement was 12/13 arena, 66/74 translation, 15/16 register and 13/14 refinement. Every replay after extraction yielded 24 accepted and four expected unsupported outcomes per tree. Behavioral agreement leaves host reproducibility open.

## Qualification

No promotions among 28 original identifiers. MSC-015 still needs general layout correspondence, 017 synchronization and mutation, 019 thread transfer, 020 memory ordering, 021 guard confinement, 023 library contracts, 025 general optimization, 026 machine refinement and 027 physical and ABI coverage. MSC-024 remains partial for the S05–12 boundaries above, general ownership and initialization, deterministic execution of all cleanup and arena obligations, frontend and native projection fidelity, unrestricted optimization, register allocation, instruction selection, linked execution, runtime and operating system services, platform ABI contracts, host determinism, same-commit physical testing and independent review. The restricted existing results remain in force.
