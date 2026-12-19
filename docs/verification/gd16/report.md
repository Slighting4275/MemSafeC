# MSC-024 GD16 completion dashboard

**Partial.** GD16 corrects a production omission on repeated arena allocations. The new proof establishes preservation for the recent and older object partition over arbitrary finite histories of the modeled transfers. It discharges the historical arithmetic premise `padding`. It does not establish occurrence coverage for all source constructs. Zero of four original requirements and zero of 24 complete production primitive families have closed.

## Candidate and evidence

The verified parent chain is 24d21b4c4284535496ae4a2bb83b1564ce8d7634 → e224e806f74d716dee3760a4bf3093906c710e20 → 8c61e71a1cc3d846ed42f0ceb35e8da1c5795a22 → 7c0429cb9a376333146246b56476fc27fb8be1a2. The last object was the actual tip of verification/msc024-proof-completion. No intervening work was dropped. The direct implementation child is 773f44491c73bf7372e464f2b2456f62051d7814.

Under the shared source directory the implementation is memsafec-msc024-strong-update-soundness on verification/msc024-strong-update-soundness. The detached verification and legacy worktrees are memsafec-msc024-gd16-validation and memsafec-msc024-gd16-legacy. Logs are under gd16-records. Paths beginning with build refer to the verification worktree. Review the [rules and certificate](rules.md), [production inventory](functions.tsv), [call graph](graph.tsv), [proof subjects](subjects.sha256), [assumptions](assumptions.tsv), [substitutions](discharge.tsv), [dependency comparison](dependencies.tsv) and [independent replay](replay.md).

## Mathematical progress

|Mathematical relationship|GD15 status|GD16 status|Original assumptions|Eliminated|Remaining assumptions|Exact completion requirement|
|---|---|---|---|---|---|---|
|Capacity|Slack premise|General arithmetic induction|padding, T10-S|padding|Unsigned semantics|Closed as stated for the two decoded padding calls|
|Holder correspondence|Projected separation|Adjacent allocation ranges and conditional target fold|GD-02, GD8-06, GD8-07|0 full|Source roots and layout|Derive every concrete leaf from source and prove rank preservation through heap, calls and recursion|
|Incoming origin|Assumed creation|Entry, issuance and captured reads in the site model|GD14-arrival|0 full|Incoming external values|Derive the entry relation for every incoming parameter and returned reference|
|Strong and weak replacement|Weak lemma|Inductive survival for two arbitrary names and one arbitrary origin|GD14-peer, GD14-target|0 full|Exact component and selected lane correspondence|Prove every emitted strong range covers the whole concrete fiber, including aliased outputs|
|Multiplicity and activation|Static bucket support|Fresh generation and expiration per site|GD14-peer|0 full|Frame and call substitution|Transport the GD14 positive-support and descendant invariant across caller and callee rows|
|Forward origins|Conditional local transfer|Prefix induction, join and fixed-operation monotonicity|GD14-arrival, GD-09|0 full|Production transfer cover|Connect the site model to every block transfer and every summary application|
|Backward demand|Multiplicity transpose|Inverse image for each transfer, including rotation|GD14-observation|0 full|Actual observations|Map all reads and implicit drops to the production demand relation|
|Cleanup|Capture, install, destroy|Preserved plus support for represented copies|row-validity, GD-10|0 full|Effect discovery|Establish all applicable destructor and deferred rows including partial moves and indirect calls|
|Dependent exclusion|Conditional|Contradiction for a represented cut, written composition|GD8-11, GD7-08|0 full|Event and generation membership|Trace each prohibited future observation along its actual path back to the released allocation|
|Release authority|Conditional chain induction|General result open|M1, ownership, selected cleanup|0|Preceding links|Supply the chain theorem with the actual owned generation after all required drops|
|Lowered arguments|Selected observations|Unchanged|GD-13, GD-14, ABI|0|Artifact and implementation fidelity|Relate source-selected release to generated C and native base, extent, initialized interval and continuation|

## Production correspondence

