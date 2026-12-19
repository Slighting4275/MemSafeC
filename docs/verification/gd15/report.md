# MSC-024 GD15 mathematical completion dashboard

**The milestone is incomplete.** No original requirement or complete historical primitive family has been discharged. The main advance is a checked link between the previously imported weak destructor helper contracts and the implementation used in production. The two helper derivations still require the row representation. Physical observations and external review remain separate.

## Candidate

The direct parent chain on verification/msc024-projected-alias-closure was checked before creating verification/msc024-proof-completion.

|Role|Object|
|---|---|
|Original invariant|4a7ec73e36b46e404a2f17000a01dd4375c279f7|
|GD13 implementation|81eda1e2a130acadc335196e3f8c888ded41f508|
|GD13 documentation|f383d0375dd5ee2ca7c7a8e8f229ebcfebfd0e72|
|GD14 implementation|24d21b4c4284535496ae4a2bb83b1564ce8d7634|
|GD14 actual branch tip|e224e806f74d716dee3760a4bf3093906c710e20|
|GD15 implementation|8c61e71a1cc3d846ed42f0ceb35e8da1c5795a22|

The GD14 follow-up added executable verification/gd14_multiplicity.c and six documentation files. Its predecessor supplied the GD14 validation evidence. GD15 includes the follow-up and runs the extended multiplicity proof in verify-proofs. No production compiler or runtime body changed. No performance development was undertaken.

The implementation worktree is memsafec-msc024-proof-completion. Relative to its parent directory, the detached candidate is memsafec-msc024-gd15-validation, the detached legacy build is memsafec-gd15-legacy and job logs are in gd15-records. All build paths below refer to the validation checkout unless indicated otherwise.

## Proof boundaries

See the [rules and certificate specification](rules.md), [acceptance and production matrix](correspondence.md), [ledger](assumptions.tsv), [direct and indirect consumers](consumers.tsv), [discharge records](discharge.tsv), [source and certificate digests](subjects.sha256), [production census](functions.tsv) and [reference graph](graph.tsv).

|Mathematical relationship|GD14 status|GD15 status|Assumptions eliminated|Remaining assumptions|Exact completion requirement|
|---|---|---|---|---|---|
|Concrete to abstract simulation|Restricted paths|Conditional event composition|0 full|GD-02, GD-09, GD-11|Derive root and transition witnesses for every admitted path|
|Allocation membership and overlap|GD13 containment, GD14 fixture|Checked ordered sibling separation|0 full|GD-08|Prove applicable root, backing, offset and generation premises|
|Typed projection|Conditional view and holder rules|Checked weak flag fold and export|0 full|GD7-08, GD8-06/07|Every applicable leaf produces a sound range or scalar equivalent|
|Cleanup extraction and ordering|Corrected capture, store, destroy|Preserved plus conditional helper composition|2 conditional helper imports|row-validity, GD-10|Derive each effect row, phase and intervening read from source|
|Activation and descendant authority|Arbitrary support counts|Checked demand for surviving, new and removed occurrences|0 full|GD14-peer and arrival|Prove kill eligibility and creation across call and activation boundaries|
|Forward origins|Local inclusion|Weak retention and conditional prefix argument|0 full|Incoming coverage, no hidden strong kill|Bind every concrete origin to production transfer and join|
|Backward demand|Two-leaf transpose|Multiplicity transpose and conditional suffix argument|0 full|GD14-observation|Derive every use including deferred and nested drops|
|Dependent exclusion|Restricted|Conditional implication for represented events|0 full|GD8-11, GD7-08|Transport a prohibited observation back to its release cut|
|Release authority|Chain and generation lemmas|General theorem open|0 full|M1 plus ownership and cleanup|Derive all live inputs, no conflict and completed prior cleanup|
|Lowered callers|Selected traces|Unchanged|0|GD-13, GD-14, ABI|Bind source, generated C and native argument and continuation observations|
|Failure safety|Individual stream observations|Conditional stream prefix theorem|0 full|OS, T12-S, T13-O|Prove partial byte effects and nested storage operations on every route|

The original domain is unchanged. The mathematical distinction that matters is between the existence of a supporting row and preservation of facts *in* that row. Replaying a finite diagram cannot establish the former. The evidence rules out a self-cycle in the pinned declared graph. It does not establish semantic independence of every historical premise.

