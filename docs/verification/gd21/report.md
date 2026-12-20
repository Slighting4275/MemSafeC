# MSC-024 GD21 local qualification

|Question|Result|
|---|---|
|First universally discharged production primitive family?|**No**|
|Complete sc_parse_block_item tag-insertion correspondence?|**No**|
|Complete MERGE?|**No**|
|Complete PRIOR?|**No**|
|Any genuine h assumption eliminated?|**No**|

The strongest result is conditional on represented inputs. The parser's new-tag branch preserves a one-node difference between count and reachable length through the modeled allocation and interner steps, then publishes the initialized head and restores equality. The private parser scan finds two direct updates in 34 definitions. The local type and frame rules, rank shift, and suffix equations explain why the declaration store uses the next uninitialized slot. Full production applicability requires every earlier writer to establish and preserve the input relation. No complete source or executable theorem follows.

Read the [rules and trust boundary](rules.md), [capability comparison](capabilities.tsv), [helper effects](helpers.tsv), [assumption ledger](ledger.md), [A–T matrix](matrix.tsv), [primitive graph](gd20.tsv), [local](local.tsv) and [strict](strict.tsv) dependencies, [supporting graph](support.tsv), [inherited replay](result.tsv), [source definitions](functions.tsv), [function references](graph.tsv), [dashboard](dashboard.tsv), [certificate identities](identity.tsv), [refusals](refusals.md), [release gate report](gates.json), [reproduction](reproduction.tsv) and [replay instructions](replay.md). The generated AST, complete historical and revised projections, write and call inventories, development logs, validation records and raw disagreements are in the review.

## Source correspondence

The first concrete missing load is src/common/intern.c lines 86–87. An occupied bucket must yield a positive initialized entry ID within the live entry allocation. The size calculation proves the capacity arithmetic, and the supplemental constructor checks a symbolic extension under a vacancy premise. The checker cannot derive this premise from the full history of the shared interner. A focused next step is a source-level loop invariant relating each occupied bucket to an initialized entry and a readable string, preserved for hit, insertion, rehash, realloc and the calls from preprocessing. The next parser cut is src/front/parse.c lines 2121–2132. The returned declaration and copied token slice must be live, and the metadata writes must preserve earlier declarations. The suffix at line 2150 requires this through the final traversal. The merge at src/driver/frontend.c lines 47–59 additionally needs stability of units across later parse calls. These are components of MERGE, not new indexed imports.

A production guard prevents the interner's power-of-two bucket capacity from wrapping to zero on doubling. New parser and driver guards stop before wrapped counters, temporary vector byte products and unit sums. The existing arena multiplication check remains in force. The tag aggregate selects record explicitly. There is one new call-graph row for the terminal tag-count guard. The two retired field-write projections and two added initializer projections leave the conservative write row total unchanged. No language or optimization change was requested or introduced.

The guard regression observes termination before the bucket allocation and before tag counter wrap. The integration regression parses an empty source set and three units including an empty unit, repeated names, nested shadowing, 500 additional tags, interner growth, arena growth and ordered output. The switch fixture passes and the conflicting local kind still reports SC0227. The two terminal guard inputs are synthetic. The vector arithmetic boundary is checked symbolically. No claim is made that all large boundary states occur in ordinary compiler use.

## Local evidence

The exact implementation is 44c3dd58241ab9d9ea83fb785510f5b261b845b7. Its direct parent is GD20 documentation 046f40aa92c759155838f321478a9bca6e5885a0, following GD20 implementation 2539d762ceffa9d5cb52bd2f4a0aeae6199db79d, GD19 documentation 8363b2f36855f2eaa1678256116a371ef07ff919 and GD19 implementation 18f023e3fac5f054bfc88663d0debb4b8022bb27. The documentation follow-up is outside the validated source. The implementation tree is ~/src/memsafec-msc024-storage-provenance on verification/msc024-storage-provenance. The detached validation, legacy and test trees are under ~/src/memsafec-msc024-gd21-{validation,legacy,test}. Two extracted builds live under the validation tree's build/extractB and build/extractC.

The pinned /opt/fil/bin/filcc 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb compiled strict C23 with -Wall -Wextra -Werror. All 17 installed component hashes passed. The policy check inspected 224 dry-run commands and refused ten invalid overrides and two implicit rules. No unintended compiler invocation was observed. The main release report shows stable inputs, a clean commit and all nine gates passed with no omissions or unexpected resource limits. The unchanged cross-target allowance is 300 seconds. Release validation remains incomplete, with reporter status 1 and Make status 2. Two translations and one register-allocation subject remain unsupported.

The 28 invariant IDs, ten partial classifications, 23 acceptance paths, nine dedicated helpers, original 6/9 general coverage, 7/7 exit plans, 12/12 move refinements, seven optimization instances, 83 LIR blocks and 441 instructions remain. The historical mapping, growth, commitment and reset fragments, eight drain loops, fourteen promoted slots, fifteen symbolic LIR and twenty linked guard positions remain in scope. Two linked replay groups total 44 scenarios and 16,268 steps. GD20's failed MIR table regression is retained. The replacement order is capture, store, then destroy the captured value.

All four solver exports matched GD20 byte for byte. The 921 collection retains 3,813 block entries and 77,182 boundaries. Separate 919, 920 and 512 inventories remain, including 298 accepts and 214 required rejections. Dense comparison covered 4,096 graphs and 131,072 endpoints. All 269 borrowing decisions and 2,928 code-generation comparisons matched. The diagnostics recorded 240 conflicts, 222 accepts, 114 conservative rejections and zero missed required conflicts. The GD16 observations matched. GD18 and GD19 retain 31 to 30 of 45, twice 34 to 33 of 50 and 37 to 36 of 55, with two cleanup reads and one returned alias across five configurations. The retained executable outputs are 199299399 and 2. The forced-relink check completed 2,472 launches in 32 trials, and three fixed-object relinks matched.

