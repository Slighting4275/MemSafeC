# GD41 review and qualification

[Assessment](report.md) · [Interfaces and controls](acceptance.md) · [Production proof](ownership.md) · [Supervised reproduction](preflight.md) · [Guard history](stops.md)

## V · Independent review

Read-only reviewers independently examined the source and changes. Specification review covered the theorem, induction, lifetime and source transfers. Architecture review checked the older partition and production consumer. Standards review covered dependency freshness, command capture and negative cases. A separate guard review examined termination and successful evidence. This is internal review. Earlier draft positions are identified by function and current line region where the old code was replaced.

### Specification and architecture

|Severity and location|Distinguishing case and consequence|Correction, test and independent disposition|
|---|---|---|
|High · stack.h 65–146, check.c 56–102|When J retires, C₀ can still be null or full. The earlier cut did not execute the actual post-J append. A stale backing could satisfy the projection.|Carry the old cut, classify empty, first, spare and full transitions, write after retirement and check the exact returned point. M(J(K)) and the 32-prefix case exercise the two extremes. Re-reviewed within the explicit transfer scope.|
|High · check.c 56–102, 144–168|An independent synthetic call could validate even if the actual selected result failed to rejoin the parent.|Apply mapped41 and close41 to the actual substituted word. Change the returned event or parent and require the corresponding rejection. Independent review confirmed the current linkage and residual written lifting.|
|High · production.h 101–129, 184–189, 270–287|Definition K has J's span. Mixing zero and successor prefix coordinates gives a wrong byte for a carrier. An ignored one-wrapper case with a prefix would charge a use it never performs.|Require at least two wrappers. Derive separate origin and span. Substitute one common m everywhere, including file bound. Identity prefix lengths 1 and 32 now give offsets 56 and 118. Wrong shifts and prefix terms fail. Independent check of the final formulas passed.|
|High · production.h 10–61, 130–183|Hide count could be off by one, equality could compare the wrong name, and an old head could stand in for a copied node. Equal u ranks could spuriously depend on generation.|Represent a fresh typed cons, check copied link, carried rank, reversal and exclusion of K. Separate u coordinates from backing ordinal. Check changed history and occurrence terms. Independent re-review confirmed the correction.|
|High · production.h 190–200, 279–323|The resumed argument can contain stars independent of nesting depth. Conflating coordinates drops a suffix or a growth case.|Separate suffix variables, preserve older input and test invocation on first, spare and full continuations. The 33-element and two-star trace exercises the distinction. Re-reviewed.|
|High · check.c 92–99|Successful null child output does not imply an absent body. J() publishes and drops a marker.|Model the marker and retirement. Empty result and altered empty.marker control re-reviewed.|
|Medium · observe.c 20–71, trace.h|Checking just final text cannot distinguish two identical tokens, a wrong early cache or a wrong diagnostic.|Compare complete ordered observations with [expected output](../../../verification/gd41/expected.tsv) and check nesting, returns and diagnostics. Re-reviewed. The trace prints token.sym and spelling offset, with no generated-key inverse check.|
|High · ownership.md M–N, initial line 95|M(u J(u,v)) had a live cache at the child's false return. Calling it live at M's own return would read freed storage.|State the cut at 414–417, unwind at 528, free at 581 before 585. The arity controls and fresh independent review confirmed this distinction.|
|Medium · ownership.md P, initial line 109|At J's 598 resumption an earlier u still exists. Limiting survivors to scheduled dependencies loses older roots.|Preserve every earlier root and exclude references into retired private storage. Re-reviewed with the earlier-prefix example.|
|Low · ownership.md L and M, lines 77 and 91|483–484 execute even for an identity. Overflow abort occurs at 237.|Limit the excluded optional block to 485–510. Distinguish abort at 237 or 240 from capacity computation at 238. Re-reviewed against C.|
|Low · acceptance.md final example|A trace of widz@30/K alone cannot prove the generated-spelling lookup at 340.|Separate token.sym, the null 341 intersection and the fresh 564 head. Keep this as an open producer. Final source review accepted the open classification.|

### Standards, supervision and historical evidence

