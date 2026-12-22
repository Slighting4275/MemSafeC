# W · Independent review of GD41 storage interruptions

**Seven real interruptions, one separate refusal before launch, zero interrupted mandatory gates.** Five interruptions crossed the charged metadata burst threshold. One exhausted the extra metadata margin below the device target. One lost device slack. Each guard decision follows from the adjacent readings. None of these eight attempts earns completion credit.

The [GD41 register](../gd41/storage.tsv) has 144 phases with end records plus its summary. Nine outer phases ended at 125. Two were deliberate signal controls, `escape-original` and `escape-fixed`. Both show incoming signal 15 and a successful measurement. The original left a delayed writer. The corrected control reports an adopted process and a completed drain. Embedded fault tests and child exits printed inside a longer phase are separate from its final record. The one absent end record belongs to the refused A preflight below.

## Attempt identities and commands

The identifier names the retained log or the attempt containing its guard log. Each has a matching pressure sidecar. D refers to the development checkout based on `56c7b1b1778bf754edc0715c613ceb9679190604`, with work in progress. E is `eb9e6a8e9805a81d82c78f66a90c465e6bd560bf`. Q is `0a2a23cbf6b34d92b81fa95dfca4602d85d49526`. The receipt correction between E and Q did not change the guard sources. A is the detached checkout, B and C independent extractions, X a further alias-test extraction.

The E and Q input attempts and the X attempt have launch records with separate capture. For the remaining support phases the subject and command step come from checkout history, printed recipes, plans and [retained identities](../gd41/implementation.sha256). Exact outer arguments and a per-launch guard binary digest are unknown where absent. The E and Q retained guard copies both hash to `0456e6f784c2d60b096a69bba73b84ca0abaf6fc84cf2a9189316806f2356b25`. The original D development tree and exact invocation cannot be reconstructed from a later commit.

|Key|GD41 identifier|Subject and operation at interruption|First failing rule|
|---|---|---|---|
|1|`devdeps`|D development Make dependency build through GD40. GD20 and GD21 jobs and dependency checks for GD36 and GD37 were active. Exact top-level targets and job count unknown.|Metadata headroom|
|P|`A-pre-xPaMEW` · pre 1|E early A. Requested `make -rR -f ../pre.mk inputs`. No launch.|Metadata headroom|
|2|`B-inputs-zAlfHh` · inputs 1|Q B. Same outer command as P. The running recipe was `make -j6 verify-historical-artifacts verify-gd37-qualified-inputs gd37-qualification-tools`.|Charged burst|
|3|`X-aliases-AucK31` · aliases 1|Q X. A's `gd37_run` reading the eight-row alias plan. First row ran `make -j6 TRANSLATION_REV=Q` with Q expanded, verify-gd2 through verify-gd41, named alias targets, historical decisions and `IDENTITY_BASELINE=build/gd34-parent`.|Charged burst|
|4|`stage`|Q review staging, A. Original review.mk line 22, stage-A, `build/tests/gd41_check build/gd41/stack.cert` with output redirected to the staged status.|Charged burst|
|5|`primary-audit`|Q primary review. pack.mk line 22, check-primary. Ordered `make -rR -j3 --output-sync=target` replay using replay.mk and sequence.mk. Last command in writable B was `build/tests/gd35_regression` at replay.mk line 37.|Device slack|
|6|`compact-audit`|Q compact staging. pack.mk line 11, compact. Extraction of the primary archive with `tar --checkpoint=2048 --checkpoint-action=sleep=1 -xzpf`, before compact sealing.|Charged burst|
|7|`retire-reviews`|Q disposal, after replay verification. final-retire.mk line 34 called dispose.mk reviews. Line 10 was recursive removal of the disposable compact C replay copy.|Charged burst|

For 3 the archived interrupted plan compares byte for byte with the later plan. The digest of the first command alone, including its terminating LF, is `0fb1e3c80a78fb766dc6f2fde1624b31f1b9fdd8611d1af7167a4bb2f3d72be2`. The outer transcript does not contain the redirected job output.

## Decision readings

All byte counts are decimal. The capacity was 1023116574720. Btrfs sysfs reported logical DUP metadata capacity 25769803776, block group tree enabled, global reserve 536870912 held of 536870912, five device counters totaling zero and no exclusive operation. Detailed balance progress and per-group usage are unknown. U49 denotes 52614397952 device bytes unallocated with data capacity 918895460352. U48 denotes 51540656128 with data capacity 919969202176. Both are below the 53687091200 target. Data and metadata headroom subtract all charges, including occupancy, once from their own logical capacity.

