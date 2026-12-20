# MSC-024 GD29 qualification

1. **NO** for B. No connected proof covers all preprocessing service returns, declarations and final reads.
2. **NO** for the unconditional selected append trace. The pop and append relation follows the real calls on both true and false returns under a service frame. A nested macro can change shared storage. Its concrete postcondition is still missing.
3. **YES** for the production append theorem. **YES** for Class 5 at sc_pp_push under the [typed entry contract](rules.md). This adds one component.
4. **NO** for the whole parent and child relation. All five continuations compose conditionally. The remaining alias and lifetime premise concerns indirect writes between calls.
5. **NO** for arbitrary temporary scanning, hide lists, variadics and nested spelling. The current table, arena and input origins must survive all intervening effects.
6. **NO** for active evaluation and **NO** for ordinary expansion. Prepared windows and direct prefix transfers leave expression, expansion and shared heap obligations.
7. **NO** for loop induction. Control selection supplies no service postcondition.
8. **NO** for all nested and later T2 entries. Both arms occur. The arithmetic and concrete observations require live operands and a preserved table relation.
9. **NO** for parser and type lifetime coverage. The list budgets and iterative suffix rules have input contracts. No proof yet constructs all well-founded declaration graphs.
10. **NO** for every narrowed diagnostic use. The low-word slice rule requires valid consecutive positions. It does not show that all consumers receive those positions or display the intended location.
11. **NO** for P03, **NO** for P05, **NO** for P06, **NO** for P07, **NO** for P08, **NO** for P09, **NO** for P10, **NO** for P11 and **NO** for P12. Each [original row](obligations.tsv) records the first missing implication.
12. **NO** for universal insertion, **NO** for shared writers, **NO** for Class 6 and **NO** for Class 7.
13. **YES** for a local premise reduction. The history of completed direct appends is derived within the frame, and the direct failure interpreter now runs in the validated implementation. **NO** for removing a historical leaf, qualifying a primitive h obligation or closing an MSC-024 requirement.

A stays established. B and C stay open. The admitted domain, six orders, allocation outcomes, ownership boundaries and observations are unchanged. No production code changed. The implementation is 0aa7ee3eea03fc24fca798fb17078c80bc3b92da, tree 9510c3b7f3ec5625d83b104aaeb04ed9935acade, directly on 0e546b57d519013acdc87888ed9d9b8d44d8dbb5. The [verified ancestry](ancestry.txt) records the local chain through GD23. The GD28 implementation was f827544f684cf459a545d5c9f4e3d6d953d68f45. Its documentation-only child is the required base.

## What the production trace establishes

The [rules](rules.md), [evidence by cut](route-ledger.tsv), [constructors](constructors.tsv), [exits](failures.tsv), [pairs](call-pairs.tsv) and [operands](links.tsv) separate entry, transition and caller applicability. P01 retains lexical return and first-window selection. P02 retains named write closure. P04 retains guarded continuation. The [dashboard](dashboard.tsv) compares scopes with GD28. The [trusted base](trust.tsv) includes the source interpreter, language and allocator model and service boundaries. Syntax recognition, affine partitioning and word equations are specialized checks. No general C semantics or machine-code equivalence is inferred.

At pp.c 414 a fresh selected descriptor starts empty. A hit bypasses expansion. In sc_pp_expand, work on the private stack can change the next token without changing the output. Ordinary pops alone supply the captured arguments of sc_pp_push at 600. Under the recursive frame, X01 and X02 derive the count, ordered sequence and backing event through free of the input at 603. A false return can still mark the argument expanded. The direct continuation interpreter shows why this path unwinds before reuse. The enclosing macro frees each expansion, args, raw and body, including a nonempty prefix. A terminal stop imposes no normal cleanup obligation.

The [five cases](child.tsv), [direct suffixes](unwind.tsv) and [implementation transcript](check.tsv) retain hit, denial, success, failure after entry and terminal stop. X03 checks the cache states reachable at the next substitution head. The 101 occurrences across 76 pairs and 22 bodies still include three by-value pairs and three write sweeps. No production edge changed. The [observer](observe.tsv) runs a generated, instrumented copy against the actual bindgen entry. There were 44 complete and 44 partial traces through condition and ordinary expansion, direct and optional arguments, with zero through 130 committed tokens. Four partial traces used an expansion diagnostic after 34 commits. The other 40 used wrong arity. Two injected realloc refusals stopped at zero and 16. Another 129 captures tested self-append. These observations establish reachability for the represented examples. Instrumentation and fault injection are distinct from a proof of an unmodified execution.

