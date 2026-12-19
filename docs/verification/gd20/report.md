# Did GD20 establish the first universally discharged production primitive family?

**NO.** The first missing connection is a proof that actual pointer writes preserve the shared frontend arena. The local rules establish a conditional theorem for every finite, well-framed allocation and scope history. A successful scope entry pushes a fresh child, links the prior top, increments depth and emits the empty word. A pop restores the parent. A failed arena allocation or overflowing depth ends the prefix before successful publication. The new code also prevents a failed nonempty MIR function-table allocation from publishing a null table with a positive count.

## What changed

The [registry](../../../verification/primitive_registry.tsv) is byte-identical to fc48965e145f8d48f9984103502aed2593e8ea4d. The [domain](gd20.domain) retains every compatible pair and arbitrary scope query. No route was promoted to 10 or 11. Read the [mathematical specification and trust boundary](rules.md), [dependency graph](gd20.tsv), [before and after ledger](ledger.md), [A–T matrix](matrix.tsv), [replay results](result.tsv), [production definitions](functions.tsv), [call graph](graph.tsv), [global comparison](dashboard.tsv), [local graph](local.tsv) and [strict graph](strict.tsv).

The six new local checks address initialization at binding, represented extent, disjoint writes, list and byte history, suffix descent and the function-table guard. They remove no composite caller assumption. The 36 direct edges and 114 reachable pairs include GD-01 and padding. The residual groups are merge, earlier frontend aliases, lowering aliases, recursive caller control and consumer lifetime. No helper-union or helper-assign result was promoted. The 55-unit AST inventory lists 42,840 effect and control candidates at build/gd20/effects.tsv. A conservative slice counts 6,716 candidate writes and ten potential upstream caller names. These are neither exact alias classes nor proof coverage denominators.

The most focused next proof is a frame for sc_parse_block_item in src/front/parse.c. The counter is incremented while formatting a tag name, then two arena allocations and sc_intern intervene before the new head is linked. Prove that the counter and old all_local_tags chain survive those operations and the counter cannot wrap. Then the conditional list-length rule applies at out_tu->decls[--index] in sc_parse. The supplemental review checker verifies the index calculation, including 15 bad operand choices. The source decoders cannot currently derive live byte ranges or ownership from every intervening pointer. This is a production correspondence limitation, not evidence of an observed parser failure. The table guard fixes a separate concrete failure path in sc_lower_to_mir.

## Identity and qualification

All worktrees are under ~/src. The branch verification/msc024-universal-scope-entry lives in memsafec-msc024-universal-scope-entry. The clean detached worktrees memsafec-msc024-gd20-validation, memsafec-msc024-gd20-legacy and memsafec-msc024-gd20-test use the implementation. The local command records are in gd20-records. Each commit below directly follows the previous one.

1. GD18 implementation a7824e87e1e38c431e07fed27d3fd40cfe4ac86e
2. GD18 documentation 132e4f4f843cad8818070fa6696135c71353d8e5
3. GD19 implementation 18f023e3fac5f054bfc88663d0debb4b8022bb27
4. GD19 documentation 8363b2f36855f2eaa1678256116a371ef07ff919
5. GD20 implementation 2539d762ceffa9d5cb52bd2f4a0aeae6199db79d

The documentation follow-up is outside the validated source. No publication, merge, tag, release or external assessment occurred. The language freeze and existing optimization and protection settings remain in effect.

The [command statuses](status.tsv) and [release report](gates.json) distinguish local success from qualification. Fil-C 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb at /opt/fil/bin/filcc compiled strict C23 with -Wall -Wextra -Werror. All 17 component hashes checked. Policy inspected 219 commands, rejected ten overrides and two implicit compiler rules. No unintended compiler use was observed. All nine gates passed with stable clean inputs, no omitted cases and no unexpected resource limits. The 300-second cross timeout was unchanged. Two translations and one register-allocation subject remain unsupported. All 28 invariant IDs and ten partial links remain. The gate report preserves 23 acceptance functions, nine dedicated helpers, 6/9 general coverage, 7/7 exit planning, 12/12 move analysis, seven optimization instances, 83 blocks, 441 instructions, eight drain loops, 14 promoted slots, 15 symbolic LIR sites, 20 machine guard positions and 44 scenarios totaling 16,268 instructions.

