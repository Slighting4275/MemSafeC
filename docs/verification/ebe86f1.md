# MSC-024 production borrow refinement assessment

The clean candidate on verification/msc024-borrow-refinement in ~/src/memsafec-msc024-borrow-refinement is ebe86f188d6e3db7af1a48b08328d28d54fd2f4b. Git confirms its base 9b5a394eabe69cfdc43ac6563138d85619feb20c is the documentation-only direct child of adf85801b4c8825707331ebe936fe35dbbe9329b. The follow-up containing this record changes only documentation. Measurements apply to the implementation. See [gate record](ebe86f1.json), [mathematical argument and dependencies](../BORROW_REFINEMENT.md) and [previous assessment](adf8580.md).

**MSC-024 remains partial.** The solver now exposes its actual state boundaries. Its source rule establishes the sweep under monotone silent transfer and representation assumptions. The 13 new conditional source results include the return mask exporter, conflict operations and diagnostic selection. The full MIR switch, caller and region summary construction still require general refinement. The conditional least solution concerns the stated projected equations. General path precision, all dynamic alias witnesses, full compiler correctness and executable proof remain open.

## Evidence and production inventory

The [inventory](borrow-function-inventory.tsv) retains the [1,298 path/name pairs](authority-function-inventory.tsv) and the [1,294 baseline](semantic-function-inventory.tsv). The added definition is sc_solve_borrow_states. The 57 historical region definitions and the exporter remain separate. Classifications overlap and have separate meanings.

| Classification | Previous | Current |
|---|---:|---:|
| Definitions | 1298 | 1299 |
| Explicit token patterns | 196 | 201 |
| Structural correspondence | 20 | 33 |
| Restricted transfer | 22 | 34 |
| Conditional whole-source | 7 | 20 |
| Bounded production execution | 25 | 34 |
| Complete executable proofs | 0 | 0 |
| Outstanding assumptions | 1298 | 1299 |

The source checker rejected 11 semantic mutations across the new rules. The solver comparison matched 49,152 production boundary projections and 196,608 single-coordinate backward queries on the retained 4,096 CFGs. There were 3,368 concrete rejections and zero additional conservative rejections in this fragment. A cyclic production graph checks joined parents, ancestor closure, arena invalidation and a stable repeated sweep. The direct model and symbolic induction obligations have different scopes.

A constructed MIR reissue reproduced a stale arena diagnostic in replay/before.log. A fresh ordinary conflict now resets the marker. The expected SC0403 followed by SC0401 passes twice with stable output. This affects provenance. No checked-source reachability claim is made for that construction. The baseline and all three builds agree on full output and status for the 19 authority fixtures, seven accepted and twelve rejected. This preserves the eight corrected conflicts and case 15 disjoint acceptance. Production may conservatively reject across joins and coarse projections. Diagnostic location, wording and order have finite evidence only.

Original evidence remains in force, including the 23 acceptance-path checks, nine native helpers, historical 6/9, exit 7/7 and move 12/12. Proof logs retain 256 markings, 24,576 transfers, 256 alias writes, 16 loop cases, 18 captures, 2,048 substitution pairs, 256 summary graphs, 512 return relations, 2,048 indirect loads, 8,192 snapshot cases, 32 frontend routes, 64 LIR control and 64 destructor observations. Arena results retain seven passes, 83 blocks, 441 instructions, 20 linked guards, 44 scenarios and 16,268 steps. Independent allocation validation retains three accepted subjects, one unsupported and two rejected mutations.

Implementation added verification/borrow_decisions.h, verification/borrow_solver_rules.h and verification/borrow_transfer_rules.h. Modified Makefile, src/check/borrowck.c and verification/{borrow_projection_rules.h,check_validator_input.c,function_inventory.c,lifetime_cfg.h,ownership_source_rules.h,ownership_test.c,report.c}. The follow-up adds docs/BORROW_REFINEMENT.md, docs/verification/{ebe86f1.md,ebe86f1.json,borrow-function-inventory.tsv} and links from README.md and docs/{INDEPENDENT_REVIEW,LOAN_AUTHORITY,SAFETY_INVARIANTS,TRUSTED_COMPUTING_BASE,VERIFICATION_STATUS}.md.

## Invariant review

The [original requirements and regression links](../SAFETY_INVARIANTS.md) control each row. Retained means unchanged evidence classification. No partial row meets its complete original requirement. The previous mathematical and implementation dependencies continue, including independent review and same-commit physical evidence where applicable.