The checker verifies 26 rejection reasons including old-value loss, invented history, omitted or duplicated output, wrong order, generation, owner, alias escape, partial disposal, failed reuse, circular recursion, service omission, type output, truncation and invalid promotions. Seven immediate failure suffixes and fourteen alterations were rebound from the GD28 review. Historical negative campaigns still run, including equal-length wrong spellings, stale scanner storage, missing terminators and incompatible joins. X05–X08 are supplemental checks outside the implementation. They address [T2 and paste](query.tsv), [parser budgets](parser.tsv), [EOF delivery](delivery.tsv) and [hide-list origins](heads.tsv). These supply conditional results only.

## Continuity and outstanding work

The longest established general prefix runs from the private initialization through the root lexical return at pp.c 1044 and first control window at 1056–1076, including the corresponding earlier failure and stop alternatives. The first gap depends on the chosen service. At 1099 or 1116, prepared defined inputs need a full evaluation postcondition. At 1152 ordinary processing needs the raw suffix relation at 650, 612 and 414. In the selected child, the first unproved successful recursive join is the return from sc_pp_expand_macro at 598 to the next pop at 593. The current private stack must consist of exactly the surviving suffix and compacted rescan values, with live origins, a preserved enclosing descriptor, dictionary and arena, and symbol meanings in the current interner. The local word equation assumes these service effects. Other first windows can instead require include, embed or directive effects.

A small next lemma is the temporary scanner return at 331–347. Instantiate the GD26 lexical rule on the fresh manager with an arbitrary already populated interner. Transport the earlier key map and arena events through each lexical publication. Derive a live generated ID and current hide head at cleanup, including the PP-number fallback, or a disposable failure. This supplies a missing premise of the rescan join. Successful decimal conversion at 301, general external effects and final use remain separate. At bindgen.c 80–122 the conditional suffix includes the false parser branch, attempted writes even on ignored stream errors, and destruction of tokens, sources, interner and arena in order. The caller retains the stream. The [actual output tests](route.tsv) cover four exact drafts, four returning stream errors and three false returns with empty output. See the [corrected totals](route-totals.tsv) below.

## Initialization, T2 and qualification

In [order results](final-use.tsv), A, B and C in the evaluation column stand for defined, __VA_ARGS__ and __VA_OPT__. All six initial orders preserve the 18 unchanged-table positions and exclude the 18 corresponding rehash alternatives. Both builtins, initialization failures, 20 lexer schemas, 13 helper ranks, both represented dynamic root arms and the 330, 96, 177 and 1160 byte certificates replay. The new operation proposal has 424 bytes. The three previous local Class 5 results concern the interner probe, sc_pp_text and the stringification byte loop including 256 octets, three guarded reads, arbitrary length and 13 controls. All three remain valid at their original boundaries. The wide regression uses length 4294967296 and offset 4294967297. The deep type regression checks all 24000259 bytes for 500000 pointer suffixes.

At b = 512 the first prospective count satisfying 10(C+1) ≥ 7b is 359. The starting count is therefore 358. At 356 both observed queries keep the table. At 357 the next matching query can already grow it. At 358 the first query grows it. The 18 observations cover all six orders. The mismatch loop is internal to T2. Its 18 internal obligations are separate from the 18 initializer positions. Global applicability of historical 78→83 and 80→83 is still 0/2. All six arbitrary last-use rows remain open.

The [seven dependency views](ledger.tsv) retain 25 local leaves, 151 direct dependencies and 988 reachable pairs. Strict counts are 27, 153 and 1018. Gross and net historical elimination are zero. Padding remains discharged. Helper-union and helper-assign remain strictly conditional. Caller-inputs still needs all live spelling operands. External-writers needs all shared effects. Last-uses needs actual lifetimes through consumption. The interner mask stays 7. T1–T10, [C01–C30](../gd27/criteria.tsv), [I01–I26](../gd27/matrix.tsv), [h A–T](../gd27/primitive-h.tsv), 28 safety IDs and ten partial links retain their criteria. T4–T7 can reuse token preservation under X01. T8 still needs live nested entries. T9 needs composition and T10 needs the complete history. Direct operations remain 132 across 68 contexts, with 32 operations and 13 insertion sites in the bindgen projection. Local scalar frames stay 6/52, universal writers 0/52 and insertion sites 0/40.

The [candidate reconciliation](writes.tsv) matches unit, function and projection in source order. Of 6716 GD27 candidates, 6712 retain their projection, four union fields remap and none disappear. Five high-word stores and two aggregate initializers give 6723 in GD28 and GD29. Of retained identities 6125 change source location. The 27 conditional, 129 unresolved and 6567 unclassified candidates are separate from elimination. Bindgen bypasses MIR entry. For h, MERGE still needs tag and declaration composition, PRIOR needs preceding writer preservation, NESTED needs actual lowered calls, CONTROL needs four entries and restorations and CONSUMER needs region analysis through last link use. The baseline remains one composite assumption, 36 direct dependencies, 114 reachable pairs, 4/20 local criteria and ten upstream callers.

