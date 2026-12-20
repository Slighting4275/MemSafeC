# MSC-024 GD22 qualification

| Question about the full production domain | Answer | Evidence |
|---|---|---|
|1. Complete production interner representation invariant? | **No** | The modeled induction requires caller and frame conditions. |
|2. Occupied bucket to live entry in every required production lookup? | **No** | A checked inverse map and initialized prefix support represented lookups. External updates can only be admitted with a frame proof. |
|3. Preservation through all production insertions, growth, rehash and entry replacements? | **No** | The symbolic internal steps replay. The source and current owner premises are open. |
|4. Complete applicable caller and preprocessing correspondence? | **No** | The direct-call projection and buffer proofs leave recursive token and indirect-write obligations. |
|5. Interner premise at parser tag insertion discharged? | **No** | The dependency mask at parser-premise remains 7. |
|6. Complete production tag insertion? | **No** | Pending count, interner applicability and live declaration frames have not been established together for all calls. |
|7. Complete MERGE? | **No** | Earlier units and all declaration sources must survive later writes. |
|8. Genuine internal h assumptions eliminated? | **No** | The original five open goals and parent remain. |
|9. First universally discharged production primitive family? | **No** | The primitive h evidence still checks four local A–T criteria. |

## What the replay establishes

For the represented transition system, start with an empty table at either observed initial capacity. Consider any finite sequence of returning hits, misses, capacity changes and successful replacements with valid inputs and preserved external storage. Fix any positive symbol ID. At a stable boundary, the ID is either unissued or has all five modeled facts. It lies in the count, owns a completed string reservation, has a typed entry in the current generation, occurs in the occupied image and has an occupied probe prefix. The symbolic update checks maintain the inverse map and initialized prefix. Thus an occupied slot in the represented map selects a positive ID at most C, inside the initialized entry range. The cyclic step calculation includes wrap. The result is conditional on the representation of the concrete operations, including the absence of incompatible writes. It does not establish exact full-key matching for arbitrary lengths above UINT32_MAX.

The implementation and the review evidence use the [typed state and derivations](rules.md), [26 decisions](matrix.tsv), [dependency ledger](ledger.md), [node specifications](dependencies.tsv), [machine-readable evidence](history.tsv), [argument sites](argument-sites.tsv), [historical h criteria](primitive-h.tsv) and [before-and-after accounting](dashboard.tsv). The [production function inventory](../gd21/functions.tsv), [call graph](../gd21/graph.tsv) and [write inventory](../gd21/writes.tsv) match the current regenerated files byte for byte. [Source locations](source-baseline.txt) retain the original production baseline.

### Length fidelity

