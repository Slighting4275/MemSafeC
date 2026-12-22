# W · GD40 extraction C, ninth gate

**Partial historical support.** The surviving direct transcript contains the expected cross-target matrix, a zero phase status and a successful cleanup record. The GD37 inspector copied those bytes intact. The ninth row itself was assembled after execution. The record cannot authenticate the entire launch context or prove byte completeness at the moment of capture. Keep the [GD40 report](../gd40/validation.md) and its [qualification limits](../gd40/storage.md#transcript-chain) intact. A fresh run is subsequent corroboration on the old revision and can never replace that historical attempt.

## Source, isolation and command

The recorded implementation was `c21adaa9503f70f2cecfbd47be5779caa1df680c`. The retained source distribution independently hashed to `97d24ac8f85a3a2b2642a609699073b9af9fc14bbc05ee822c122fc952e4beed`. The dist transcript shows three equal tar streams, new B and C directories, permission-preserving extraction of copies two and three, source-file checks against A, type and mode comparison and no multiply linked regular files. The retained file inventory has 2,991 rows, the type and mode inventory 3,124. The Makefile, six test sources below and tests/test_process.c match the source inventory. The C preflight has its own directory, corpus and historical inputs, 1,433 subject identities, four exports, four diagnostics, Fil-C policy and new legacy Wine prefix. Both dist and C preflight have zero phase records. The original mutable C root was retired. The evidence at extraction cannot prove its state at later launch.

The ninth C plan row, separate cross plan and [recorded workflow](../gd40/workflows.tsv) agree on the command.

~~~sh
timeout 300 make -j3 TRANSLATION_REV=c21adaa9503f70f2cecfbd47be5779caa1df680c verify-cross-targets
~~~

The historical direct invocation placed the guard outside timeout with a 6 GiB budget. The C transcript records the approved Fil-C driver version and revision. The preflight and cadence output support C as the working directory. In particular, the reference workers use getcwd to construct the per-worker paths. Both delayed launches name the same C reference directory as the successful transcript. Three distinct worker prefixes appear in the later additional inventory. The private command and PATH record specifies the 6/12 second adapter, its log variable and the absolute guard. The adapter source delays only initial Wine starts for those workers, checks syncfs on the prefix filesystem and executes the original Firejail with the original arguments. Its source, binary and underlying Firejail match the private three-entry manifest.

The recorded command file has a later creation timestamp than the successful transcript. The old guard header records capacity, reserve, budget, limit and scratch location. It does not bind argv, cwd, all environment values or output digest. Make exports QEMU_LOG with default guest_errors at this target. tests/test_process.c supplies WINEDEBUG=-all and WINEDLLOVERRIDES=winedbg.exe=d, a per-guest timeout with kill grace, Firejail and Wine. The actual inherited overrides, complete environment and in-process deadline setting remain independently unverified. No credential-bearing environment dump is needed to reproduce this work.

## Matrix checked against the executable sources

At the GD40 revision, Makefile lines 582–588 and 1304 require verify-lowered-callers and five cross programs. All six commands appear in the surviving merged log, followed by 16 native rows and 21 PASS rows in their expected positions. No omitted-case line, guard stop, failure, signal or timeout is recorded there. This is a log and source audit. Individual guest streams are available only to the extent the historical harness emitted them.

* **gd11_native.c** runs arm under QEMU with syscall trace checking. Both optimizer settings and both early-argument choices appear for each rejected extent 0, 90112, 73728, 65536. At 0 the normal case prints DRONDE and the early case D, both status 0. Each injected failure prints D with status −5.
* **reference.c** partitions eight fixtures over three workers with independent temporary and Wine roots. Its PASS follows all joins. Each of four inputs runs on AArch64 Linux QEMU and Win64 Wine, giving 64 comparisons. The implied results below follow from the pinned fixture table, reference evaluator and status, exact stdout and diagnostic comparisons. The surviving aggregate does not separately print 64 guest records.
* **core4.c** compares both conditional move branches with generated ownership and cleanup events, exact length and bytes, zero exit and empty errors on both runners. Four traces passed. **packed_layout.c** checks the exact line `9 1 18 12 13` with newline, empty errors and exit 0 on both runners.
* **native_alignment.c** and **native_abi.c** cover optimized and retained-check scalar builds. Both write plain and observed images, execute those pairs for QEMU and Wine and use encoding-only checks on macOS. The two wide calls ran for the executable cross targets. ABI execution requires `arena live` and `native ABI ok`, each newline-terminated, status 0 and no error output. Host-only failure injection is outside this cross gate.

|Fixture|Input 0|Input 1|Input 2|Input 3|
|---|---:|---:|---:|---:|
|wrap|4294967295|0|1|2|
|read|9|4294967295|4|bounds|
|div|divide by zero|9|4|3|
|select|9|9|4|3|
|nest|bounds|9|4294967295|4|
|order|bounds|bounds|bounds|bounds|
|condition-trap|31|bounds|bounds|bounds|
|skip-invalid|42|bounds|bounds|bounds|

The value path prints start then the value, each on its own line, and returns 23. A trap prints only the start line. The target predicates require −5 and the target signal 5 diagnostic under QEMU, or 29 and the illegal instruction diagnostic under Wine. Bounds and divide denote reference outcomes. The execution predicate compares trap behavior, without independently classifying the fault by its cause.

|Target and observation|Decoded frames per mode|Saved slots optimized / scalar|Wide parameters|ABI stores, reloads, call-live homes, materialized addresses optimized / scalar|
|---|---:|---|---:|---|
|Linux AArch64, QEMU|8|26 / 33|4106|8,8,8,16 / 8,16,8,24|
|Windows x86-64, Wine|8|34 / 37|524|16,16,14,0 / 19,33,14,0|
|Intel macOS, encoding|8|34 / 37|—|16,16,14,0 / 19,33,14,0|
|Apple Silicon macOS, encoding|8|26 / 33|—|8,8,8,16 / 8,16,8,24|

Each executed alignment row reports 23 runtime observations. The four physical qualifications are still outstanding.

## Exit attribution and independent comparison

The direct log has 3,328 bytes. Its first and last pressure timestamps are 77,669 and 77,802 monotonic seconds. All 28 allocation samples were admitted with exclusive operation none. The log creation and last-write timestamps span about 133.37 seconds, consistent with a 300-second limit. This interval cannot prove which limit was applied. The final lines give phase_status=0, sampled peak delta 503,234,560 bytes, cleanup complete, final available 104,655,896,576 bytes. Under the Q guard code, a normal immediate-child exit 0 is required for this phase status. A signalled immediate child would map to 128 plus the signal. The historical outer status is 0 in the register. The raw wait record and separate post-close process exit were not recorded, so later finalization failure or changes to a log cannot be excluded by the phase status alone. The immediate-child interpretation applies to timeout, with Make status inferred through normal propagation.

The [GD37 inspector](../../../verification/gd37/qualification/inspect.c) takes a supplied status and path, checks target order and the timeout command fragment and feeds the stored merged output to report.c. At this target its omission predicate checks for a line starting with SKIP. It neither authenticates the command nor counts the expected matrix. An arbitrary nonempty text without that prefix could satisfy this row with a supplied zero. Its empty synthetic stderr field cannot establish what the command wrote to stderr. The inspector report contains the entire surviving guard log at byte offset 90 and ten bytes of trailing presentation. Its nine-row input matches the first nine records of C.status. The inspection log itself passed nine gates. The distinct live reference directories, ordered timestamps and independent cadence events support a separate final execution. They do not rule out all accidental reuse of prior output. Preserve this distinction when evaluating a replay.

## Interrupted reconstruction

The [stopped phases](stops.md) 15, 16 and 18 are separate from the final direct execution. Worker startup delays were 8/16, 11/22 and 8/16 seconds respectively. All four attempts have distinct reference-directory identities. The first interrupted C transcript was overwritten. Two observations independently constrain the reconstruction.

|Observation|Bytes matched|SHA-256|
|---|---:|---|
|Round two, through the native ABI command before its results|2,021, lines 1–37|81d7890492afeae5a2134f70457612992818dfd108130ff5c5c910cc338a55ff|
|Settled interrupted image|3,065, all 45 lines|f2b1176bf6d9c35a7dadba995435f9a9f33234ea6235b063ad37273131bb7346|
|Rejected intermediate reconstruction with two incorrect fixture paths|3,065|eb54a0569b975c72d681f9da38b921c06582df339b744674e02848772f03d0b4|

Both historical manifest timestamps precede the reconstruction file's creation. The first 37 lines and full-file checks agree independently. The entire reconstructed image differs from the later command body on just the three generated fixture locations. The initial candidate differs from the accepted reconstruction on the Core 4 and packed locations. These observations strongly support byte recovery but provide no missing child exit or supervision coverage. The recovered object remains **interrupted permanently**, even though PASS lines were appended after the stop.

## Identity register and read-only replay

These are audit-time SHA-256 readings of retained artifacts. They are separate from the pre-overwrite records above. Keep command environments, raw outputs and inputs restricted.

|Object|SHA-256|
|---|---|
|Source file manifest|95fa807fae9c0172c196285adaae22cc8d2de9bf0ba04e6d4d3330093a919a69|
|Type and mode manifest|0ca348e0989b3647f898feeb857e472cecf436f3fb231c71c17ce843c4d1e9aa|
|Distribution transcript|789bf6b90d6f505e09b0b86d12dda5e9e70c47a4d98adfc48bc4d55f09c31a95|
|C preflight|0532ee94c8761079d120779f2008bd915d063ae50d6b180a7183bf05a5e30d9d|
|C plan|d56c546e0b1512b38b87873450432cdab92a13d93d0d5cb33431515e1b273914|
|Command and cadence environment record|38f5d098a1d765c180abac1c7e52109bb260b1bbb4412723aefc88f7ecd1bd0f|
|Cadence events|d57840faa645c7913f70c5c75f7f2b309c7f17fe10d90de5aff3d31ae5ef2562|
|C adapter source|ea38ecb9c9ec3fe6f583cbf081540aff49e2e47102e16a7003087349c898f458|
|C adapter executable|2d20fbdef7ca3ee3184ef605f18632b105769743da0b39809c810878ce19ed28|
|Installed Firejail|d77dcd4f44d0bf07f53b26c503d3e886c569386b0969b57636326fe7a22b7871|
|Guard executable|a16edb6bd44ecaf2f879c426576333ddefc3a16101fcb41909ec9e29487f1a80|
|Final direct log|18d87a60c14ed502b54f6203f759654e3340100eaac4aaa56f340d4413f0ced2|
|Final pressure sidecar|60fb4b8f24a6f92ff6dbdbab329b96026acb3c442a9f3cc6947cb74c3a15f7de|
|Nine supplied rows|f7d120f322f6905f15a5eb6ef0b0d6155e5f79984d840ad49bd6b785f877a82d|
|All 46 rows|44a1163b5d37fd3a496b2378c63dcaf3d9691e784c4a40dee6d53fdf056b0843|
|Inspector cross report|3338ddbcdbe0af77fcda3f7acecc71f836ecdeece42d4bb7f8e1ec3e7b36b6d6|
|Inspection phase|d1506c94b85a236a90d60a99d2e2d6832cbf433edfec4fd274fffcd7e4b9f0d8|
|Round-two manifest|7d723f4d62355218b938641eae23ea0e69a10331b2b3a860ffc84aa08798eb3a|
|Settled manifest|716b587a8249fa4acb6491dc6401cb4f211f08b4b9c3cbf76342444adafa2171|

From the protected GD40 evidence root, the following read-only comparisons should match the corresponding entries above. An earlier partial manifest intentionally differs from the later full file.

~~~sh
sha256sum -c cadence6.sha256 retained/cross-settled.sha256
head -n37 C-first/C.cross | sha256sum
sha256sum C-first/C.cross C-first/restored-candidate
head -n9 C.status | cmp - C.nine
sed -n '9p' C.plan | cmp - cross-C.plan
sed -n '9p' C.nine | cut -d ' ' -f2- | cmp - <(cut -f2 cross-C.plan)
wc -c C.cross C-inspection/verify-cross-targets
cmp -n 3328 -i 0:90 C.cross C-inspection/verify-cross-targets
sha256sum C.cross C.cross.pressure C.nine C.status C-inspection/verify-cross-targets
~~~

For subsequent corroboration use the pinned original distribution in a new permission-preserving extraction, verify the complete source and mode inventory and prepare the original prerequisites. Supervise the unchanged command with an exclusive new log and private worker environment. Record cwd, source, actual argv, timeout, statuses and complete output. Require all six programs and the matrix above. Preserve a refusal if the storage assessment prevents the replay.

## Subsequent corroboration on 22 December UTC

A new isolated extraction of the pinned GD40 distribution passed the 2,991 hashes and 3,124 modes with no shared writable fixture. The original prerequisite chain was reconstructed. A new launch record identifies the directory and device/inode, executable digests, QEMU setting, cadence log, temporary storage, guard, revision and exact 300-second command above. The monitored replay ran from 01:49:29 to 01:51:42 UTC. Child and guard both returned 0, signal and stop were 0, drain completed, 1,329 samples, largest interval 103,080,960 ns. The six programs reproduced the native and cross results above after accounting for fresh fixture paths. Source and staged replay checks were retained separately. A further cross pilot exercised separate stream capture and the new receipt checker. Neither execution contributes to the GD41 gate count.

|GD40 corroboration object|SHA-256|
|---|---|
|Launch|2b736e3547675aad8c21432efed2bbce26728950d48a3989f94ef7b8260bf020|
|Transcript|0c0083e0e3b8aec2a4b88c74a65569eb526ec5c8aecd07e26e77b847e15bab8a|
|Supplementary telemetry|de22d525901c0e8f44fb966c792c79d79584af7855b848269b236c339a7a64cc|