|Severity and location|Distinguishing case and consequence|Correction, test and independent disposition|
|---|---|---|
|High · storage_guard.c 87–187|A new process group can outlive an interrupted leader and write late. An adopted child exiting 17 could leave apparent success.|Use subreaper adoption, group and direct-child signalling, escalation and ECHILD. Regress new groups, foreground and adopted failure, independent inherited pipe and stubborn timeout. Re-reviewed at the final object.|
|High · storage_guard.c 134–185|Sampling before wait missed the final write interval. Earlier status did not distinguish a child exit from the guard stopping a writer.|Sample after reaping, record status and signal independently, surface orphan, grace, auxiliary and measurement state. Test leader exits 124 and 125, child signal 9 and descendant drain. Final re-review passed.|
|High · storage_guard.c 189–194, 260–268|A process can unlink and replace the captured stdout path while the open descriptor still flushes correctly.|Compare both open inodes with single-link regular paths. storage_guard_test.c 25–29, 90–97 substitutes stdout. Child 0, guard 125 and preserved scratch. Final re-review passed.|
|High · gd41/attempt.c 103–166|A dry-run override, substituted archive or unbounded timeout descendant could leave a plausible row without the intended gate.|Reject environment overrides, verify the distribution, source and driver identities, preserve 300 seconds with kill grace and record the actual foreground. Wrong digest and dry-run regressions re-reviewed.|
|High · gd41/attempt.c 171–222, audit.c 42–74|An externally written success row or copied result cannot establish its launch location. Relocation once overwrote an interrupted transcript.|Reserve before launch and never relocate. Check seven identities, attempt, root, command, guard, raw streams and reporter predicates. Missing, copied and truncated evidence rejected. Re-reviewed with the separate GD40 Wine pilot.|
|Medium · gd41/receipts.c, first two fabricated reservations|The first audit test stopped on an absent earlier reservation. It did not actually test the intended fake launch.|Eight added lines at 0a2a23c verify each fabricated launch directly for 65 and exact diagnostic, then present the first to the auditor. The corrected preflight and both fixtures were re-reviewed. No mandatory outcome predates the correction.|
|Low · storage_guard_test.c 85–145|Case-index assertions require synchronized edits when adding cases.|Keep the explicit tested table order. Reviewed the 17 entries and distinct expected child, guard and pipe outcomes. Residual maintenance risk, no theorem credit.|
|High · historical inspection, GD37 inspect.c|A manually supplied status and nonempty text could satisfy the cross omission check. Lost launch context cannot be regenerated from the old result.|[Audit and subsequent corroboration](historical.md) preserve the original qualification limits. All GD41 mandatory rows originate in audited raw attempts. The old reconstructed transcript remains interrupted.|

The final independent evidence review against 0a2a23cbf6b34d92b81fa95dfca4602d85d49526 checked all 27 mandatory entries, both original reporter files and the legacy limits. One low-severity reporting correction affected the unit of the saved unsupported count. At tests/fuzz_m3.c 512–520 the wide counter increments once per target. Lines 205–207 of the saved-decision stream identify case-006206.sc with SC0806 for x86_64-linux-gnu, aarch64-linux-gnu and x86_64-windows-msvc. Independent re-review confirmed the corrected row. The historical count of three is preserved. Counting three separate fixture groups would overstate coverage.

## X · Inputs and dependency audit

The [42 decisions](incremental.sha256) begin with the exact 39 GD40 entries. The additions are observations.tsv, status.tsv and stack.cert. A clean isolated build, the touched production and verification inputs, and regeneration of the removed prerequisites all matched. This retains the bindgen.c and token.h triggers. The compiler policy accepted 340 dry-run commands against the historical 333 plus seven new tools. All ten overrides and two implicit rules were rejected. The Fil-C dependency reader reported the following coverage on A.

|Tool|Compilation units|Input checks|Linked object chains|
|---|---:|---:|---:|
|derive|1|1|0|
|check|2|16|0|
|regress|2|5|0|
|observe|1|10|52|
|attempt|2|5|0|
|audit|2|7|1|
|receipts|2|6|0|

The Make fragment names the observer's generated input and patch, checker headers and pins, test harness, included attempt implementation, report.c and the SHA-256 object. The generated include is recreated from unmodified pp.c with zero patch fuzz. verify-proofs and verify-bindgen-route require verify-gd41. The latter depends on verify-gd40 and the new dependency audit. Generated comparisons run after the required inputs. The full historical contract, including the restricted comparison roots, remains in [preflight](preflight.md).

### Separate safety and release campaigns

The [safety reporter](safety.json) recorded 7/7, no omissions, proof duration 197.963 seconds. The [release reporter](validation.json) recorded 9/9 local results, no omissions, proof duration 156.950 seconds and cross 133.100 seconds. Both identify implementation 0a2a23cbf6b34d92b81fa95dfca4602d85d49526 with input digest b8b199d462a6e875cbbd2f117f50c8275840d4763a663acaa1a6fcca5663dddb. After excluding commit, manifest and per-gate durations the release inventory agrees with GD40. Input and source consistency do not establish physical qualification.