The length comparison at [intern.c line 88](../../../src/common/intern.c#L88) and the field initialization at [line 108](../../../src/common/intern.c#L108) have different operand widths. On the pinned host, take an incoming size of 2^32. If a copy of that size succeeds, the stored length is zero. A second call with the same size cannot take the equality branch, even if its bytes and hash agree. This is a mathematical boundary case for the function interface. Reachability from supported compiler inputs remains unproved. The prefix inequality still bounds the stored side of a comparison when the length guard succeeds. It gives no full-key reuse theorem for this case. No size restriction was added to the production domain.

### Interner decisions

The [detailed matrix](matrix.tsv) gives the source subjects, proof dependencies and residual for each row. Local checks refer to the represented operations. A conditional result requires the stated storage or transition premises in the caller.

| Criterion | Decision | Criterion | Decision |
|---|---|---|---|
|I01 Original question|Retained|I14 Entry replacement|Conditional|
|I02 Complete operation inventory|Open|I15 Allocation generations|Conditional|
|I03 State relation|Local|I16 Shared frontend storage|Conditional|
|I04 Initialization|Local|I17 External writers|Open|
|I05 Bucket storage|Local|I18 Caller applicability|Open|
|I06 Entry storage|Local|I19 Preprocessing|Open|
|I07 Positive bounded ID|Local|I20 Failure paths|Conditional|
|I08 Indexed entry|Local|I21 Reachable histories|Open|
|I09 String extent and lifetime|Conditional|I22 Consumer lifetime|Open|
|I10 Lookup|Conditional|I23 Teardown|Conditional|
|I11 Insertion|Conditional|I24 Independent replay|Checked locally|
|I12 Growth|Conditional|I25 All assumptions discharged|Open|
|I13 Rehash|Conditional|I26 Parser premise|Open|

### Accounting across milestones

| Interner measurement | GD21 | GD22 |
|---|---:|---:|
|Original goal / remaining parent|1 / 1|1 / 1|
|Explicit open components within that parent|Unindexed|3|
|New independent obligations / assumptions|0 / 0|0 / 0|
|Gross / net production assumptions eliminated|0 / 0|0 / 0|
|New local component nodes, excluding the import|0|10|
|Unrestricted interner relationships|0|0|
|Direct operations / universally proved|132 / 0|132 / 0|
|Projected writer candidates / universally proved|52 / 0|52 / 0|
|Distinct direct file and caller pairs / universally proved|68 / 0|68 / 0|
|Complete reachable history / production qualification|Open / No|Open / No|

The counts in both columns use the same projection of unchanged production units. Direct operations include 3 initializations, 40 calls capable of insertion, 86 observations and 3 retirements. There are 24 file and caller pairs for the 40 calls. The exact total including all indirect writers and caller paths is unknown. Each of the three open components propagates to the parser through the new 18-node graph with 42 edges and 137 reachable pairs.

| Primitive h measurement | GD21 | GD22 |
|---|---:|---:|
|Original / remaining / newly discovered obligations|11 / 5 / 0|11 / 5 / 0|
|Gross / net elimination|0 / 0|0 / 0|
|Remaining composite assumptions|1|1|
|Direct edges / reachable pairs / foundations|36 / 114 / 3|36 / 114 / 3|
|Proved callers / open callers|0 / 10|0 / 10|
|Candidate writes / universally unresolved|6,716 / 6,716|6,716 / 6,716|
|Proved irrelevant / universally proved relevant|0 / 0|0 / 0|
|Conditional / selected open / unclassified|27 / 129 / 6,560|27 / 129 / 6,560|
|Local A–T checks / universal qualification|4 of 20 / No|4 of 20 / No|

### Smallest unresolved production step

In [sc_pp_text](../../../src/front/pp.c#L294), a non-generated token selects a file by spelling.file_id and returns file->content + token->spelling.offset with spelling.len. Both scans of sc_pp_stringize require a live matching reservation and a consistent length. The interval proof shows narrowing cannot enlarge a valid natural interval. The record proof selects the current file-array generation and retains the content pointer across a represented replacement. The checker still cannot derive that every raw token arriving through macro substitution and recursive expansion came from that same initialized source and survived all intervening writes. It also lacks a global bound justifying every source table, line index and token vector operation.

The focused next implementation step is to carry a file ID, content generation and initialized interval with each token through actual vector creation, realloc, substitution and rescanning. Discharge the unchanged-owner conditions at both calls to sc_pp_text, including the generated, numeric and error branches. This is a caller and effect correspondence problem. Additional capacity arithmetic at [the original lookup](../../../src/common/intern.c#L86) cannot settle it.

| h obligation | GD21 | GD22 | Concrete residual |
|---|---|---|---|
|MERGE|Open|Open|In frontend_parse_source and sc_parse, establish the incoming interner and parser frame, and keep the declaration returned by sc_parse_top_decl live through metadata stores and vector construction. At frontend_parse, preserve earlier source ranges across each later unit and memcpy.|
|PRIOR|Open|Open|At the next interner call show intervening PP and diagnostic aliases preserve the active arena head, cursors and published bytes. Extend that frame through pre-MIR pass dispatch.|
|NESTED|Open|Open|On return from each recursive sc_lower_stmt traversal, re-establish current live array generations and unchanged active ancestry in the lowering context.|
|CONTROL|Open|Open|At each sc_enter_scope and restoration in the four site families, derive the actual valid parent, live owner and restored context from the caller path. Ten upstream callers remain open.|
|CONSUMER|Open|Open|For every retained link, show the last read in downstream local and variable consumers precedes retirement on the corresponding sc_frontend_destroy path.|

The original fresh-child, successor-depth, parent-link and empty-word condition remains in [the domain](../../../verification/gd20.domain). A stack failure cannot be counted as a successful entry. The 76 historical MIR initializer sites and four lexical sites remain unchanged.

### Independent mathematical evidence

| Witness | Bytes | SHA-256 | Negative checks |
|---|---:|---|---:|
|GD22 indexed|24|51eb47175417be62bf30a6b457b0790aa5ac65f919b2593be52d2cf9560ce555|24|
|GD22 history|262|870ceb40e643e023f5156960cdde046d1a276c6158d2bd73df47c1b45cea4248|648|
|GD21|315|5a7eab2a1f89b2d73959b8173e121ffa2925e734b5da892fded1b70796f43451|955|

The larger witness includes capacity cuts, adder, inverse, entry selectors, phase and generation outputs, per-ID observations and graph edges. Its 648 refusals comprise 262 truncations, 262 complements, 63 decoded operand combinations, 42 deleted direct edges, 18 self-edges and one promotion attempt. The 24 initial refusals are separate. The review adds six spelling, eight origin and three counting or path checks. These are checker validation, with no credit toward assumption elimination. The [GD21 identities](../gd21/identity.tsv) distinguish the original GD19 and GD20 certificates from regenerated forms. The historical 425 and 63 GD19, 886 and 56 GD20 and 15 supplemental tag refusals remain separate.

## Validation and correspondence

The branch is verification/msc024-interner-invariant. Its verified first-parent chain is as follows, from oldest to newest.

~~~text
2539d762ceffa9d5cb52bd2f4a0aeae6199db79d  GD20 implementation
046f40aa92c759155838f321478a9bca6e5885a0  GD20 documentation
44c3dd58241ab9d9ea83fb785510f5b261b845b7  GD21 implementation
43272a3a5e385a5ed02fdff6a68d3b62a7917ec8  GD21 documentation
7b081a10f303008a202e2a662eab0faf41b41c1b  GD22 indexed checkpoint
4afc1783831576950d2b76b64552ec6562dbd4ea  GD22 validated implementation
~~~

The clean validation checkout was ~/src/memsafec-msc024-gd22-final. Separate final-test, final-legacy and gd22-aliases worktrees and build/extractB and build/extractC preserve the independent runs. The earlier checkpoint worktrees and attempts remain intact. Production sources, supported language, release and debug configurations and timeouts are unchanged. No publication or performance work was performed.

The [status list](status.tsv) and [gate report](gates.json) distinguish command status from qualification. The exact driver was /opt/fil/bin/filcc 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb with -std=c23 -Wall -Wextra -Werror. Policy inspection grew from 224 to 228 commands. All ten forbidden overrides, two implicit rules and 17 installed component digests were checked. No unintended compiler invocation was observed. Each of the nine mandatory gates returned zero with no omitted cases. The cross gate took 147.767 seconds against the unchanged 300-second limit. Two unsupported production translations and one unsupported register allocation remain. The release command returned 2 because the reporter returned 1 for missing physical evidence.

The historical proof denominators remain unchanged, including 28 permanent invariant IDs, ten partial classifications, 23 acceptance paths, nine arena helpers, 6/9 general functions, 7/7 exit plans, 12/12 move refinements, seven optimization instances, 83 blocks, 441 instructions, eight drain loops, 14 promoted stack slots, 15 symbolic LIR guards, 20 linked positions, 44 native scenarios and 16,268 steps. The GD16 origin observations, GD18 and GD19 cleanup transfer campaigns, GD20 allocation failure and GD21 representation guards remain in the proof and review workflows.

The four solver exports and diagnostics matched GD21 after restoring the omitted 512-input corpus in the development run. The 921-input result retains 3,813 block entries and 77,182 statement boundaries. Other inventories retain 919, 920 and 512 subjects. The demand split remains 298 accepted and 214 rejected. The historical checks include 4,096 dense graphs, 131,072 endpoint checks, 269 borrowing classifications and 2,928 code-generation comparisons. The diagnostic replay returned 222 accepted, 240 required conflicts, 114 conservative rejections and zero missed required conflicts. The publication test launched 2,472 concurrent invocations across 32 forced relinks. All three fixed-object relinks matched.

### Local qualification gates

The release reporter records stable inputs and a clean implementation commit. No unexpected resource-limited case was reported.

| Gate | Exit | Omitted cases |
|---|---:|---:|
|verify-invariants|0|0|
|verify-semantics|0|0|
|verify-proofs|0|0|
|verify-backends|0|0|
|verify-optimizations|0|0|
|verify-coverage|0|0|
|safety-test|0|0|
|verify-cross-targets|0|0|
|verify-vector-targets|0|0|

### Global comparison

| Measurement | GD21 | GD22 |
|---|---:|---:|
|Translation units / definitions / call graph rows|55 / 1,338 / 5,018|55 / 1,338 / 5,018|
|Structural / restricted transfer|120 / 108|120 / 108|
|Conditional whole functions / bounded executions|92 / 99|92 / 99|
|Universal primitive families / complete executable correspondence|0 / 0|0 / 0|
|Local indexed imports open / leaves / edges / pairs|0 / 25 / 151 / 988|0 / 25 / 151 / 988|
|Strict assumptions open / leaves / edges / pairs|2 / 27 / 153 / 1,018|2 / 27 / 153 / 1,018|
|Strict historical eliminations / conditional helper replacements|1 / 2|1 / 2|
|Typed support edges / reachable pairs / unresolved mask|23 / 110 / 31|23 / 110 / 31|

The one historical elimination remains padding. Helper-union and helper-assign are locally discharged and strictly conditional. The new interner graph records a supporting theorem for h and has no independent primitive credit.

## Reproduction

[Measured comparisons](reproduction.tsv), [snapshot paths](snapshot.list), [subject identities](repro-subjects.sha256), [raw GD22 tool hashes](gd22-raw.sha256), [package digests](packages.sha256) and [offline instructions](review.md) accompany the report. Three distributions matched byte for byte. Two independent extractions preserved permissions. Both passed their proof and production gate runs. All 224 historic preprocessing subjects, five GD21 subjects, four GD22 subjects, 16 validator inputs, 255 expanded inputs, 44 cross-target images, nine LIR snapshots, two lifecycle images and 100 supplemental object and executable pairs matched across the three builds. The inventories overlap.

| Comparison set | GD21 identical / different | GD22 identical / different | GD22 raw instances for differences |
|---|---:|---:|---:|
|738 historical paths|558 / 180|560 / 178|534|
|762 through GD21|578 / 184|580 / 182|546|
|783 through GD22|—|599 / 184|552|
|10 independent review inputs and tools|—|8 / 2|6|

All raw comparison artifacts are retained. The two new differing paths in the 783 set are the host checker binaries. Both new certificates and the machine-readable result matched. Both extra review tool binaries varied across builds. General host nondeterminism remains open. The four GD21 package hashes were reverified. GD17 review tarballs and the early GD5 executable remain unavailable.

## Sealed local reviews

Both workflows returned 0. Each extraction passed its checksum and permission checks before replay. Reconstruction matched the compressed bytes exactly in each case. After replay, both full file manifests and both sets of 3,228 detached hashes still verified. Both extractions regenerated the same two GD22 certificates, history output and argument records. The final log trees matched the originals. The compact archive retained the original mode list byte for byte in analysis/ORIGINAL_MODES.

| Package | Bytes | File hashes | Mode rows | Sealed translations, successful / expected unsupported |
|---|---:|---:|---:|---:|
|Original review|1,853,090,870|16,062|16,842|72 / 12|
|Compact review|979,702,209|16,063|16,843|72 / 12|

The distribution has 4,096,153 bytes. The hardware package has 19,563,740 bytes. Its reconstruction matched, including 189 mode rows. All 173 payload hashes, 51 hardware hashes and 17 runtime hashes verified. Hardware package verification leaves physical qualification open.

The [outer package digests](packages.sha256) and [replay log and manifest digests](review-replay.sha256) are relative to ~/src/memsafec-msc024-gd22-final. The archived reports describe the state before sealing. This documentation follow-up adds the results of opening the archives, the accounting tables and an explanation of the length boundary. The unmodified implementation is the parent of this documentation commit.

## Original MSC-024 acceptance

| Requirement | Result |
|---|---|
|M1 live storage and callers|Partial. Indexed and generation rules help with represented interner storage. Full caller frames remain open.|
|M2 safe failures|Partial. Local phase and terminal checks cover selected allocation outcomes. Actual caller failures and unsupported representability boundaries remain.|
|P1 runtime production correspondence|Partial. Historical evidence preserved with no new whole-runtime theorem.|
|P2 lowered caller correspondence|Partial. The parser and vector composition gain conditional interner evidence. Recursive lowering and restoration are unresolved.|
|V1 per-runtime failure validation|Partial. No additional runtime was qualified.|
|H1 physical qualification|Incomplete. Linux x86-64 ran physically. Linux AArch64 ran under QEMU and Windows x86-64 under Wine. Both macOS architectures were cross-built. Four matching physical executions remain.|
|R1 external assessment|Outstanding. All replay was local.|

## Legacy results

The first final-test and final-legacy attempts stalled in Wine startup after using a prestarted server. Their initialization was stopped, and the original prefixes and logs were retained. Clean-prefix retries with the repository's default Wine preparation returned Make status 2 with zero failures and four unsupported groups for test and three for pre-tag. The unsupported Mach-O runtime, argument and owned-array groups remain, plus the full suite's foreign record comparison. Fuzz replay returned 2 with 261 resolutions and 60 exclusions. Saved decisions returned 0 with 321 matches and zero mismatches, including 33 SC0024, 24 SC0226 and three SC0806 outcomes. All 294 compression rows matched GD21 byte for byte.

The checkpoint, implementation and final validation records are separate. An earlier preprocessing attempt lacked its output directory. The corrected three-tree campaign passed. The independent caller review was rerun after the cardinality lift was expressed using the two reduced ranks and the induction hypothesis. The final review adds a separate source-manager check. These review tools are packaged evidence outside the implementation commit. No changed host binary was substituted for an earlier one.