|Function|GD15|GD16|Mathematical contract|Established correspondence|Remaining helper assumptions|
|---|---|---|---|---|---|
|sc_region_target_view|Body pattern|Conditional whole function|Unknown memory or parent-first projection of the named origin|Free-term dispatch and checked child fold|Origin domain, typed path, offset bounds, layout and address identity|
|sc_region_export_flow|Restricted and finite|Restricted and finite|Transport all input and output leaves with sufficient weakness|Repeated allocation now exports recent to older with scratch capacity and retirement|sc_region_export_call, scalar bypass, source path completeness and holder rank|
|sc_apply_loan_flow|Conditional|Conditional, extended|Snapshot then scatter, then retire recent on rotation|Closed body grammar, arbitrary lane proof and allocation matrix|Equal row shapes, separated scratch, range validity and correct exported inputs|
|sc_loan_assign|Conditional|Conditional|Replace or union origin and invalidity support|Self identity, weak diagnostic propagation and clear before strong union|Represented rows and justification of strength in caller|
|sc_apply_drop_transfers|Supplemental|Supplemental|Iterate weak edges until no growth|GD11 loop and GD15 helper derivations retained|Finite initialized drop graph, endpoint validity, allocation separation|
|sc_bitset_union_with|Conditional|Conditional|Return strict growth while unioning|Word fold for equal widths|Allocated length, valid word representations and separation|

55 translation units, 1,331 definitions and 4,977 unique graph records. Structural properties increased from 107 to 108, restricted transfers from 95 to 96 and conditional whole functions from 79 to 80. Finite classifications remain 99 and complete executable correspondences remain zero. The [historical census](../gd15/functions.tsv) retains original identities. The check for sc_region_target_view concerns its behavior on the represented inputs. It cannot establish which inputs the frontend supplies.

The original [primitive registry](../../../verification/primitive_registry.tsv) still applies. For d (project), clauses 7, 8 and 9 require a valid component of the matching root, extension of its path and preservation of prefix and address companions. sc_ref_project, sc_ref_member and sc_extract_place_impl must supply physical layout and dynamic index fidelity to the target fold. This is the missing predecessor for w (install), where sc_mir_store, sc_lower_expr_impl and sc_region_store must also establish flag and indirect-effect correspondence. No family was narrowed.

## Assumption accounting

|Category|GD15|GD16|
|---|---|---|
|Fully eliminated historical assumptions|0|1 arithmetic premise|
|Conditionally eliminated helper assumptions|2|2 retained|
|Restricted mathematical derivations|2 historical|Both retained plus site partition induction and transfer transpose|
|Unresolved internal mathematical premises|3|2|
|Unresolved production correspondence|22 overlapping B–F entries|22 with restricted improvements|
|Trusted implementation assumptions|4 indexed and checker|Same plus GD16 source and certificate checker code|
|External platform contracts|1 grouped OS boundary|1|
|Physical execution dependencies|4 targets|4|
|Independent assessment dependencies|1|1|

The three class A entries first occur in the GD10 graph at 15e53f5. The pinned historical graph has 154 direct and 1,030 transitive pairs with 28 leaves, plus four GD14 conditions indexed separately. The 32 entries are not independent axioms. The residual inherited graph has 153 direct and 1,018 transitive pairs, 27 active leaves plus four conditions. Twelve paths to padding disappear including the direct capacity edge. No new unproved premise has been used to promote a historical result. The projection, constructor and representation boundaries in [rules.md](rules.md) delimit the new restricted result. The graph check audits declared relationships, without claiming extraction of every implicit premise from C.

The [original consumers](../gd15/consumers.tsv) and [per-pair delta](dependencies.tsv) include all transitive users. For helper-union the statement is exact bitset growth for each represented pair of equal-width rows. For helper-assign it is weak invalidity propagation preserving the first diagnostic. Both feed local-loop. The missing step is to derive row-validity for the actual inputs, including the same-row case. In sc_drop_instantiate each source member and destination index is guarded by width. A coarse pointee uses index zero. A same-pointer copy restricts its second lookup to the same origin. For distinct pointers all compatible pairs are visited. Given valid nonzero view intervals, these inequalities bound the indices passed to sc_drop_union. That function either finds an existing pair or prepends a fresh edge. Induction on insertions gives a finite list with distinct pairs if the allocator returns fresh nodes and holder mapping is total. sc_bstate_alloc must supply initialized equally shaped rows at all mapped indices. This reasoning is written. The current machine checks do not compose the interval construction, holder allocation and all insertion sites. Neither helper is counted as fully discharged.