|Key|Device slack|Metadata occupied, previous → decision|Charged, previous → decision|Charge change|Metadata headroom|Data used at decision|Data charged|Data headroom|
|---|---|---|---|---:|---:|---:|---:|---:|
|1|U49|16568598528 → 16568598528|20235304960 → 21794275328|+1558970368|3975528448|866266759168|866404093952|52491366400|
|P|U49|unknown → 16570449920|unknown → 21503967232|unknown|4265836544|865987940352|866141618176|52753842176|
|2|U49|16618258432 → 16614866944|18067619840 → 22166421504|+4098801664|3603382272|867990384640|868387868672|50507591680|
|3|U49|16628056064 → 16642490368|17267605504 → 22609674240|+5342068736|3160129536|870459248640|870705950720|48189509632|
|4|U49|16643407872 → 16645849088|17188995072 → 21743681536|+4554686464|4026122240|872018116608|872219750400|46675709952|
|5|U49 → U48|16674291712 → 16678174720|17408753664 → 17242030080|−166723584|8527773696|873694834688|873695084544|46274117632|
|6|U48|16657940480 → 16657940480|19503972352 → 21846540288|+2342567936|3923263488|873060397056|873218445312|46750756864|
|7|U48|16695705600 → 16675061760|17240244224 → 22958637056|+5718392832|2811166720|873908531200|873908723712|46060478464|

Read the predicates in GD41 order in [storage_limits.h](../../../verification/storage_limits.h) at Q. Accounting, reserve, device, absolute 2147483648 metadata headroom and counter checks passed. No occupied increment reached 2147483648. The readings support three distinct decisions.

* **Charged burst** requires an increase of at least 2147483648 with at most 4294967296 remaining. Rows 2, 3, 4, 6 and 7 met both conditions. They would also fail the later below-target headroom test. Occupancy actually fell in 2 and 7.
* **Metadata headroom** below the 50 GiB device target requires at least 4294967296 after charges. Row 1 fell short by 319438848 with a smaller charge increase. P fell short by 29130752 on its only reading. No prior sample exists for a burst decision on P.
* **Device slack** below target cannot fall between samples. Row 5 lost 1073741824 as allocated data rose by the same amount. Metadata headroom exceeded 4 GiB and recent some PSI was 1.44%. The 0.53% some and 0.33% full values in the [GD41 account](../gd41/storage.md) describe the later reassessment. No writer can be identified from filesystem-wide counters alone.

### Freshness and pressure

Times are Linux CLOCK_MONOTONIC whole seconds recorded before each I/O PSI read. Values give admission, previous and decision samples on the same campaign boot. Decisions used new readings. The preceding sample was five recorded seconds earlier in each launched case. Exact age within a measurement, time spent collecting counters and wall-clock signal delivery are unknown. P has one observation and no supervision interval. Some and full are percentages over 10/60/300 seconds. Totals and differences from the preceding sample are microseconds, some/full.

|Key|First / previous / decision|Pressure samples|Some|Full|Totals|Interval|
|---|---|---:|---|---|---|---|
|1|90128 / 90148 / 90153|6|0/0/0|0/0/0|315719091/191506125|7747/2655|
|P|91542 / — / 91542|1|0.09/0.09/0.05|0.07/0.06/0.04|317827762/192983598|—|
|2|93735 / 93755 / 93760|6|0.18/0.05/0.04|0.18/0.04/0.02|320233943/194589965|50646/37748|
|3|97270 / 97363 / 97368|21|2.60/0.51/0.10|0.18/0.03/0|324917071/197648267|436511/46522|
|4|97931 / 97931 / 97936|2|0.54/0.93/0.38|0.38/0.78/0.29|327297513/199318741|56226/38206|
|5|98041 / 98217 / 98222|38|1.44/0.44/0.33|0.90/0.30/0.23|328679414/200373687|193299/130203|
|6|98548 / 98567 / 98572|6|0.10/0.15/0.21|0.07/0.12/0.15|329886721/201372520|18161/13117|
|7|99052 / 99052 / 99057|2|0.59/0.18/0.17|0.41/0.13/0.12|331732637/202911776|71947/68411|

The [pressure reader](../../../verification/storage_pressure.h) returns false for an acquired reading that fails admission. This explains `measured=0` in all seven stops. The explicit decisions and populated sidecars distinguish them from missing telemetry. No recent some value reached 10%. No record indicates a counter reset, privilege failure, unknown accounting or conflicting exclusive operation.

