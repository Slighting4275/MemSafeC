# GD40 engineering qualification

The executable revision is `c21adaa9503f70f2cecfbd47be5779caa1df680c`. [The assessment](report.md) states the mathematical results and their limits. [Preflight](preflight.md) describes the replay order.

## T · Independent checking and controls

The [ordered proof](continuation.cert) and [result](status.tsv) bind the production sources, the GD38 point and consumer proofs and the two GD40 introduction cases. The renaming must reproduce the result byte for byte. There are 79 invalid derivations, plus unresolved and unsupported demands and a separate input failure. See the [semantic controls](../../../verification/gd40/regress.c) for every changed proof field, location and required diagnostic. The mutation suite operates on well-formed proposals. Original demand, unsupported action and I/O are separate from invalid proofs. See [acceptance](acceptance.md) for the classification. The storage suite independently exercises arithmetic, available-space refusal, interruption and evidence retention, Btrfs counters, telemetry failures and PSI.

[GD39 U](../gd39/validation.md#u--historical-and-new-checks) retains the earlier regression denominators, with [GD38](../gd38/validation.md) and [GD37](../gd37/validation.md). In particular, keep the ordered six initializer variants and native order, 17 order rejections, 29 GD35 negatives and two renamings, 29 GD36 negatives, the GD37 collection and restoration checks, four production executions with ten controls, ten lexical constructors and GD39's 18 negatives plus I/O separate. Exits 73–77, 81–84 and 86 retain their historical meanings. Good31, Escape31, NoWrite31 and Stale31 are modeled judgments. The 8/8 successful and 7/7 failed cleanup observations and 7/7 embedded observations across two destinations do not quantify over all roots. The successful widget and failed marked [start] paths still have different consumption rights.

## U · Review and configuration

The requested Codex setting was gpt-6.3-astra with xhigh. Local configuration exposed those values. Effective runtime identity and effort are controlled externally and were not independently attested. All five Matt Pocock 1.3.2 [skill files](skills.sha256) matched GD39 under the installed mattpocock/mattpocock-skills/1.3.2/skills directory. Diagnostics drove minimized projection, producer and allocation counter checks. Independent read-only mathematical, production, architecture, standards and storage perspectives examined the implementation. The navigation and retrospective pass follows the same independent replay and evidence boundaries.

|Finding|Effect and treatment|
|---|---|
|High · check.c, delimiter coordinates|The earlier projection could identify a retained slot as consumed. Separate the pending, close and consumed positions. Require the actual cut and token stride. A wrong boundary now fails before the continuation.|
|High · retire.h, event closure|A local permission view alone missed last-use, node initialization and raw owner changes. Check the current live event through replacement and 583, store before hide read and rejoin the embedded output loan. Test retained interiors, missing indirect edges and altered generations.|
|High · check.c, extra formals|A single formal concealed an incorrect interner key and definition rank at larger arity. For x extra formals check 9+x and 6+2x. Preserve both isolated mutation diagnostics and the corrected lookup diagnostic location.|
|Medium · storage guard and dependencies|Use the test harness as a dependency. Actual charge-only changes exposed a false interpretation of occupied growth. Reproduce those transitions in synthetic tests. Further pressure refusals remain enforced. See [storage](storage.md).|
|Disposition|Re-review on the final executable revision found no outstanding material issue in the stated restricted contracts. Keep the reviewed source mapping, opaque service frame and explicit open child case. Internal reviews grant no external qualification.|

Final review of the staged specification against c21adaa confirmed the two distinct K origins, coordinate shifts, work bound, restricted producers and open arbitrary-child case. Section J names the production inventory. The nested J(b) example remains an observation. The standards review distinguished the manually assembled ninth C row from runner output and identified the supervision limitation described in the [transcript chain](storage.md#transcript-chain).

## V · Inputs and dependency audit

[Implementation identities](implementation.sha256) and [39 incremental decisions](incremental.sha256) pin the checked files. The 37 historical decisions survive with two additions, continuation.cert and status.tsv. Clean, touched and regenerated-prerequisite runs matched. The Fil-C policy inspected 333 commands, three beyond GD39's 330 for derive, check and regress. All ten overrides and two implicit-rule controls were rejected. The pinned [17 runtime identities](../gd35/runtime.sha256) use Fil-C 0.687 revision 36f07a2f8f8141b3488d7ca20a680fd629886eeb via /opt/fil/bin/filcc, C23 with Wall, Wextra and Werror. The eight ABI refusal inputs and corpus producers precede comparisons. Retain the 1,433 internal subjects, four exports with diagnostics, 294 compression inputs and 6,723 private writes in 55 units. There are 240 GD37 direct calls in its inventory. That count cannot prove indirect effects.

## W · Exact-revision qualification

Each cell gives the completed gate exit. A is a clean detached checkout. B and C are separate permission-preserving extractions. See the [full A reporter](validation.json) and [command records](workflows.tsv). Both extracted nine-row transcripts passed the separate GD37 omission inspector. Only completed commands contributed. [Interrupted attempts and launch changes](storage.md) are recorded separately.

|Gate|A|B|C|
|---|---:|---:|---:|
|verify-invariants|0|0|0|
|verify-semantics|0|0|0|
|verify-proofs|0|0|0|
|verify-backends|0|0|0|
|verify-optimizations|0|0|0|
|verify-coverage|0|0|0|
|safety-test|0|0|0|
|verify-cross-targets|0|0|0|
|verify-vector-targets|0|0|0|
|Passed without omissions|9/9|9/9|9/9|

All 27 completed. The separate [safety plan](safety.json) completed 7/7 with no omitted cases. Proofs took 183.821 seconds there and 146.707 seconds in A's nine gates. A's cross gate took 131.214 seconds. The 300-second limits stayed fixed. The separate interner, historical, storage, base, hardware preparation, alias and extracted replay records should be read at their own scopes.

### The previous timeout

GD39 [first attempt](../gd39/safety-attempt1.json) and [complete retry](../gd39/safety.json) record a 300.004-second proof timeout during the rejection suite and a 191.910-second successful run. Competition with another build was reported. No synchronized CPU scheduling, memory, PSI or allocation trace isolates the cause. The exit does not distinguish contention, prerequisite costs or a transient stall. For GD40 the ready-input checks and focused proof run preceded the timed plans. Safety ran without another qualification build. The private campaign snapshots, PSI sidecars and gate logs concern this run only. No missed prerequisite was demonstrated in the historical timeout. No timing or obligation changes were made in response.

## X · Reporter and historical classifications

`VERIFY_CROSS=1 make -j6 release-validation` produced stable_inputs, clean_commit and local_gates_passed true. Same-source target evidence is still missing. The reporter records full_target_evidence missing and fully_validated false, exits 1 and Make exits 2. No release readiness follows. Both extracted proof plans have the two expected mathematical refusals at historical GD36 and GD37 production demand. Their remaining 44 rows each succeeded.

|Legacy workflow|Classification|
|---|---|
|test|Make 2. Zero failures. Four unsupported groups. Foreign record dumps on four targets form one group, in addition to the following three.|
|pre-tag|Make 2. Zero failures. Mach-O runtime, argv and owned arrays lack the foreign Linux trampoline. No tag.|
|fuzz-replay|Make 2, direct runner 1. Separately captured streams matched the same 261 resolutions and 60 [exact exclusions](fuzz.tsv), split 33/24/3.|
|verify-saved-decisions|Exit 0. 321 rows, 57 diagnostics, three unsupported, zero mismatches.|
|Compression|All 294 rows matched the [historical identities](../gd35/compression.tsv) byte for byte. The first stopped test had 232 partial rows.|
|Historical decisions|269, with 136 accepted and 133 rejected. 183 units across 16 code-generation configurations matched, 2,928 comparisons. Local publication tests retained 2,472 launches, 32 forced replacements and three fixed-object relinks. No remote operation.|

## Y · Reproducibility and wider qualification

[Package hashes](packages.sha256) · [Independent source distributions](distributions.sha256) · [Historical identities](history.tsv) · [Restorations](restored.tsv)

* The three package builds from A produced byte-identical sources. Separate B and C trees from the second and third distributions each matched A's 2,991 source files, with 3,124 mode/type entries matching each other. Permission-preserving extraction, no multiply linked regular files, disjoint writable fixtures and post-run checks. Keep one verified canonical source.
* GD37 had 9,221 review hashes, 9,674 modes and 170 reviewed paths. GD38 had 9,550, 10,021 and 190. GD39 had 9,661, 10,141 and 204. GD40 has 9,790 hashes and 10,279 modes, including 3,260 files in each staged root. The 18 additional reviewed paths comprise five GD40 source and build inputs, five guard inputs, three binaries, three preprocessed units, one proposal and one decision. The full archive also includes the intervening GD39 documentation.
* The [review comparison](review.tsv) matched 190/222 and the [extended comparison](extended.tsv) matched 1,152/1,389 paths across all builds. Mask 7 means all pairs matched. Retained 711 differing ELF instances, comprising 141 objects and 570 executables. All 55 [syntax paths](ast.tsv) differed, preserving 165 dumps. Retained 567 preprocessed units across builds. All three [preprocessor label maps](labels.tsv) are bijections on 11,516 lines, 14,156 occurrences and 11,221 distinct labels. Historical ELF differences were 696, 687, 693, 705, 732 and 708 at GD35, corrective, GD36, GD37, GD38 and GD39, with 165 dumps each. These measurements do not establish a determinism trend.
* For both review layouts the extracted files reconstructed their own archive byte for byte with GNU tar, sorted names, zero timestamps and numeric owners, and gzip -n -1. Each of the three working copies replayed 165 standalone inputs and the earlier and new proof suites. Hash and mode manifests matched before and after replay. All 222 paths in each original matched both restorations.
* The rebuilt hardware kit matched byte for byte. Checked 434 payload hashes, 51 hardware hashes, 17 runtime identities and 468 mode entries, with post-probe integrity. A missing probe output directory and then seven missing expected files stopped two invocations. The GD39 expected outputs matched GD37 before use. The subsequent full run compared all seven probes in each executable environment. Include the directory and seven reference outputs before starting probe replay.
* [28 historical archive identities](history.tsv) verified across GD35, corrective, GD36, GD37, retrospective copies, GD38 and GD39. GD17 review archives and the early GD5 executable remain unavailable.

### Wider ledger

|Claim|Disposition|
|---|---|
|A|Three-literal initialization retains the original host contract and order treatment.|
|B|The complete private bindgen route remains open. The new cuts stop at the resumed first operand demand.|
|C|The four local Class 5 components remain sc_intern_n, sc_pp_text, stringification byte loop and sc_pp_push. Apply only with actual compatible inputs. Still 6/52 local scalar frames, 0/52 universal writers, 0/40 insertion sites and 0/2 global T2 edges. Class 6, Class 7, universal h and MSC-024 remain open.|
|M1|All jointly compatible activation heaps remain open.|
|M2|All shared writers and their failure frames remain open.|
|P1|Complete production correspondence remains open.|
|P2|Ten upstream MIR callers remain open.|
|V1|All retained references through final use and terminal exits remain open.|
|H1|Physical Linux x86-64 only. Linux AArch64 ran under QEMU, Windows x86-64 under Wine. Both macOS variants were cross-built. Physical runs on those four targets remain outstanding. The reference vector checks ran SSE2 natively and AVX2 and NEON under QEMU, each with exit 82.|
|R1|An independent external assessment is outstanding.|
