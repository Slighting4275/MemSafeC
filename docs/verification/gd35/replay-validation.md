# Pre-GD36 validation and reproduction

This record applies only to `5205c5a8e6f7eac7847f7b138fe93032c5b9051b`. See [review and mathematical scope](replay-review.md) and [machine results](corrective/results.json). All work remained local.

## Environment

Only /opt/fil/bin/filcc, Fil-C 0.687 revision `36f07a2f8f8141b3488d7ca20a680fd629886eeb`, was used for new executable logic. Strict C23 used `-std=c23 -Wall -Wextra -Werror` with the existing build options. The [17 installed components](runtime.sha256) matched. The [policy audit](corrective/policy.txt) retained 304 commands, 10 rejected overrides and two rejected implicit rules. The new translation units live.c and services.c join the existing replay link command. There is no extra dry-run target. The reporting code, timeout and native backend were unchanged.

The installed Matt Pocock package and plugin manifest both identify version 1.3.2. The two installed files were checked separately under `~/.codex/plugins/cache/mattpocock/mattpocock-skills/1.3.2/skills/engineering/`.

| Skill file | SHA-256 |
|---|---|
| diagnosing-bugs/SKILL.md | `849198df88cdb65fd0d97236604c1fca7ff2f22d2f705f9724a800d0266b118d` |
| code-review/SKILL.md | `a3f74e069e9f8fc81fd11471dd16f4002f81bd7abb84c4879a4461b5f17bba81` |

Local session settings reported `gpt-6.3-astra` and `high` for both work periods. These are configuration records only. Extra High and underlying model identity were not independently established.

## F. Executions and interpretation

The uncommitted baseline reconstructed on the merge included the seven earlier fixes. The development worktree integrated the corrections. A, T, L and X were separate clean detached worktrees of the implementation. B and C were separate source extractions. The first seven A commands through probe preparation and the two Wine preparations completed before interruption. The inherited processes disappeared without recording a final status for A safety, B and C proofs, X focused targets, T test and L pre-tag. Their [partial records](corrective/interrupted.sha256) are excluded from the counts. Recovery reran those incomplete commands against their existing build directories and continued the remaining plans with separate logs. No elapsed-time or process-disappearance inference counts as a pass.

| Command | Reconstructed follow-up | Development | Exact A |
|---|---|---|---|
| make -j6 verify-gd35 | 0 | 0, final retry 0 | 0 |
| make -j6 verify-proofs | 0 | 2, final retry 0 | 0 |
| make verify-filc-policy | 0 | 0 | 0 |
| make -j6 verify-universal-scope-entry | 0 | 0 | 0 |
| make verify-interner-invariant | 0 | 0 | 0 |
| make verify-interner-history | 0 | 0 | 0 |
| make safety-validation | 2 without Git metadata, retry 0 with Git and 7/7 | 7 individual passes, Make 2, unstable snapshot | 0, clean and stable, 7/7 |
| make -j6 verify-gd35-replay | absent | final retry 0 | 0 |
| make -j6 prepare-hardware-probes | outside baseline | outside development | 0 |

The reconstructed baseline had uncommitted changes even with Git metadata. Its successful safety retry records stable inputs and clean_commit false. The development safety run crossed a commit boundary. It records the merge as base and stable_inputs false. Its seven printed passes cannot qualify an exact revision. Use the [clean safety record](corrective/safety.json) separately from the [release report](corrective/validation.json).

### Incremental build diagnosis

The [saved development logs and dry runs](corrective/sequencing.sha256) distinguish a mixed build from a missing prerequisite. Local times on December 20 were as follows.

| PST | Event |
|---|---|
| 21:57:53 | Long development proof invocation starts |
| 21:58:31 | New service-source regression written |
| 21:58:36 | Direct negative reproducer reports unexpected acceptance |
| 21:58:58 | New regression executable installed |
| 21:58:59 | Matching live.c role check written |
| 21:59:17 | Separate build with the checker rebuilt passes the controls |
| 21:59:47 | Earlier proof invocation ends with Make 2 at the regression |