### Available bytes, status and descendants

The guard required a 66 GiB reserve (70866960384 bytes), the entire budget and an additional 1 GiB at admission. After launch the limit is start minus budget. The running low from statvfs includes the starting value. The instantaneous available value at the pressure decision is unknown. The final column of available bytes is a separate reading after drain. Every low and final sample exceeds its phase limit. Existing data headroom also exceeded the full budget plus the reaction allowance and any increase in available space indicated by these records. The exact remaining forecast passed to the pressure reader is unknown.

|Key|Budget GiB|Start|Phase limit|Low at stop|Final available|Polls / largest gap ns|Leader exit / signal|Adopted outcomes|
|---|---:|---:|---:|---:|---:|---|---|---|
|1|3|105254834176|102033608704|105242050560|105242050560|247 / 110033126|2 / 0|8, seven signal 15 and one exit 0|
|P|12|105520869376|—|—|—|—|No child|None|
|2|12|103183409152|90298507264|103183409152|103518425088|247 / 110694636|−1 / 15|14 signal 15|
|3|12|100717432832|87832530944|100673024000|101049561088|982 / 113473906|−1 / 15|7 signal 15|
|4|6|99506802688|93064351744|99490693120|99490693120|51 / 101239664|−1 / 15|4 signal 15|
|5|6|98966188032|92523737088|97813975040|97813975040|1815 / 103399237|−1 / 15|2 signal 15|
|6|6|98448412672|92005961728|98448412672|98448412672|247 / 102972293|−1 / 15|1 signal 15|
|7|2|96750493696|94603010048|96749842432|97600278528|51 / 101110274|−1 / 15|0|

For each launched interruption the log shows incoming signal 0, orphan 0, grace 0, auxiliary 0 and reaped 1 at the first stop, then `stop=1`, `drained=1`, `phase_status=125`, `cleanup=inspect` and zero automatic removals. The guard requested TERM. A leader exit field of −1 records signal termination. In 1 Make instead returned 2. Adoption counts cover processes reaped directly by the subreaper, excluding those reaped by intermediate parents. A zero in 7 does not mean that Make ran no child. B and X also have explicit launcher results of guard 125 and complete 0. P records the same launcher result and a prelaunch refusal, with no scratch, child, capture streams, drain or completion record. A full seven-file receipt is unavailable for P.

At Q [supervise](../../../verification/storage_guard.c) starts its clocks immediately before fork, sleeps nominally 100 ms, rejects poll gaps over 250 ms and supplementary ages over six seconds, and requests a new pressure sample after about 4.9 seconds or on normal drain. No recorded gap crossed that limit. The first age clock excludes setup after admission. Timing checks precede the pressure call, so a slow final call has no later poll to bound it. Once stopping, the supervisor keeps checking available space but skips new pressure calls. The last refusal therefore supplies no post-drain allocation measurement. No late success from a stopped command was used.

## Retention and recovery

Each retry below had a new admission, leader and guard 0, no signal, no stop and a completed drain. The numeric pair records the new monotonic admission second and metadata charge in bytes. The [original deadlines and denominators](../gd41/preflight.md) remained in force. No historical command was re-executed for this review.