| ID | Decision | Relevance and remaining boundary |
|---|---|---|
| MSC-001 | Retained | Place comparison requires valid extents and live storage. |
| MSC-002 | Retained | Conflict fold covers moves given complete event and epoch maps. |
| MSC-003 | Retained | Singleton issue and copy require correct ownership and mode checks. |
| MSC-004 | Retained | Ancestor conflicts have conditional source results. General alias coverage remains assumed. |
| MSC-005 | Retained | Solver and transposed demand agree in the direct domain. General demand coverage remains open. |
| MSC-006 | Retained | Shared origins require physical view correspondence. |
| MSC-007 | Retained | Dereference checks still require nonnull typed storage. |
| MSC-008 | Retained | Return masks refined given solved summaries. Indirect effects remain conditional. |
| MSC-009 | Retained | Bottom loan rows cannot establish initialized leaves. |
| MSC-010 | Retained | Drop flags still require destructor and flag contracts. |
| MSC-011 | Retained | Exit order and saved returns unchanged. |
| MSC-012 | Retained | Ancestor binder search refined. Reset epochs require region simulation. |
| MSC-013 | Retained | Empty views retain lifetime obligations, elements remain coarse. |
| MSC-014 | Retained | Checked arithmetic and traps unchanged. |
| MSC-015 | Partial | Prefix tests require general layout and alignment proofs. |
| MSC-016 | Retained | Common prefix proved on represented paths. Physical completeness assumed. |
| MSC-017 | Partial | Interior mutation needs general qualifier and synchronization refinement. |
| MSC-018 | Retained | Tag validity and switch discrimination unchanged. |
| MSC-019 | Partial | No general structural Send/Sync or thread service proof. |
| MSC-020 | Partial | Happens-before and primitive correspondence remain open. |
| MSC-021 | Partial | Demand does not prove lock confinement or release. |
| MSC-022 | Retained | Checked-only admission unchanged. |
| MSC-023 | Partial | Summary projection requires library, extent and service contracts. |
| MSC-024 | Partial | Solver control refined. Full block and summary semantics, aliasing, lifetime, destruction, failure paths and frontend composition remain. |
| MSC-025 | Partial | Optimization preservation remains instance-specific. |
| MSC-026 | Partial | General instruction, encoding and loader simulation remain. |
| MSC-027 | Partial | Calling conventions need general correspondence and same-commit physical execution. |
| MSC-028 | Retained | Argument activation and result order require actual source scheduling. |

## Raw reproducibility

A is the isolated worktree. B and C are permission-preserving clean extractions of the two source packages. Counts refer to entire files. The last column intersects matching paths across builds. Each tree and the comparison lists remain in the local review archive.

| Subject | A/B | A/C | B/C | All |
|---|---:|---:|---:|---:|
| Debug objects | 31/55 | 35/55 | 36/55 | 31/55 |
| Release objects | 22/55 | 17/55 | 19/55 | 16/55 |
| Verification objects | 1/3 | 1/3 | 1/3 | 1/3 |
| Host objects | 54/113 | 53/113 | 56/113 | 48/113 |
| Original tools | 5/54 | 4/54 | 4/54 | 4/54 |
| Expanded tools | 5/57 | 4/57 | 4/57 | 4/57 |
| Historical proof manifest | 27/47 | 26/47 | 26/47 | 26/47 |
| Preprocessed subset | 16/16 | 16/16 | 16/16 | 16/16 |
| Semantic including bitset.i | 6/6 | 6/6 | 6/6 | 6/6 |
| Lifetime | 5/6 | 5/6 | 5/6 | 5/6 |
| Authority | 3/3 | 3/3 | 3/3 | 3/3 |
| Borrow | 4/4 | 4/4 | 4/4 | 4/4 |
| Arena LIR snapshots | 9/9 | 9/9 | 9/9 | 9/9 |
| Native lifecycle images | 2/2 | 2/2 | 2/2 | 2/2 |

All 224 expanded A/B preprocessing comparisons from 191 recipes matched. All 17 installed tool and runtime hashes verified. Across three builds 118/170 host artifacts varied, including both compiler configurations. A/B had 47 objects and 52 tools with different .text, 49 objects with different .rela.text and 103 files with different .data.rel.ro. Categories overlap. Both other pairs had 100 .text differences. Shared dependencies mean these are not independent samples. Earlier [frame evidence](../FRAME_INDEX.md) still places the 16 versus 17 observation before explicit auxiliary allocation. The independent 16,384-input model passed. The underlying upstream cause remains unknown. No change to compiler options or renewed upstream experiment. Raw variation is not by itself evidence of a semantic failure.

The lifetime observer varies. The control executable, trace, MIR and LIR match. The 100 supplemental objects share SHA-256 91f7a4c20d5763fc515b7e532312e789afafb7f7b31926e65e0aaa241b5fecf5 and 100 executables share cc5ff12ce1c7ce2280cbcc02c03151a35e2df743828de34ac3eccdef7f598a1f (see replay/supplemental.sha256 for the path mapping). The supplemental target retains its existing policy.