## Original acceptance matrix and remaining effort

The invariant at 4a7ec73e36b46e404a2f17000a01dd4375c279f7 and the [GD15 matrix](../gd15/correspondence.md) remain authoritative. Frontend safety MIR and backend lowering are separate products of checked frontend state.

|Requirement and package|GD15 → GD16|Predecessor and completion test|
|---|---|---|
|024-B1 M1 live callers|Strengthened partial → strengthened partial|Derive the missing activation, source root, observation and cleanup mappings above and exclude dependence on every retiring storage generation|
|024-A2 M2 safe failure|Strengthened partial → partial with improved capacity proof|Extend descriptor ownership and checked arena arithmetic to publication, initialization, partial progress, terminal failure and enclosing ownership for each service|
|024-A1 P1 runtime contracts|Partial → partial|Connect all heap, page, arena, trap and host implementations to the [outcome inventory](../gd12/continuations.tsv)|
|024-B1 P2 lowering|Partial → partial|Use M1 in [actual callers](../gd11/callers.tsv), original and optimized LIR, linked code and generated C, including exit plans and flags|
|024-A3 V1 per-runtime failure|Partial → partial|Complete independent resource exhaustion and OS failure validation for each service and runtime|
|H1 same-source execution|Blocked → blocked|Collect four physical result sets as described in the hardware package|
|R1 external review|Pending → pending|Obtain independent assessment of the exact source and evidence|

**Recommended GD17.** Prove construction of rows from sc_drop_instantiate through sc_drop_union, sc_region_bind_holders and sc_bstate_alloc and use it to discharge the two remaining helper imports. Then extend origin substitution and demand to recursive activations and aliased returns. The remaining local work has five clusters (M1, M2, P1, P2, V1) plus final qualification. An optimistic plan groups these into three milestones by combining row and activation work, runtime proof and lowering, then failure validation with qualification. A planning range of five to seven milestones separates source extraction, demand and authority, service transitions, lowering and revalidation. Eight or more may be needed if recursive output aliasing needs a new representation or platform failures change production. These are engineering estimates for one sustained effort assuming reuse of the current proof kernels. The evidence gives no reliable rate for calendar estimates. Hardware and independent reviewers are separate dependencies.

## Implementation validation

The clean [release report](gates.json) records 28 linked invariants, ten partial regression links and nine gates passing without omissions. verify-invariants, verify-semantics, verify-proofs, verify-backends, verify-optimizations, verify-coverage, safety-test, verify-cross-targets and verify-vector-targets all returned 0. No unexpected resource limitation was reported. Six production translations were validated and two remain unsupported. Three register allocations passed and one remains unsupported. Standalone proofs, policy, historical decisions, safety validation and hardware preparation completed successfully. The release reporter exited 1 and Make exited 2 because same-source target evidence is missing. Linux x86-64 ran locally, Linux AArch64 under QEMU, Windows x86-64 under Wine and both macOS architectures were cross-built. Physical runs and independent assessment remain outstanding.

Only /opt/fil/bin/filcc 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb compiled C23 code under -Wall -Wextra -Werror. Policy inspected 203 commands, refused ten overrides and two implicit rules, and all 17 installed hashes matched. Two initial supplemental launches lacked the compiler command and exited 127 before compilation. Logs retain both attempts and the corrected invocations. Three fixed-object relinks matched the candidate. A first publication run recorded 1,076 successful launches. A two-reader retry recorded 2,472 successful launches during 32 relink trials. It exceeded the 1,325 launch baseline. No optional scaling campaign ran. The correction adds an allocation-site flow for positive-width layouts and a linear retirement pass over the recent lanes. Scratch uses the maximum flow width. No independent throughput change is attributed to it.