The failing log shows a regression compile and no replay relink. An empty input could supply a service edge in that older interpreter. Changing the source of the edge to owner 2 passed with 0 where the new assertion required 84 at row 225. The separate build kept the regression and rebuilt replay. The final unchanged-tree retries and independent builds agree.

[gd35.mk](../../../verification/gd35.mk) makes live.c a prerequisite of replay and regression.c a prerequisite of the harness. The integrated recipe waits for both and the other tools and creates its inputs before running the harness. The harness binary alone is a compilation target. It does not prepare its sibling executables. The two relevant prerequisites are present. Make does not freeze the source tree or revisit every decision after an edit.

**The complete transitive dependency graph has gaps.** Fil-C `-MM` includes src/tools/bindgen.c in the observer and src/front/token.h in descriptors. In a populated tree these probes show the difference.

~~~sh
make -n -W verification/gd35/live.c build/tests/gd35_replay
make -n -W verification/gd35/regression.c build/tests/gd35_regression
make -n -W src/tools/bindgen.c build/tests/gd35_observe build/tests/gd35_control build/tests/gd35_orders
make -n -W src/front/token.h build/tests/gd35_descriptors
~~~

The first two schedule the respective relinks. The latter two report all named tools up to date. This is a separate incremental reliability limitation. Neither indirect file changed during the failing edit. Use fresh roots after changing included production inputs and keep them stable while qualifying. No build rule was modified after the implementation commit.

### Exact gates

Run `VERIFY_CROSS=1 make -j6 release-validation` in A. In each extracted root use the sequence below with a private prefix and the unmodified source tree. The separate [gate matrix](corrective/gates.tsv) records every exit. The extracted runs use direct Make commands because the distributions lack a Git checkout.

~~~sh
export WINEPREFIX="$PWD/build/wine-isolated"
rev=5205c5a8e6f7eac7847f7b138fe93032c5b9051b
make prepare-legacy-wine
make -j2 TRANSLATION_REV=$rev verify-proofs
make -j2 verify-invariants
make -j2 verify-semantics
make -j2 verify-backends
make -j2 verify-optimizations
make -j2 verify-coverage
make -j2 safety-test
make -j2 verify-vector-targets
timeout 300 make -j3 TRANSLATION_REV=$rev verify-cross-targets
make -j2 TRANSLATION_REV=$rev prepare-hardware-probes
build/tests/gd35_replay build/gd35/fold.cert
build/tests/gd34_replay build/gd35/word.cert
build/tests/gd35_replay --live pair build/gd35/pair.live
build/tests/gd35_replay --live min build/gd35/min.live
make verify-filc-policy
~~~

All **27 of 27** local gate executions succeeded with zero omissions and zero unexpected resource-limited outcomes. The independent safety plan passed **7/7**. Both reports identify the same stable, clean candidate and input manifest. Release proofs took 108.114 seconds. The 300-second cross-target bound remained intact. A took 134.445 seconds, B about 159 and C about 157. The extracted times use the interval between creation of successive log files, rounded to seconds. The [B](corrective/B.omissions) and [C](corrective/C.omissions) checks applied the original report.c omission predicates offline to the merged transcripts and actual recorded statuses. They do not constitute extra gate executions. The proof logs' three token vector, two source manager and one string interner allocation-stop messages per root come from the GD26 and GD21 fault controls.