|Requirement|Decision|
|---|---|
|M1|Open. No general caller and alias invariant.|
|M2|Open. Shared writes on partial and terminal paths still need a complete heap derivation.|
|P1|Open. The four local components leave production operations outside their scope.|
|P2|Open. No universal lowered scope-entry caller.|
|V1|Open. Failure coverage is partial.|
|H1|Open. Physical Linux x86-64 was exercised locally. QEMU Linux AArch64 and Wine Windows x86-64 supplied emulated observations. Both Intel and Apple Silicon macOS were cross-built. Physical AArch64 Linux, Windows x86-64 and both Macs still need same-source evidence.|
|R1|Open. Independent external assessment remains outstanding.|

## Validation and reproduction

The [workflow record](status.tsv) separates direct driver exits from Make exits. The [release report](gates.json) and [safety report](safety.json) record the implementation commit, clean source checks and gate results. All nine mandatory gates returned zero. The 300-second cross-target deadline was unchanged, with no omissions or unexpected resource limits. There were six supported translations, two unsupported translations and one unsupported register-allocation subject. The release reporter returned 1 and Make returned 2 pending same-source physical evidence.

The compiler was /opt/fil/bin/filcc, Fil-C 0.687 at 36f07a2f8f8141b3488d7ca20a680fd629886eeb with -std=c23 -Wall -Wextra -Werror and the existing configuration flags. The driver digest was 3adfd123321cffc83bf9b81f56023afdc3e667247937bde0eee5a1ed3a8635cc. All 17 component hashes matched. Policy inventories reproduced 235, 243, 246, 249 and 258. GD29 adds seven verifier builds for prefix, domains, unwind, route, derive, check and observe. The policy audit refused ten overrides and two implicit rules, with zero unintended compiler invocations. The publication run recorded 2472 launches over 32 forced relinks. Three fixed-object links agreed on f73062d91c933b91086e06ef3f2bd4e0056f0307440280e4ea7aff6104267bbb.

All 159 retained input identities and 167 mode entries were checked before the legacy workflows. Four solver exports and their diagnostics agreed with GD28 across the 919, 920, 921 and 512 sets. The preserved inventories include 3813 block entries, 77182 statement boundaries, 298 demand acceptances and 214 rejections. The focused checks retained 4096 graphs, 131072 endpoint comparisons, 269 borrowing decisions and 2928 code-generation comparisons across 183 units and 16 configurations. Capture-old, store-replacement, destroy-old retains its ordering and the expected outputs 199299399 and 2.

The [prior packages](previous.sha256) matched before independent GD28 replay. The GD17 review tarballs and early GD5 executable remain unavailable. Descriptions of those historical artifacts are records, without a fresh byte check. [Three source streams](distributions.sha256) agree byte for byte. B and C in the reproduction directories denote permission-preserving fresh extractions. They passed proof, source, policy and target checks. All 203 deterministic subjects including the original 126, 224 preprocessing inputs, 44 cross-target programs, nine arena LIR snapshots, two lifecycle images and 100 supplemental object and executable pairs were equal.

|Inventory|Compared|Identical across three|Differing paths|
|---|---:|---:|---:|
|GD28 implementation recorded|969|765|204|
|GD29 on GD28 implementation list|969|764|205|
|GD29 implementation|1012|802|210|
|GD28 combined recorded|1091|869|222|
|GD29 on GD28 combined list|1091|867|224|
|GD29 with in-tree review subjects|1143|912|231|
|GD29 including the two further reviewers|1145|912|233|

The [implementation list](extended29.list) adds 43 paths. The [comparison list](final29.list) retains the 122 older review paths and adds nine in the extracted roots. Two independently built executables for delivery and heads are retained separately in the analysis directory. Their observations agree. Retained raw data includes 633 GD27 and 666 GD28 historical instances, [693 in-tree instances](raw.sha256) and all six [delivery](delivery.sha256) and [heads](heads.sha256) images. All 699 current differing instances remain unnormalized. Host binaries remain nondeterministic.

The initial historical policy extraction ran from a subdirectory and lacked the targets. Extraction from the repository root restored every target. Two early solver input checks ran before fixture generation had finished. After generation all required hashes matched. An early parser review classified eleven parenthesized loads as mutations. Replaying after inspecting the AST reduced the mutation count from 38 to 27. Two development builds of the hide reviewer rejected a conflicting main macro and a renamed main missing its return. The corrected helper uses a separate void entry. Its first output capture used the build directory as root and produced no result. Running from each actual source root produced three matching transcripts. The final comparison list is under review29/analysis. An initial digest attempt used a nonexistent path one directory higher. The corrected run covered all 1143 files. These were review or staging retries. No implementation edit followed validation.