## Assumption accounting

The GD14 tip inherited [154 declared edges](../gd13/dependencies.tsv) and [1,030 reachable pairs](../gd13/transitive.tsv). The new gate pins both files, checks every reachable pair, rejects duplicates and cycles, and reports all 28 leaves and their consumers. These include external tasks and trusted interpreters. Earlier totals of 734 and 921 pairs are closure sizes. Adding the GD12 arithmetic and stream nodes and GD13 interpreter and observation nodes also adds dependencies to all ancestors. Those increases cannot be counted as added mathematical axioms.

The ledger indexes the 28 leaves plus four conditions exposed by GD14's executables. Those four overlap the older domain. There is no reliable one-to-one count of all independent mathematical premises. In particular the ledger is not an exhaustive extraction of implicit preconditions from C. Counts below refer to this index. Categories and restricted results overlap.

|Category|Recorded status|
|---|---|
|Fully proved mathematical obligations|One new pure sibling interval separation theorem in its stated domain, zero entire MSC-024 rows|
|Conditional mathematical obligations|Weak path, helper composition, multiplicity transpose and stream projection. General composition is written|
|Internally dischargeable assumptions|3 class A entries including the earlier padding result|
|Fully eliminated assumptions|0 unconditional historical removals|
|Conditional eliminations|2 local-loop helper imports under representation conditions|
|Restricted eliminations|No historical row removed. Two restricted lemmas for separation and weak retention|
|Unresolved production relationships|22 indexed B–F entries including overlapping GD14 conditions|
|Trusted implementation assumptions|One H and three I leaf entries plus the explicit GD15 checker boundary|
|External platform contracts|One grouped OS leaf spanning multiple contracts|
|Physical qualification dependencies|One H1 package, four outstanding platforms|
|Independent assessment dependencies|One R1 package, pending|

All historical graph dependencies remain recorded. Two have replacement derivations in the weak loop domain only. No new mathematical axiom was used to promote an obligation. New trusted code interprets the projection fold, helper branches, interval automaton and stream composition. The gate checks the original closures and executable results. It does not mechanically verify semantic equivalence of all ledger statements or authorize automatic qualification from the TSV file. The [original package rows](../gd14/acceptance.tsv) stay open.

## Verification evidence

The exact candidate uses /opt/fil/bin/filcc 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb with strict C23, Wall, Wextra and Werror. All 17 installed hashes matched. The policy campaign increased from 189 to 198 dry-run commands, rejecting ten overrides and two implicit rules. The source census remains 1,331 definitions, 107 structural, 95 restricted transfers, 79 conditional whole functions, 99 finite production executions and zero complete executable correspondences. The 4,977 distinct syntactic references match the retained graph. No new whole-function classification is claimed.

The [release report](gates.json) records a clean stable candidate. All nine gates exited zero, with no omitted cases or unexpected resource classifications. Two unsupported production translations and one unsupported register allocation remain. The standard report is build/verification.A6M0I9/report.json. The cross-target report is build/verification.Ifv9pc/report.json. Release reporter status 1 and Make status 2 reflect missing same-source target evidence. The 28 invariants include ten partial classifications.

The proof and historical decision jobs preserved 136 accepted and 133 rejected decisions. The GD8 campaign reproduced 240 required conflicts, 222 acceptances and 114 conservative rejections with zero misses. Same-box execution exited 2. GD10 retained masks 3 and 12, sibling facts 2 and 8, and outputs 35753537 and 337. The ownership cleanup output remains 119229339. The replacement fixture printed 199299399 on Linux x86-64, QEMU Linux AArch64 and Wine Windows x86-64. macOS targets are cross builds.

The GD8–GD14 replay campaigns retained 6,826, 1,324, 661, 1,415, 2,153, 637 and 418 refusals respectively. GD14's 209-byte object retains SHA-256 53e2be043bfc468450a87295dff1ce2d5aa8704ed018718de772503cff250f99. The separate multiplicity proof is executable and has no serialized GD14 object. GD15's 47-byte object has SHA-256 6f23c6524071095c593ebc28187608f29714c460fe62ed607e4a236e194ace63 and 94 negative checks. The helper and stream proofs run directly against the preprocessed subjects.