The [reporter](../../../verification/report.c#L945) recorded local_gates_passed true, fully_validated false and full_target_evidence missing. Release mode always prints the same-source qualification notice and returns EXIT_FAILURE. Neither the unstable-candidate nor the failed-gate diagnostic appeared. The executable returned 1 and Make returned **2**. There is no branch accepting physical results. The local [reporter logs](corrective/reporter.sha256) and [validation contract](../../SAFETY_VALIDATION.md) retain that distinction.

### Historical comparisons and legacy suites

| Command or check | Result and scope |
|---|---|
| GD2 through GD35, bindgen targets, verify-historical-decisions | Exit 0. 269 decisions, 136 accepted and 133 rejected against the retained GD34 executable. |
| verify-gd28-wide and two alias sets | Wide and first set 0. Second set stopped at missing c_a64.o with Make 2. Staged retained legacy inputs in X, checked all eight inert object digests, then the unchanged second command returned 0. |
| make codegen-identity IDENTITY_BASELINE=build/gd34-parent | Exit 0. 183 units across 16 configurations, all 2,928 comparisons equal. |
| Local concurrent relink check | Exit 0. 2,472 successful launches across 32 forced replacements. Three separate fixed-object relinks all gave `3c4aebad308822ad633f466bba8d6cb90087463541e885a106269bed11c8afe5`. |
| Solver exports | Exit 0, all 1,433 subject hashes checked. Four exports and four diagnostic files matched [the historical pins](solver.sha256). |
| GD30 private comparison | Two independent roots exited 0. Missing and changed controls each exited 1. The 55 units retain 6,723 rows, 27 conditional, 129 unresolved and 6,567 unclassified. No additions, removals or remappings. |
| make test | Make 2. Zero ordinary failures, four unsupported groups. Includes the three pre-tag groups plus foreign record dumps for four targets. All [294 compression rows](compression.tsv) matched byte for byte. |
| make pre-tag | Make 2. Zero failures, three unsupported Mach-O groups for runtime, argv and owned arrays. |
| make fuzz-replay | Make 2, separate replay runner 1. 87/107 per target. [261 resolutions and 60 exclusions](corrective/fuzz.tsv) matched the sorted case and target declaration, 33/24/3 at stages 0/1/2. Separate streams avoid interleaving. |
| make verify-saved-decisions | Exit 0. 321 rows, 57 diagnostics, three unsupported, zero mismatches. |

These workflows have their own denominators. The [execution ledger](corrective/workflows.tsv) includes command arguments, retry exits and classification. The [log manifest](corrective/logs.sha256), [inventory identities](corrective/inventory.sha256) and [local helper identities](corrective/helpers.sha256) refer to the restricted qualification directory. Raw solver inputs, private write inventories and personal paths remain local.

## G. Reproducibility

The [three distributions](corrective/sources.sha256) from `make dist` in A, T and L compare byte for byte. The source archive name begins with safec23 and includes the complete implementation revision. Each extraction used `tar -xzpf` in an empty private directory. Before and after qualification B and C matched the 2,711 source file hashes and 2,831 mode entries including the root. No regular source input outside build had multiple links. The historical totals remain 2,648 files and 2,767 mode entries. The corrective distribution uses the later merge, which includes GD35 documentation.

| [Current package](corrective/packages.sha256) | SHA-256 |
|---|---|
| Source | `7fd67480169fc57d59884ac261c08137cf1f6c81164703d22f4e12040ef44f2c` |
| Primary review | `68f487ac6d87f43483aec4a1f93b8c1a398dd862f444bcc8cecf64793bce2c7b` |
| Compact review | `b07a1ce8677b340502fba117620d89ac0e3c66aacfcadc83fc293aa57ff49725` |
| Hardware kit | `826a31b1bb954a428dd3097b3da0cb1c7bae724c85b2f195af305b2418131454` |

Use a separate empty directory for each archive. For either review run the following, substituting the archive location. Run the final command from review35. A writable parent with no existing run directories is required.

~~~sh
tar -xzpf "$archive"
tar --format=gnu --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner --use-compress-program='gzip -n -1' -cf rebuilt.tar.gz review35
cmp "$archive" rebuilt.tar.gz
cd review35
make -rR -j3 --output-sync=target -f replay.mk all
~~~

Both reviews reconstructed byte for byte. Both checked 8,453 hashes and 8,858 mode entries before and after replay, including three native root replays and 18 ordered executions per archive. Only identical files in build/tests share inodes in the compact archive, 14 linked paths. Each invocation splits links by copying each root independently. The three roots verify the implementation and preserved production inputs, reproduce both word streams and diagnostics, derive and check the fold, compare resources, exercise the permanent controls and replay the live fixtures. Compare [the eight identities](corrective/certificates.sha256) from each build root using sha256sum. Native pair and ABC share bytes. The original uncommitted extension, reconstructed baseline and corrected builds retain all eight identities. The original historical word is still separate.

For the hardware kit substitute probes for review35 in the tar reconstruction. Run `sha256sum -c payload.sha256 hardware.sha256 runtime.sha256` in probes and compare `find . -printf '%m %p\n' | LC_ALL=C sort` to MODES. Reconstruction matched. The 414 payload entries, 51 hardware entries, 17 installed components and 443 mode entries passed before and after 21 local comparisons of historical images, seven each on Linux x86-64, QEMU AArch64 and Windows x86-64 under Wine. The current core, layout, alignment and ABI files came from A. Older kit material remains historical. Linux x86-64 is the physical local host. Linux AArch64 is emulated, Windows x86-64 uses Wine and both Intel and Apple Silicon macOS are cross-builds. All four non-host physical qualifications and independent external assessment are outstanding.

### Historical controls

All four [original GD35 identities](packages.sha256) matched. The primary and compact reviews and hardware kit reconstructed exactly. Both reviews replayed, including the 18 ordered executions apiece. The [696 earlier ELF instances](raw.sha256) and [165 earlier syntax dumps](ast.sha256) checked against their original hashes. Earlier [GD33 and GD34 comparisons](validation.md) remain historical. GD17 review archives and the early GD5 executable remain unavailable. No source reproducibility or fixed-object relink comparison proves deterministic host builds.

### Corrective host differences

A comparison mask uses 1 for AB, 2 for BC and 4 for CA. The old path sets are evaluated again on the corrective builds to preserve the original denominators. The expanded inventory adds eight source inputs, two preprocessed translation units and 13 generated files. The syntax comparison remains separate.

| Path set | Paths | AB equal | BC equal | CA equal | Equal across all three |
|---|---:|---:|---:|---:|---:|
| [Original review scope](corrective/old-review.tsv) | 103 | 85 | 86 | 85 | 85 |
| [Corrective review](corrective/review.tsv) | 125 | 107 | 108 | 107 | 107 |
| [Original extended scope](corrective/reference.tsv) | 1,263 | 1,048 | 1,052 | 1,048 | 1,034 |
| [Expanded scope](corrective/extended.tsv) | 1,286 | 1,071 | 1,075 | 1,071 | 1,057 |
| [Syntax dumps](corrective/ast.tsv) | 55 | 0 | 0 | 0 | 0 |

All 125 selected paths from each completed root matched their own archived copies in both reviews. The 229 differing extended paths account for [687 ELF instances](corrective/raw.sha256), 144 objects and 543 executables. The [review subset](corrective/review-raw.sha256) contributes 51 overlapping executables and three preprocessor dumps. [All 165 syntax instances](corrective/ast.sha256) are retained. These counts include all three copies whenever a path differs.

The historical label checker returned 4 on A. Its literal 0x55 address prefix excluded A's 0x56 labels. It passed B and C. A separate local Fil-C copy allowed both prefixes and retained the digit width, non-label text and two-way identity checks. Against the [retained GD33 dump](corrective/dump.sha256) each current pp.ast gave [11,516 lines, 14,156 occurrences and 11,221 distinct labels](corrective/labels.tsv) in bijection. This observation explains only those text comparisons. It does not explain other dumps or ELF differences. No normalizing change entered the product or qualification.