|Original criterion|GD20 result|
|---|---|
|M1|Partial. Local arena and storage frame rules strengthened. Production applicability remains open.|
|M2|Partial. Nonempty MIR table failure now stops before publication. All runtime failure continuations remain to be qualified.|
|P1|Partial. No new runtime production theorem.|
|P2|Partial. Scope-entry preconditions remain conditional and no end-to-end lowered service mapping follows.|
|V1|Partial. A focused compiler fault test does not establish per-runtime failure coverage.|
|H1|Blocked. Linux x86-64 ran physically. Linux AArch64 used QEMU and Windows x86-64 used Wine. Both macOS targets were cross-built. Four physical qualifications remain.|
|R1|Pending independent external assessment.|

## Regressions and reproducibility

All four solver outputs matched GD19 byte for byte. The 921 set has 3,813 block entries and 77,182 statement boundaries. The 919 and 920 collections and the 512 independent programs retain their historical classifications, including 298 accepts and 214 required rejections. Dense comparison covered 4,096 graphs and 131,072 endpoints. All 269 borrowing decisions and 2,928 code-generation comparisons matched. The diagnostic campaign retained 240 conflicts, 222 accepts, 114 conservative rejections and zero missed required conflicts. GD16 allocation observations matched. GD18 retained 31 → 30 of 45. GD19 retained 34 → 33 of 50 twice and 37 → 36 of 55. Each has two reads and one returned alias on all five configurations. The fixture output remains 199299399. Same-box replacement returns 2 with capture, store, then destruction of the captured value. The concurrent launch check exercised 2,472 launches during 32 forced relinks. Three fixed-object relinks were identical.

The first legacy run omitted the archived M6c support directory. The complete rerun restored the original objects and gave zero failures with four unsupported groups. Pre-tag gave zero failures and three unsupported groups. Foreign record dumps affect test. Mach-O runtime, arguments and owned arrays affect both. Fuzz replay resolved 261 rows and failed on the 60 historical exclusions. Saved decisions matched 321/321 with 33 SC0024, 24 SC0226 and three SC0806. All 294 compression rows matched the parent file. The archives were staged during legacy testing. Final logs in gd20-records are test-complete.log, pretag.log, fuzz.log, saved.log and compression.tsv. Development retries included a fault harness that assumed a native signal for Fil-C abort, starting preprocessing before the lifecycle fixture existed and a diagnostic generator refusing a preexisting corpus. All were rerun using the correct inputs or observation point.

Three source distributions matched exactly. Both permission-preserving rebuilds passed. The [comparison table](reproduction.tsv) records 561 identical and 177 differing paths out of 738, including 490/664 identical in the historical subset. All 531 raw differing instances remain in the three trees. Host nondeterminism remains open. All 224 preprocessing comparisons, 16 validator subjects, 255 expanded inputs, 44 target programs, nine LIR snapshots, two native lifecycle images, 100 supplemental objects and 100 supplemental binaries matched.

The 443-byte GD20 certificate has SHA-256 c9e4720d451899308ae397ad3b1c46db1a4bb7a276c82b06b214f2b549d90d3b. Replay rejected 886 truncations and complements plus 56 deleted edges, cycles and false promotion attempts. The original 197-byte GD19 proof remains 7ac49690e93005141939b78b7f8d98e2e775447e13e74babf9a5068330ed6970. On revised lower.i the regenerated digest is ae83f41354490d0b5915885ab5184b3640fa8c4c8f10b2dd4465633fe4840be6. Both replay with 425 refusals and 63 walk-operand checks.

Both [review archives](archives.tsv) reconstructed byte for byte. Each passed modes, payload checksums, 3,109 detached checks, source replay, conditional proof replay and 72 successful plus 12 expected unsupported sealed outcomes. The extracted hardware package passed 161 payload, 51 hardware and 17 runtime hashes. All four GD19 artifact digests and both previously extracted review checksum manifests were rechecked. GD17 review tarballs and the early GD5 executable remain unavailable. See [replay instructions](replay.md).
