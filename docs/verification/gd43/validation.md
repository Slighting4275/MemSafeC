# V–W · Exact revision and evidence boundaries

**Initial engineering record, before storage recovery.** The counts and unavailable packages below describe the original cutoff. The [supplemental qualification](qualification/report.md) records the later campaign, [packages](qualification/packages.sha256) and [replay](qualification/reproduction.md). Read both [storage decisions](qualification/storage.md) before a fresh run.

## Identity and reproducibility inputs

|Object|Identity or assessment|
|---|---|
|GD41 base|42058d7b25a47abf05098d12dc7f0ee4916a17d4|
|GD42 implementation|0f32304ed5cd7a5d50ab06d7a7c7b5083268b957|
|GD42 evidence and required development base|f3387b7303835eb7bfa0c10560dd6d0f335b794a|
|GD43 implementation, all corrections before commit|fc65944f94096c374bd1024355610f97a14a6432|
|GD43 implementation patch, git diff --binary base implementation|a928904796504e4406be8951df2484aca64a37094cebfd73fa952b5d3dbb8229|
|GD43 source distribution, each of three|4cbac9fc15d3872b80a47060f1e3d2e73177fc35c8941be1d267e2b5545fb959|
|GD43 primary, compact and hardware packages|Unavailable. No archive identity or reconstruction claim.|

Each listed Git object directly follows the preceding object. Verified locally by parent queries, executable diff and the project development-base check. The GD42 documentation child has no executable differences. Later README and CHANGELOG changes at 9c466c6af68731b460996412e0df9001f503565f did not change the required base. The GD42 binary diffs reproduced 59aabdeead879a8a035fcb295966886c6a296f6992f90fd015986a79a79dca04 and 7bd409395a3c024e2466480084694c155a95ebf3ee2f99c5737f1af574c13e12. All four [historical package digests](../gd42/packages.sha256) matched their actual files without re-extraction. The [23 GD43 implementation paths](implementation.sha256) exclude production source. The evidence commit and its own binary-diff digest are identified externally to avoid self-reference.

The requested model and reasoning settings were gpt-6.3-astra and xhigh. The local Codex configuration exposed those exact settings. The session identifies Codex based on GPT-6. Neither the underlying serving model nor the effective effort was independently attested.

The installed Matt Pocock plugin metadata said 1.3.2. The verified installation is under ~/.codex/plugins/cache/mattpocock/mattpocock-skills/1.3.2/skills. The [five SHA-256 identities and relative paths](../gd42/skills.sha256) matched GD41 and GD42. See [applications](retro.md). No installation or external lookup. The approved /opt/fil/bin/filcc identified Fil-C 0.687 at 36f07a2f8f8141b3488d7ca20a680fd629886eeb with assertions on Linux x86-64. All [17 driver and component SHA-256 identities](../gd35/runtime.sha256) matched before implementation and before focused validation. Retained -std=c23 -O2 -g -fdebug-compilation-dir=. -Wall -Wextra -Werror and the pre-existing project restrictions.

## V · Commands and attribution

The [policy](../../../verification/filc_policy.c) checked 348 dry-run commands, up from 344 by the four GD43 programs. All ten overrides and two implicit-rule attempts were rejected. The [incremental comparison](incremental.sha256) reproduced all 45 GD42 hashes and added the observed events, reader decision and proposed proof. Three complete successful runs used a clean trial, touched production and verification inputs, then removed generated prerequisites from the active paths. The latter two had to reproduce all 48 decisions. Guard stop count zero for this trial. The [explicit dependencies](../../../verification/gd43.mk) include generated observer source, patch, transcript, pinned source manifest, service decisions, historical helpers and reader headers. The dependency audit checked 1/18/5/10 direct inputs for writer, reader, regression and observer respectively, with 52 linked chains in the observer. The reporter, inspector, receipts and auditor consume the common GD43 marker prerequisite.

The clean support invocation for A used policy, focused and interner targets. Keep the original focus order and separate support receipts. Use R for the 40-hex implementation above. Environment includes QEMU_LOG=guest_errors, LANG and LC_ALL C.UTF-8, reserve 66, private TMPDIR and the established pacing. See [guarded commands](preflight.md). The support commands have their historical external limit designation. They do not use the nine numbered gate slots.