|Key|Retained diagnostics and classification|Retry and outcome|
|---|---|---|
|1|Terminated Make jobs and wait errors in the mixed development log. The guard stop precedes the Make failure. No separate raw streams.| `devdeps2` 90212 / 17889411072 completed through the GD40 regression and status. Development only.|
|P|The pressure sidecar resolves the generic refusal message. Launch, start, result and log survive.| `A-pre-8QatKn` 91552 / 17126670336 ran the requested preflight after the reported flush. All E roots were superseded after the receipt correction.|
|2|Captured Make termination messages at pre.mk line 9. The B-stop archive, modes and 363 file hashes identify the interrupted build. No mandatory gate had started on B.| `B-inputs-66Pna1` 93790 / 17171185664 used a fresh build directory and extra.mk inputs with three jobs for preparation. The 294 and 1433 input checks, four exports and diagnostics passed.|
|3|Both captured runner streams are empty. The interrupted plan and redirected rebound log survive in X-stop with 607 file hashes. Six Make jobs report termination, including both GD40 and GD41 checkers.| `X-aliases-ibFcSq` 97423 / 17201692672 followed fresh three-job prerequisite preparation. The complete six-job first command and all seven remaining rows passed.|
|4|Original Make recipe, 3318 interrupted file hashes, modes, statuses through GD40 and empty GD41 status survive. The two A tar manifests agree. The tar copies have since been retired.| `stage2` 97953 / 17192517632 restarted A, B and C in fresh staging with flushes and one-second pauses per 2048 tar records. `stage-final` checked the streams again.|
|5|Archive comparison passed before the interruption. B replay reports termination. The partial inventory has 7368 file hashes and 3752 selected archive entries. The separate unfinished-tests archive is empty. Neither A nor B gives a completed retry result.| `partial-primary` saved evidence and checked the sealed tree. `primary-again` 98258 / 17206902784 compared the archive again and restarted all writable copies from A.|
|6|Terminated extraction. The compact-stopped archive, modes and 3386 hashes preserve the partial tree. No sealed compact result from this launch.| `compact-recovery` saved the partial extraction. `compact-again` 98600 / 17210114048 added a filesystem flush at each 2048-record pause on both extractions, then completed reconstruction and replay.|
|7|The disposal log records the interrupted C removal after preservation, archive checks and replay. A partially removed copy cannot serve as a fresh replay. Guard removal accounting excludes the command's own deletions.| `retire-reviews-2` 99092 / 17450467328 rechecked retained evidence and the remaining sealed trees, then finished disposal in batches of at most 850 regular files with flushes and 0.3-second pauses. Count the original reclaim.6 allocation once.|

The local review rechecked the available B and X stop and retry receipts, the E retry receipt, B-stop, X-stop, compact-stopped and both partial replay archive digests, and the eight surviving stage-stop file entries. The ninth stage-stop entry is the retired A tar. Its recorded digest equals the successful A tar digest. These comparisons preserve the distinction between retained bytes, retired copies and incomplete work.

## Qualification boundary

The [27 GD41 mandatory rows](../gd41/gates.tsv) have 27 separate successful first attempts on Q. All seven hashes per attempt matched the retained files. All leaders and guards returned 0, with no signal, no stop, zero adopted processes and complete drain. The largest recorded gap was 112170349 ns. No interrupted support phase, synthetic control, safety reporter or release reporter supplies a mandatory row.

The [21 GD40 stops](../gd41/stops.md) remain historical interruptions. The [GD40 C ninth gate](../gd41/historical.md) retains partial historical support. Its successful direct transcript and the later assembled row cannot authenticate the complete original launch context. The overwritten and reconstructed interrupted transcript remains excluded. The subsequent isolated run on `c21adaa9503f70f2cecfbd47be5779caa1df680c` has matching retained hashes, child and guard 0, complete drain and 1329 samples. It and the later capture pilot are separate corroboration. Neither repairs the old provenance nor counts toward GD41. No physical or external signoff follows from this review.

## GD42 timing correction

Two isolated Fil-C tests advanced only the clock seen by a test copy of the guard. A seven-second jump after the initial log sync and a 300 ms jump during the final pressure measurement each returned success with the old timing logic. These are reproducible coverage gaps. There is no evidence that either delay occurred during a GD41 gate.

The [updated supervisor](../../../verification/storage_guard.c) starts the clock before the admission space reading, checks it immediately before fork and checks again when each pressure call returns. The next space check still measures from the preceding space check. The 250 ms gap and six-second age limits remain unchanged. The final isolated test recorded a 7006956609 ns admission interval and refused before the child ran. In the second case the child ran and exited 0, drain completed, the gap reached 300532697 ns and the guard returned 125 with a timing failure. The enclosing guard recorded 82 samples, maximum gap 101140761 ns, and completed successfully.

The [process tests](../../../verification/storage_guard_test.c) also exercise a second hard link to a regular scratch file. The GD41 table mentioned extra links but its 17 named process cases exercised a symbolic link and no explicit hard-link rejection. All 18 current process cases, both clock tests and the existing boundary and collision checks passed in the isolated build. This is local guard evidence only.

A third reproduction placed a 320 ms delay across two polls. The old end-to-end timestamps saw only 200415780 ns and accepted. The new guard bounds the interval from immediately **before** the earlier space measurement through completion of the next one. The first mock still depended on the scheduling of the child and an intervening clock call. The corrected harness defers the first reap in the test process so that two polls must occur. In the final development run the three exaggerated delays measured 7008276442, 300867602 and 320247362 ns. All three produced 125. The latter two retained child 0, a guard stop and complete drain. These are synthetic timings. See [the actual storage campaign](storage.md) for real gaps.