A/B matched all 44 target binaries and nine companions. The ABI and alignment manifests differed, retaining host bindings. All 80 referenced hashes verified. Other comparisons matched 66/74 translation, 12/13 arena, 15/16 allocation, 13/14 refinement and 9/9 drop trace files. Differences were confined to the manifests in those sets. Independent validators matched 24 success and four expected unsupported statuses for each of A and B, including 16 translation decisions. Core 1 bundle and bitset, loan and borrow source rules also replayed.

## Validation

Fil-C 0.687 at /opt/fil/bin/filcc, strict C23 with -Wall -Wextra -Werror. B built release, debug, verify-proofs, verify-coverage, prepare-hardware-probes and the tool list under taskset -c 4-7 with make -j4. C used nice -n 8 and make -j3 on those CPUs for release, debug, verify-proofs and the tools. Both used explicit FILCC and TRANSLATION_REV set to the implementation. All 183 units × 16 configurations matched the previous compiler byte for byte.

| Command or measurement | Wall s | User s | System s | Peak KiB |
|---|---:|---:|---:|---:|
| make -j6 verify-proofs | 165.699 | 187.173 | 8.125 | 621540 |
| make safety-validation | 113.590 | 69.850 | 25.129 | 116864 |
| make -j6 prepare-hardware-probes | 1.117 | 0.968 | 0.182 | 98388 |
| Extracted B | 336.768 | 493.906 | 19.041 | 621516 |
| Extracted C | 417.290 | 405.541 | 15.053 | 621320 |
| Code generation identity | 87.351 | 103.969 | 79.350 | 127072 |
| VERIFY_CROSS=1 taskset -c 0-3 make -j6 release-validation | 211.837 | 89.740 | 53.732 | 230700 |

All nine local gates passed on clean stable inputs without omissions. Release make returned 2 because same-source target qualification remains pending. Physical Linux x86-64 ran locally. Linux AArch64 ran under QEMU and Windows x86-64 under Wine. Intel and Apple Silicon macOS were cross-built. Physical results for the other four targets and independent review remain outstanding.

The gate took 132.233 s against the unchanged 300 s limit, compared with 154.015 previously. Two separately timed runs used the same affinity and three isolated Wine workers during concurrent build activity. Their minimum, median and maximum were 189.251, 208.188 and 227.124 s. The previous development range was 151.191 to 188.123 s with median 173.436. Keep the release run separate from the instrumented runs.

| Timed phase | First s | Second s |
|---|---:|---:|
| Reference | 107.853 | 100.211 |
| Core 4 | 15.293 | 11.485 |
| Packed | 6.959 | 5.847 |
| Alignment | 69.027 | 50.326 |
| ABI | 27.951 | 21.358 |

Alignment explains 18.701 s of the 37.873 s spread with nearly identical user CPU time. The first reference phase had 1,681 major faults versus two, and 3,399,200 versus 1,232 input blocks. Scheduling and cache pressure are plausible contributors. These samples cannot identify a unique cause. No scheduling, isolation, timeout or case changes were needed.

## Local packages

Paths below are relative to ~/src/memsafec-msc024-borrow-refinement/build/review. Prior source 128cef0f1ceef1e3998152bbc8c515fcf7c32b73fc65e6f06dcc12480dd4fb02 and review 97124005e8f155ef79652601f7b1e7c910eec9e7a919fffed4b1a3021a386ec6 remain preserved. The prior extraction passed 2,395 checksums and 2,686 mode comparisons.

With DIST_REV set to the full implementation hash, build/package produced first/safec23-ebe86f188d6e3db7af1a48b08328d28d54fd2f4b.tar.gz and the identical file in second/. Both are 1,295,537 bytes with SHA-256 fa38bc9c49a77545a681fa92b620730ebd5573f211bda21bfd2423f4720b248d. Their release records also match.

msc024-review-ebe86f1.tar.gz and reproduced.tar.gz are byte-identical with SHA-256 9ab04109d9ed8ab5268146a52c13424522eb001c77d48a489fd7196d34e659cc. GNU tar used sorted names, epoch 1797581328, numeric owner and group zero and gzip -n -1. After tar -xpzf, 2,325 file checksums and 2,549 file and directory modes matched. These totals describe the candidate archive. Prior development logs and exploratory fixtures remain in their original package. The extracted archive passed the 47 + 6 + 6 + 3 + 4 proof input checks, 80 probe, 17 installed component and 200 supplemental hashes. Both 28-status replays matched again. The extracted inventory program regenerated the TSV exactly. REPLAY.md records local instructions. No external submission.