~~~sh
make verify-filc-policy
make -j6 TRANSLATION_REV="$R" verify-gd35 verify-gd35-replay verify-gd36 verify-gd36-stage verify-gd37 verify-gd37-seed verify-gd38 verify-gd39 verify-gd40 verify-gd41 verify-gd42 verify-gd43 verify-universal-scope-entry
make verify-interner-invariant
make verify-interner-history
~~~

|Support command and unique attempt|Child / guard|Result|
|---|---|---|
|A-policy-sC72mw|0 / 0|348 dry-run commands and all 12 controls|
|A-focused-hTzk4n|0 / 0|308.305 s, 48 decisions match, 3,077 samples|
|A-interner-fwxvX6|0 / 0|Invariant replay|
|A-history-l1GUsZ|0 / 0|History replay|
|B-focused-Bf9NQ2|0 / 0|303.953 s, 48 decisions match, 3,034 samples|
|C-focused-n7myNB|0 / 0|306.452 s, 48 decisions match, 3,059 samples|

Each first attempt completed under the historical support plan. No timeout, signal, adopted descendant or retry in these six invocations. The two extracted subjects ran the same focused command as A, sequentially. All six GD43 markers matched exactly across them. Do not infer the runtime of a prebuilt numbered gate from a clean support build.

Compare the [exact proof input](pending.cert), [reader output](status.tsv), [altered case transcript excerpts](controls.txt), [full finite events](../../../verification/gd43/expected.tsv) and [unrestricted refusal](original.stderr). The old GD42 refusal at 425 and the new one are separate. The new decision reports the missing fact mask 1276 and exits 86 with empty stdout. The 212-line proposal was reproduced without changing the source. The direct and inductive demands, origin query, restricted application and renamed proof succeeded. The 101 semantic alterations and eight diagnostic cases require exact stderr and status. The observer independently matched 1,387 lines across the eleven runs. No observer data enters the proof reader.

The historical focused chain includes the eight GD35 proof identities, 15+14 exact rejections and two renamings. The GD36 standalone test recorded 165 inputs, the missing AST rejection, 75 and 86, intact hashes and modes. The focused chain also checked the 16 GD38, 18 GD39, 79 GD40, 397 GD41 and 367 GD42 alterations, including the separate earlier diagnostics, before GD43. The expected diagnostic examples in stderr are part of those suites. The separate interner checks retain GD22's conditional 42 direct, 137 pairs, seven open and zero universal, with 648 history refusals and 24 indexed-storage refusals.

The [support receipt manifest digests](receipts.sha256) identify private records verified by the existing recorder and repeated checksum comparison. Each contains launch, start, result, guard log, pressure, stdout and stderr. The reservation links preserve attempt numbers. Every launch bound the exact source and working directory. The hashes identify those records, with no inference about missing gates.

### Campaign decisions

|Command|A|B|C|
|---|---|---|---|
|verify-invariants|Blocked|Blocked|Blocked|
|verify-semantics|Blocked|Blocked|Blocked|
|verify-proofs|Blocked|Blocked|Blocked|
|verify-backends|Blocked|Blocked|Blocked|
|verify-optimizations|Blocked|Blocked|Blocked|
|verify-coverage|Blocked|Blocked|Blocked|
|safety-test|Blocked|Blocked|Blocked|
|verify-cross-targets|Blocked|Blocked|Blocked|
|verify-vector-targets|Blocked|Blocked|Blocked|

0/9 per layout, **0/27 attempted**, 27 outstanding. No gate launched, timed out, retried or credited. No audited final mandatory receipts. A support transcript cannot substitute for an independent 300-second gate. Separate safety-validation 0/7 and VERIFY_CROSS=1 make -j6 release-validation 0/9 attempted. No new reporter values, reporter exit or Make status. No prepare-hardware-probes. Four physical qualifications and external assessment remain outstanding. No release readiness.

These [previous outcomes](../gd42/validation.md) remain required comparison subjects. No GD43 result is inferred for the following workflows.