Three distributions matched byte for byte. Two permission-preserving extractions replayed the proof and production checks, including the cross gate. Of the historical 738 paths, 558 matched in all three trees. Of the extended 762 paths, 578 matched and 184 differed. All 552 raw differing instances remain. No stripping or normalization was performed. All 224 preprocessing comparisons, five new preprocessed verification subjects, 16 validator subjects, 255 expanded inputs, 44 cross-target programs, nine LIR files, two lifecycle images and 100 supplemental object and executable pairs matched. General host compilation nondeterminism remains open.

M1, M2 and P2 receive local evidence only. P1 and V1 remain partial. Linux x86-64 ran physically, Linux AArch64 under QEMU and Windows x86-64 under Wine. The two macOS targets were cross-built. H1 lacks four physical qualifications. Independent local replay does not satisfy R1. GD17 review tarballs and the early GD5 executable remain unavailable. No push, merge, publication, tag, release or external assessment occurred.

## Legacy and replay

The [command statuses](status.tsv) separate successful checks from incomplete workflows. The full legacy test and pre-tag returned Make status 2 with zero failures and respectively four and three unsupported groups. The full suite still lacks the foreign record comparison. Both have unsupported Mach-O runtime, argv and owned-array groups. Fuzz replay returned 2 with 261 resolutions and 60 historical exclusions. Saved decisions matched all 321 rows, including 33 SC0024, 24 SC0226 and three SC0806. All 294 compression rows matched the historical result byte for byte. The original unmodified logs and retries are in analysis/records. The review includes its own replay commands and sealed subject trees. All observations apply to the local host.

## Interpreting the result

The [original h domain](gd20.domain) still quantifies over compatible source and safety MIR states and arbitrary scope queries. The empty stack, then a single represented lexical child, gives a nonempty model domain. The child's parent is the old top, depth is the successor and the observable word is empty. The required statement also covers preservation through restoration and consumption, including sibling entries, and terminal overflow or allocation failure. The empty model and the successful parser regression give no general proof of the production preconditions.

The [write rows](writes.tsv) and [call rows](calls.tsv) are AST projections. They preserve the input unit and row for looking up operands in the sealed review. Missing type and region annotations are explicit. The 27 conditional write bindings remain subject to caller and lifetime checks. None of the 6,716 rows has an unconditional relevance or exclusion proof. The [supporting graph](support.tsv) propagates all five open bits to h. For a universal certificate, independent replay would have to establish those five input judgments from production transitions. A successful GD21 replay checks the operands of the local rules and refuses promotion.

|Original requirement|Result for the implementation|
|---|---|
|M1 live storage and callers|Partial. Selected layouts, origins and action frames require live input regions. No global caller derivation.|
|M2 safe failure|Partial. The counter and growth checks reject overflow before state publication. Allocation and diagnostic paths still require caller correspondence.|
|P1 runtime|Partial. Existing production refinements preserved. No new complete runtime correspondence.|
|P2 lowered callers|Partial. Tag and vector checks contribute to the frontend side. Lowering recursion and restoration remain open.|
|V1 failure validation|Partial. Synthetic failures cover two new guards. The per-runtime requirement remains open.|
|H1 physical|Incomplete. Linux x86-64 ran physically. Four more same-source physical runs are required.|
|R1 external review|Pending. Both review workflows use local replay.|

The historical local and strict graphs keep their original denominators. Padding remains discharged. Helper-union and helper-assign remain conditional in the strict graph. In the primitive graph the six previously derived rules are init, extent, frame, chain, suffix and table. Their status is in [the inherited replay](result.tsv). The new layer has eight groups of local checks. No open production obligation was removed. The 738-path GD20 baseline had 561 identical paths and 177 differing paths with 531 retained raw instances. The GD21 run of this same comparison had 558 identical and 180 differing paths. The extended set adds 19 comparison paths and the five new preprocessed subjects.

## Archive identities and validation

Run `sha256sum -c` with [the package manifest](packages.sha256) from the GD21 validation worktree. The [GD20 manifest](gd20.sha256) uses the GD20 validation worktree. The GD20 source, original and compact reviews, hardware package and original 443-byte certificate all matched their historical digests.

|GD21 archive|Bytes|Checks|
|---|---:|---|
|Source|3,901,136|Three byte-identical distributions and two independent extractions|
|Original review|1,827,356,029|14,887 checksums and 15,574 mode entries|
|Compact review|953,804,678|14,888 checksums and 15,575 mode entries|
|Hardware|19,344,384|165 payload hashes, 51 hardware hashes and 17 runtime hashes|

The first compact archive passed its own replay but failed a cross-check against the original permission manifest. Deduplication had joined the two manifests before the compact modes were written. This attempt remains under build/compact-first. The corrected construction moved the original list before deduplication. The saved list in the corrected extraction matches the original review. The 14,886 common content hashes agree. The extracted permission manifests include files and directories. The review packages precede this documentation follow-up. Their embedded report covers validation and legacy results. Use this checkout for the final archive measurements and [staging correction](replay.md).

Each final review was extracted separately and reconstructed byte for byte before replay. Each offline replay regenerated the mathematical certificates, checked source projections and inventories, ran the two focused regression executables and recorded 72 successful and 12 expected unsupported sealed translations. The manifest checks after replay and all 3,165 detached checks per review passed. Both workflows exited zero. The independent checker reported 955 GD21 refusals and incomplete production correspondence in both extractions.