Legacy test and pre-tag each returned Make 2 with zero failures and respectively four and three unsupported groups. Foreign record dumps add a group in test. Both runs retain three Mach-O trampoline groups. All [294 compression rows](compression.tsv) match GD28 exactly. Fuzz replay returned Make 2 with runner 1. A separate-stream repeat shows 87 of 107 resolved on each target for 261 resolutions and 60 baseline exclusions. The saved-decision run matched all 321 rows with 57 diagnostics, three unsupported cases and no mismatches.

See the [ownership and last-use matrix](ownership.tsv) for the disposal authority and remaining premise at each cut. The [obligation changes](changes.tsv) distinguish local inferences from assumptions transferred to their callers. The [offline instructions](review.md) cover replay on the pinned host.

The [worked trace](trace.md) derives one successful relocation and the matching recoverable and terminal failures from the generated header and explains which values the observer compares.

## Sealed evidence

The [detached hashes](packages.sha256) refer to the validation worktree. The archive names distinguish the tested revision from the subsequent documentation commit. The reviews contain pre-seal reports. This document adds detached identities, post-seal checks and explanatory tables.

|Package|Bytes|SHA-256|
|---|---:|---|
|Source|5898731|61cb0d293dac7f5e8f931b23b48c2dd57649d6940f7f78bcee30c32f8fd5d500|
|Original review|4215722584|6e2e948301bed23a3d8e2e84b8ee3d42270a5bc0dddce59fb55ed88d066cb5e7|
|Compact review|4099125235|e73a5d90bc39adfb9b4bdd00fdb0df56a97c0d18087445c8c477e07d3204152a|
|Hardware|7436566|1d0dacb63c59ac60b60aa7b0acf48c6136005910f3f8752706384e844355dc6d|

The two review trees share 41268 checksum records including MODES, up from 30567. The history subtree retains 30568 files including its own manifest. The current source and build roots add 10014 files. Analysis adds 683. Two replay makefiles and MODES account for the other three. The 43305 mode records include directories and the checksum file itself, compared with 32074 previously. Every regular file except SHA256SUMS occurs in the checksum list. Hard links in the compact tree leave the checked paths, contents and modes unchanged.

Hardware grew from 314 to 347 payload digests. New paths are the 30 files in gd29, the replay and rules documents and the final-use table. The implementation source archive replaced its predecessor. The package reconstructed byte for byte. Its 369 mode entries matched. All 51 named checks, 17 runtime checks and 21 local output comparisons passed, including a repeat from the extracted package and post-run digest check.

### Route count correction

The final line of the frozen route.tsv understates the total by one exact output and one write error. The driver calls full(true) for 356, 357 and 358, then once for a nested include. Each invocation checks an exact draft followed by a returning stream error. Three subsequent calls verify empty output on wrong arity, parse failure and missing input. The [detached count](route-totals.tsv) distinguishes the eighteen isolated type strings from the four complete drafts. The validation-root observer tracked successful temporary stream comparisons and checked ferror before closing the refusing stream. It preserved the original byte comparisons and reproduced both original output streams exactly. This corrects the qualification record. The archived GD28 supplement and validated GD29 driver still emit the original subtotal. Their prior TSV and JSON summary fields must be read with this correction. No production edit or change of passing cases was required.

### Compact replay retry

The first [compact rehearsal](linked-attempt.sha256) reconstructed successfully. Its parallel replay failed at the B copy of verification/gd25_witness.c:9. Twelve files named route.h shared an inode. One writer put a redefinition of defined into the blank-header test of another build. SC0029 was the correct response to the bytes read. The witness exited 1, replay returned 2 and the combined sealing Make invocation returned 2. The original review completed independently. The failed archive and logs remain under build/linked-first, build/check29/linked-first and build/linked-first-replay.log.

The replacement restored independent copies for route.h, deep.h and the primitive fixtures before archiving. This changed only storage sharing in the compact package. The content and permission manifests still match the original. The compact retry used the same parallelism and acceptance conditions. Its extraction is build/check29/retry. The original worktrees and GD28 evidence are unchanged.

### Final replay result

Both final [offline replays](review-replay.sha256) passed. The [three reconstructions](reconstructed.sha256) match the corresponding package bytes. The [manifest comparisons](manifests.sha256) include both extractions. SHA256SUMS verified again after execution in each review. Each contains 72 historical successes and 12 expected unsupported outcomes at GD27, the same counts for the preserved GD28 run and the same counts for the three current roots. That gives 216 successes and 36 expected unsupported outcomes per archive. There are 81 comparisons in the retained GD28 candidate replay and 117 in the current GD25–GD29 replay. Independent delivery and hide observations, write reconciliation and three-way comparison masks also agreed. Replaying an archived case does not change its qualification class.