The 56-byte GD16 certificate has SHA-256 7969f19ef9f4d9a77a41cd59cc33f9e15f4e19e66fa503202f1da0981a52f25a and passed replay with 112 refusals. GD8 through GD15 retained 6,826, 1,324, 661, 1,415, 2,153, 637, 418 and 94 refusals. The 47-byte GD15 object retained 6f23c6524071095c593ebc28187608f29714c460fe62ed607e4a236e194ace63. GD14 multiplicity, captured destruction after store and projected sibling observations passed. GD10 retained 252 coordinates (216 weak, 36 strong), masks 3 and 12, siblings 2 and 8, output 35753537 and loop 337. Owned cleanup retained 119229339. The dense solver checked 4,096 graphs and 131,072 endpoint holders. All 2,928 code generation comparisons agreed. The diagnostic campaign retained 240 conflicts, 222 acceptances, 114 conservative rejections and zero missed conflicts.

The earlier 919-source export had 3,780 block entries and 76,944 statement boundaries. Its GD16 replay has the same entries and 76,950 boundaries. The six extra events are one reference transfer and one drop each in destructor-8.sc, destructor-9.sc and surviving_trace.sc. These are the capture and destruction events introduced by GD14. The same inputs match the GD14 observer byte for byte. The intermediate 920-input replay also matches GD14. The expanded 921 inputs agree exactly at 3,813 entries and 77,182 statements. The 512-program campaign matches at 1,280 entries and 27,904 statements with 298 acceptances and 214 required SC0406 refusals. See build/final/solver for original, parent and candidate exports and old.diff. The new allocation observation is in build/final/before16.log and after16.log.

Runtime interpretation retained 40 normal and 640 terminal paths, 230 address recurrences and 139,800 steps. Zero, three and seven byte limits preserved empty, ABC and ABCDEFG results. The descriptor test retained 32 occupied readers, 32 isolated failures, 32 reacquisitions and successful subsequent output. The isolated supplemental Wine run used /usr/bin/wine. Controlled substitutions, real limits and Darwin cross-builds remain distinct.

## Reproduction

The [comparison table](reproduction.tsv) gives total, A–B, B–C, C–A and all-three matches after the inventory name. All 226 expanded inputs, 224 preprocessing comparisons, 16 validator subjects, 44 cross programs, nine arena LIR snapshots, two native lifecycle images and the 200 supplemental repeat artifacts agreed. The 618-path comparison matched 447 paths in all builds. All 513 raw instances of the 171 differing paths remain in build/final/treeA, treeB and treeC. Only 51 of 113 host objects and five of 57 expanded executables matched across all three. Host binaries remain nondeterministic. No differences were stripped or normalized. The original early GD5 executable remains unavailable. The three sealed trees each gave 24 successes and four expected unsupported outcomes.

[Package identities](archives.tsv) include the GD15 source, both freshly verified reviews and the historical hardware package. The GD16 hardware archive contains 51 hardware hashes and 115 payload hashes. Use build/final/probes/README.md with observations.tsv and services.tsv. External review must verify the archive against the outer inventory before following the replay instructions.

## Exact candidate legacy results

Make test and pre-tag each exited 2 with zero failures and respectively four and three unsupported groups. These retain the foreign record dump and Mach-O execution limitations under exclusive Fil-C. Fuzz replay exited 1 (Make 2) because 60 inputs remain outside encoding. The saved-decision check exited 0. All 321 classifications matched GD15 byte for byte, including 261 linked decisions, 33 SC0024, 24 SC0226 and three SC0806. The 294 compression parity rows matched and supplemental QEMU comparisons passed on 60 samples against each of native and generated C. Independent distributions from the implementation, validation and legacy trees were byte-identical at 3,453,993 bytes each. SHA-256 was 906e345bc5180c6c5990a934a59cbcb8f1704989ed4e4edcd12a62e157fb4e97.

## Independent local replay

Both review packages reconstructed byte for byte from fresh permission-preserving extractions. The original verified 13,265 checksums and 13,869 mode entries. The compact verified 13,266 checksums and 13,870 mode entries including its copy of the original mode manifest. Each replay regenerated the new certificate, checked production subjects and the discharge, and reproduced 72 successes and 12 expected unsupported outcomes across the sealed trees. Post-replay checksums passed including 2,733 detached files per package. See build/original-replay.log, build/compact-replay.log, build/final/extracted-replay.log and build/compact/final/extracted-replay.log. The outer archive identities are in the documentation follow-up because an archive cannot contain its own final digest. No external assessment is claimed.