|Field|Both reports|
|---|---|
|stable_inputs|true|
|clean_commit|true|
|local_gates_passed|true|
|fully_validated|false|
|full_target_evidence|missing|

For the cross-enabled release command the reporter explicitly said same-source target qualification is pending. Its recipe reported error 1. Make returned 2. The outer guard propagated 2 with no signal, no stop and a complete drain. This supporting attempt's success flag is false. The safety command returned zero. Neither reporter provides a replacement row for the separate 27-gate matrix. No release, physical promotion or external assessment follows.

### Mandatory attempts at the exact revision

[Automatically audited records](gates.tsv) give the 27 unique attempt directories, zero status and complete commands without the private prefix. Each of A, B and C has one successful attempt for each of the nine distinct names. Full transcript, launch, retry reservation, raw child and guard status, timing and seven file hashes per attempt remain restricted. The nine entries of each matrix came from gd41_audit after independent receipt verification and the existing per-gate omission checks. The cross predicate additionally required all 21 PASS lines and the reference, layout and ownership results. Preflight interruptions, helper pilots and both release and safety reporter runs contribute zero entries.

|Gates|A|B|C|
|---|---:|---:|---:|
|safety-test|0|0|0|
|verify-backends|0|0|0|
|verify-coverage|0|0|0|
|verify-cross-targets|0|0|0|
|verify-invariants|0|0|0|
|verify-optimizations|0|0|0|
|verify-proofs|0|0|0|
|verify-semantics|0|0|0|
|verify-vector-targets|0|0|0|

The proof gate ran first in each campaign to make the cold dependencies explicit. A used six jobs, B and C four, each cross gate three. The 300-second deadlines stayed fixed. Zero omissions, unexpected resource-limited outcomes, stops, signals, adopted failures or mandatory retries. All 27 completed with child 0, guard 0 and drain confirmed. Maximum recorded sampling gap 112,170,349 ns. After qualification each build matched the source files, 97 implementation files, original certificate identities, 42 decisions, runtime and GD35 input and resource identities. The independent safety and release reporters both ran against A. A's guarded input and command records are separate from each extracted build.

### Wider ledger

|Criterion|Current reassessment|
|---|---|
|A|Three-literal initialization keeps the earlier host contract and six orders. The wider emitter is outside this result.|
|B|Full private bindgen route open beyond restricted first operands. The lexical prefix and scoped cleanup facts do not imply final consumer validity.|
|C|Four local Class 5 results retained for sc_intern_n, sc_pp_text, the stringification byte loop and sc_pp_push. Their actual common inputs still require proof. Local scalar frames 6/52, universal shared writers 0/52, insertion sites 0/40, global T2 edges 0/2. Class 6, Class 7, universal primitive h and MSC-024 remain open.|
|M1|Open. The single restricted realization leaves other activation heaps unresolved.|
|M2|Open. No complete shared-writer and failure frame.|
|P1|Open. All production transitions have not been mapped. Distinct from P01.|
|P2|Open. The ten upstream MIR callers have no new proof. Distinct from P02.|
|V1|Open. Last use and terminal dispositions for the complete retained-reference graph remain.|
|H1|Physical Linux x86-64 only. Linux AArch64 QEMU and Windows x86-64 Wine are execution evidence. Intel and Apple Silicon macOS are cross-build and encoding evidence. Four physical targets outstanding. SSE2 ran natively and AVX2 and NEON under QEMU, each exit 82.|
|R1|Open. No independent external assessment. Internal specification and standards reviews supply no external signoff.|

### Legacy workflows

|Command|Actual classification|
|---|---|
|make test|Make 2, zero failures and four unsupported groups. The foreign record dumps across four targets are one group and the other three occur in pre-tag.|
|make pre-tag|Make 2, zero failures and three unsupported groups. Mach-O runtime, argv and owned arrays lack the foreign Linux trampoline. No tag created.|
|make fuzz-replay|Make 2 and runner 1. Independent direct runner 1. Both complete separated streams passed the GD37 identity audit with 261 resolutions and 60 exact exclusions at stages 33/24/3.|
|make verify-saved-decisions|Zero exit, 321 decisions, 57 diagnostics, three unsupported target rows for one fixture and zero mismatches.|

The 24 test and 20 pre-tag unsupported lines were compared with GD40 after removing the private root and normalizing generated six-character fixture directories. No diagnostic type or target was collapsed in that comparison. The [fuzz summary](fuzz.tsv) is generated only after matching all 60 case and target identities. All 294 compression rows matched [GD35](../gd35/compression.tsv) byte for byte including lengths and hashes. Commands ran with QEMU_LOG=guest_errors. No host or guest diagnostic was filtered to make an outcome successful. The legacy reporter limits and the seven-gate safety result describe different scopes.