|Deferred workflow|Historical comparison|
|---|---|
|Release|stable_inputs, clean_commit and local_gates_passed true, fully_validated false, full_target_evidence missing. Reporter 1 and Make 2 only after all nine local passes and confirmation of the sole missing physical evidence reason.|
|test|Make 2, zero failures, four unsupported groups, including foreign record dumps.|
|pre-tag|Make 2, zero failures, three unsupported Mach-O runtime, argv and owned-array groups.|
|fuzz-replay|Make 2, runner 1, [261 resolutions and 60 exact exclusions](../gd42/fuzz.tsv).|
|verify-saved-decisions|321 decisions, 57 diagnostics, zero mismatches. SC0806 case-006206.sc unsupported on x86_64-linux-gnu, aarch64-linux-gnu and x86_64-windows-msvc.|
|Other denominators|269 decisions with 136 accepted and 133 rejected, 2,928 generation comparisons, 6,723 private writes, 1,433 historical solver subjects and four exports, 294 compression comparisons, 2,472 launches across 32 replacements and three fixed-object relinks.|

Retain the [historical inventory](../gd42/history.tsv), inaccessible GD17 reviews, unavailable GD5 executable, GD31 judgments Good31, Escape31, NoWrite31 and Stale31 and all previous demand scopes. Keep 73, 74, 75, 76, 77, 81, 82, 83 and 86 distinct. No assertion of fresh execution of every legacy diagnostic. Preserve the GD35 follow-ups concerning the outer destination, 462 operands and 508 spelling, the 17 rejected orderings, six forced and native orders, distinct widget events and partial start failure.

## W · Source and reconstruction

A was a clean detached checkout. Three separate dist invocations used the default and two fresh build directories. The streams compared byte for byte. B and C came from separate extractions of the second and third streams with tar -xzpf and a single stripped component. Before focused validation, 3,136 hashes matched across all layouts and the A tracked list equalled the B file set. A had mode 0640 on tracked files. Extracted files had 0644, nested directories 0755, subject roots 0750 under a private 0700 parent. The extracted inventory includes 3,275 type and mode entries. Distinct root inodes, no multiply linked source files, separate writable inputs and build outputs. The clean source file digest list hashes to 9785e30f724203cfd87071a146614defe3da8dd844f1a711b7fd25f93bd6c0ac.

Archive preparation depends on unavailable complete gate subjects and the blocked storage campaign. No GD43 review reconstruction, primary/compact full replay, hardware comparison, syntax comparison, ELF determinism or preprocessor-label claim. Preserve the GD42 floor of 279 reviewed paths per build and 165 standalone inputs per subject. Preserve the 10,159 hashes and 10,666 mode rows per historical review, 239/279 identical reviewed paths, 1,196/1,446 identical extended paths, 750 differing ELF instances, 165 raw differing dumps, three label bijections and 21/21 hardware comparisons. Future restored replay must add the new tracked proof dependencies, executables, generated observer include, preprocessed units and decisions, check all modes, and recheck each subject against its own original.

The [30 additional required paths](review-additions.list) extend the old manifests without assigning success flags. Compared both old inventories to their GD42 retained lists. Their unions contain **309 review and 1,476 extended paths** before any further dependencies discovered during staging. These are planned lower bounds only. Include the old service table, changed qualification files, all 15 new tracked inputs, four binaries, four preprocessed units, patched include and the three decisions. The 165-input GD36 test is a separate historical standalone scope. The new checker additionally requires the complete GD42 restricted replay and GD37 services subprocess in its working layout. Keep their own transitive inputs, the new certificate, the GD37 manifest and the production files it names. An existing source tree on the host must never silently supply a restored input.

All three focused subjects matched the source-hash and permission inventories again after execution. The proposed proof, renamed proof, both resulting decisions, generated observer source and observed events agreed. A and C additionally have separate 86 transcripts. C also rederived the candidate in a fresh capture outside its build. The [focused binary identities](focused-binaries.sha256) retain the actual four GD43 ELF subjects from each build. The proposal generator matched across all three. The regression executable matched only between B and C. All three checkers differed and all three observers differed. No executable determinism claim.