The GD13 native interpretation preserved 40 normal and 640 terminal paths, 230 modeled recurrences and 139,800 steps. Real zero, three and seven byte limits yielded empty, ABC and ABCDEFG outputs. The descriptor test retained 32 readers through full-table rejection, 32 EMFILE failures, 32 reacquisitions and final output. The first supplemental Wine launcher timed out with status 124. The explicit /usr/bin/wine retry in an isolated prefix matched both GD13 fault logs. An initial archive stream check passed a temporary directory only to the outer Make invocation. The inner invocation used the standard directory. Direct limit targets fixed the replay job and both attempts are in the logs.

## Legacy checks

The separate clean implementation checkout returned Make status 2 from both test and pre-tag with zero failures and respectively four and three unsupported groups. Foreign record dumps and Mach-O image execution remain subject to the exclusive Fil-C policy. Ordinary fuzz-replay reported 261 resolved decisions and the historical 60 exclusions, with executable status 1 and Make status 2. Separate stdout and stderr logs avoid interleaving. The saved-decision classifier returned zero and all 321 lines matched GD14, including 33 SC0024, 24 SC0226 and three SC0806. The 294-row compression table matched SHA-256 1fd6477eafc9ae694b4f9b16a99509021f45161c7379945f0d38cd3961cbfba7. All 183 code-generation units across 16 configurations matched the parent compiler. Six supplemental workloads each matched ten times on QEMU against Linux x86-64 native and separately against generated C compiled with Fil-C.

## Reproduction and review

The [comparison file](reproduction.tsv) records each inventory name, total, A–B, B–C, C–A and all-three byte matches. All 217 expanded inputs, 224 preprocessing comparisons, 16 validator subjects, 44 cross programs, nine LIR snapshots, two lifecycle images and 100 repeated object and executable pairs matched. Of 602 paths, 432 matched in all builds, 170 varied and all 510 instances of those paths are retained in build/final/treeA, treeB and treeC. The 113 host objects had 52 matches. The 57 tools had five matches. All three fixed-object relinks matched the compiler. Concurrent publication completed 32 forced relinks and 1,325 launches. Host compilation remains nondeterministic. The original early GD5 executable remains unavailable.

All three source distributions were identical. The physical package under build/final/probes contains 51 hardware hashes and 106 payload hashes. Use its README.md, observations.tsv and services.tsv on each of the four outstanding real targets. The [archive inventory](archives.tsv) and [independent replay instructions](replay.md) describe exact identities and verification. Local replay provides no R1 assessment.

## Remaining local effort

Estimates are planning judgments for one developer, excluding platform access and independent review. An optimistic 8–12 weeks assumes the existing rows suffice and the remaining constructor proofs share the same simulation. A working estimate is 4–8 months with separate call, cleanup and runtime refinements. A conservative estimate is 12 months or more if strong updates or lowering need production changes and renewed validation. These are not measured completion dates.

GD16 should first obtain an occurrence-to-holder witness through sc_region_target_view, sc_region_export_flow and sc_apply_loan_flow, then prove or repair the no-surviving-peer condition at each strong update. Use that witness to derive hidden cleanup demand and dependent exclusion before composing current ownership, lowered calls and runtime failures. This is the critical path to 024-B1.

## Sealed archive results

Both archives passed permission-preserving extraction, manifest checks, byte-identical reconstruction, independent replay, post-replay checksum checks and 2,685 detached file checks each. Each replay saw 72 successful and 12 expected unsupported outcomes across the three trees. The original contains 12,868 checksums and 13,479 mode entries. Compact contains 12,869 checksums and 13,480 modes, including its saved original permission manifest. The logs are build/original-replay.log, build/compact-replay.log and the corresponding final/extracted-replay.log files. The [accounting table](accounting.tsv) and final outer archive identities are external to the sealed packages. The packaged ledger and analysis describe the scope at sealing.

The GD14 source distribution and both earlier review archive digests matched the retained records. The original and compact trees passed their checksum and permission comparisons. No historical artifacts were replaced. The two review packages cover the candidate and its retained comparisons. Historical supplemental campaigns remain in the earlier evidence trees.