The two [44-row extracted replay plans](workflows.tsv) include fresh generation, decision comparison, staged standalone checking and the three expected original-scope refusals per build. The original demand from GD36, GD37 and GD41 returns 86, with GD41 identifying 05c. All remaining rows succeeded. The two retained restricted layouts passed the GD30 private comparisons. Missing and changed controls both returned 1. The eight local alias and engineering rows passed on complete retry, including verify-gd2 through verify-gd41. The 269 historical decisions split 136 accepted and 133 rejected. Retained 6,723 write records across 55 units, including 27 conditional, 129 unresolved and 6,567 unclassified. Recomputed the GD37 service inventory of 240 direct occurrences against the pinned source. The control graph and indirect effects relevant to the new result are classified in [L](ownership.md#l--reference-introduction-and-retirement). Neither inventory establishes a universal service theorem.

Code generation matched the historical baseline at 183 units × 16 configurations, 2,928 comparisons. The local publication test executed 2,472 launches across 32 forced replacements. All three fixed-object relinks matched digest b2ac166fe6cbe8a8997cfc725c31bde6efdf55f6db6b7b6082b6af7526b9dc7e. These are local executable replacement tests only.

## Y · Source, review and target reproduction

[Three distributions](distributions.sha256) · [Archive identities](packages.sha256) · [Historical identities](history.tsv) · [Restorations](restored.tsv) · [Underlying receipt manifests](receipts.sha256)

A was a clean detached checkout of the committed executable revision. GNU tar extraction of the independently generated second and third archives preserved permissions. All three source streams were identical. The 3,031 source files matched A's tracked list. The 3,166 mode and type entries agreed across the extractions. All three directory identities were distinct. No writable fixture shared a file inode across the source trees. No package used an old build directory to supply a mandatory gate. The initial objects at eb9e6a8 are separate, with no qualifying role.

|Measure|GD40|GD41|
|---|---:|---:|
|Reviewed paths|222|253|
|Identical across three builds|190|215|
|Extended identical|1,152 / 1,389|1,179 / 1,420|
|Differing ELF instances|711|723|
|Raw syntax differences retained|165|165|
|Preprocessed units retained|567|588|
|Review hashes|9,790|9,965|
|Mode entries|10,279|10,463|
|Standalone inputs per subject|165|165|
|Probe output comparisons|21|21|

The [review inventory](review.tsv) retains the 222 earlier paths. The 31 additions are thirteen GD41 inputs, seven executables, seven preprocessed units, one generated production include and three decisions. Each root stages 3,318 files. The [extended comparison](extended.tsv) records the pair mask for each path. Only mask 7 counts as identical across the three. The raw classification retained 141 differing objects and 582 differing executables. All 55 [syntax paths](ast.tsv) differed, keeping all three dumps per path. All three [label comparisons](labels.tsv) give bijections across 11,516 lines with 14,156 occurrences of 11,221 distinct labels in pp. This classification establishes neither general AST equivalence nor executable determinism. The unchanged relinks provide a narrower same-object fact.

The hardware kit was extracted and rebuilt byte for byte. Its 438 payload hashes, 51 hardware hashes, 17 installed component identities and 473 modes passed before and after probing. GD41 adds the revision, proposal, status and observation under one new directory. All seven expected output files matched both GD37 and GD40. Each probe matched on Linux x86-64, QEMU AArch64 and Wine Win64. The inherited GD17 review archives and early GD5 executable remain unavailable. The 28 previously available historical identities plus GD40's four remain checked.

Both review archives were independently extracted with permissions and reconstructed byte for byte. Each restored layout verified 9,965 hashes and the 10,463-entry mode inventory before and after replay. Six fresh writable copies, one per archive and build, ran in A, B, C order. The replay required independent file inodes, reproduced the earlier standalone judgments and all three GD41 artifacts, and rejected all 397 altered proposals and the six separate controls on each copy. The complete source, implementation and incremental inventories were rechecked on those copies. The final direct comparison with the original builds found 253/253 for every build in both archives. The [totals](restored.tsv) retain the historical gd35 comparison mode and all five counts. In the compact stage 46 identical test binaries could share hard links. Mutable replay trees were separate.

These results come from the complete retries, after a primary replay interruption and a compact staging interruption. Their partial outputs remain classified separately in the [storage record](storage.md). Original, rebuilt and restored content was verified before disposal. An interruption during later disposal cannot affect a completed replay or supply a missing one. All four [package identities](packages.sha256) refer to local restricted evidence.
