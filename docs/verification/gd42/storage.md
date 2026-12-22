# Z · Storage and preservation

[Policy](../../STORAGE.md) · [Eight historical events and timing correction](stops.md) · [Phase readings](storage.tsv) · [File allocations retired](retired.tsv)

## Opening assessment

At 05:14:27 UTC on 22 December 2026 the development, evidence, qualification and private TMPDIR paths shared encrypted single-device Btrfs, zstd level 1. Capacity 1,023,116,574,720 B (952.85 GiB), statfs available 103,713,665,024 B. The independent tmpfs at /tmp had 16,430,731,264 B available of 16,594,321,408 B. No large staging was assigned there. Device allocation was 971,575,918,592 B, unallocated 51,540,656,128 B (48.00 GiB). Single data used 867,795,144,704 of 919,969,202,176 B. Logical DUP metadata used 16,564,355,072 of 25,769,803,776 B. Logical DUP system used 163,840 of 33,554,432 B. Global reserve 536,870,912 B, zero drawn.

The reading combines df in bytes, mount identity, btrfs filesystem usage -b, device stats, exclusive operation, pressure and fresh guard sidecars. Detailed per-device chunk usage was unavailable to this user. No inference from missing privileged counters. The five reported device errors were zero, exclusive operation none, I/O PSI some and full averages over 10, 60 and 300 seconds zero, cumulative 335,602,598 and 206,120,480 µs. Kernel 6.18.68-2-lts and btrfs-progs 7.3. The earlier 926 failed block-group lookups still invalidate the apparent zeros. Use the supported counters, keep the invalid-group regression and do not infer scrub history or every possible paused operation from the exclusive-operation field.

The opening inventory was partial. A protected unrelated cache subtree made du exit 1 after recording 1,991,151,435,776 B. Multiple references to shared extents explain why attributed file allocations can exceed device size. No historical material was proposed for disposal. A first preservation check stopped with a 361859749 ns sampling gap, child 2, guard 125, complete drain and no reserve breach. The entire repeat succeeded with 434 samples, maximum 101028010 ns.

## Admission

Five percent rounded up gives 48 GiB and twice the previous measured 8.63 GiB peak rounded up gives 18 GiB. Keep the 64 GiB floor plus 2 GiB for concurrent activity and 1 GiB further reaction margin. Forecast 28 GiB simultaneous growth, allowing 3 development, 14 qualification, 7 review including 3 retained evidence, and 4 for recovery. The 95 GiB opening requirement fits narrowly. Each phase rechecks its remaining allocation and reserve. The twelve GiB per-command qualification allowance is additional to the then-current footprint. Distinct campaigns and review reconstructions run sequentially.

Device unallocated began below the separate 50 GiB target. This activates stricter admission and monitoring. Require stable slack during the phase, charged data room for remaining budget plus margin, 4 GiB charged metadata room, no unsafe increase in occupation or charge, a fully held global reserve, usable telemetry, no device errors or conflicting exclusive operation and acceptable PSI. The target miss remains visible. There was no privileged intervention. Space polls normally sleep 100 ms with a 250 ms upper bound on accepted observation intervals. Supplementary measurements run at admission, roughly 4.9 seconds apart and at drain with a six-second age bound. Pressure can change between samples. These observations cannot continuously attribute physical use to a particular writer.

The record retains separate start, minimum and final availability for each phase, child and guard outcomes, adoption and drain. A distinct failed attempt never supplies a completed mandatory row. Synthetic process, time and telemetry cases have their own logs. See [the review](review.md) for the corrected intervals. No earlier capture is retroactively upgraded.

## GD42 incident register

The nonzero outcomes in the phase table include expected proof refusals, unsupported runs and deliberate negative tests. Count genuine stops separately. All phases below used the 66 GiB reserve. A minimum in bytes is the sampled value for that **individual** command. Each stopped group drained fully. The recorded child result and signal are separate from guard 125.

|Phase|Last supportive evidence and interrupted result|Disposition|
|---|---|---|
|Opening preservation|361.860 ms gap, child 2. No demonstrated pressure trigger. Minimum 103711731712.|Repeat full preservation. No credit for the interrupted hashes.|
|A-focused-I4jveX|Metadata charge 18,219,253,760 → 22,023,127,040 with only 3,746,676,736 B remaining. Metadata burst. Minimum 102732128256. Leader TERM and 12 adopted children TERM.|Sealed partial build evidence, checked prerequisites, complete focused repeat A-focused-7QJBBv, 2,312 samples and 111.829 ms maximum.|
|T-test-Uj4NJu|Charge 20,821,704,704 → 22,446,981,120. Insufficient charged headroom below target. Minimum 98461704192. Leader TERM, two adopted, one TERM and one 143.|Preserved hashes, modes, test material and both streams. Recreated the build with checked native and saved inputs. T-test-xNnLP9 completed, 15,423 samples, Make 2 with zero actual failures.|
|primary-audit|Device allocation grew 1 GiB. Slack 48 → 47 GiB while below target. Minimum 94691151872. Leader and one adopted child TERM.|Retain all 8,896 partial file hashes and modes. Retain the one nonmatching C graph fragment separately, with all other bytes established by the full sealed inventory. Fully repeat extraction, reconstruction and replay under primary-repeat.|
|compact-audit|Device allocation grew again. Slack 47 → 46 GiB. Minimum 92554334208. Leader TERM, two adopted, one TERM and one 83.|The stream had reconstructed, but A replay was interrupted. Seal the partial evidence, then repeat the extraction from scratch.|
|compact-repeat|Charge 20,665,221,120 → 22,547,595,264. Below-target rule requires 4 GiB headroom. Minimum 92431454208. Leader 2, four adopted.|Interrupted B replay. Check the unchanged sealed tree, hashes and mode inventory. Preserve all partial outputs. Rebuild the canonical stream again. Restart every writable copy including A in compact-again.|

Neither decrease in unallocated device space identifies which writer caused it. Fresh filesystem usage and pressure readings at both transitions showed headroom in existing allocations, full reserve, no concurrent exclusive operation and zero device errors. The compact retry's last PSI some over ten seconds was 4.99%, below the 10% pressure threshold. The charged metadata shortage independently required refusal. No timeout or safety threshold was changed. Hardware staging failed its first content comparison independently of storage and was repeated after [reconciliation](validation.md). No interrupted attempt supplied any of the 27 accepted mandatory gates.

## Closing cutoff

The closing reading at 08:12:28 UTC on 22 December 2026 used the same devices and tools as opening. File allocation figures exclude the final few report edits, Git metadata and the patch of the final evidence commit.

|Measure|Opening B|Closing B|
|---|---:|---:|
|Capacity|1,023,116,574,720|1,023,116,574,720|
|Available|103,713,665,024|101,397,110,784|
|Device allocated|971,575,918,592|973,723,402,240|
|Device unallocated|51,540,656,128|49,393,172,480|
|Data allocation|919,969,202,176|922,116,685,824|
|Data used|867,795,144,704|870,111,698,944|
|Metadata logical allocation DUP|25,769,803,776|25,769,803,776|
|Metadata logical used DUP|16,564,355,072|16,574,300,160|
|System logical allocation DUP|33,554,432|33,554,432|
|System logical used DUP|163,840|163,840|
|Global reserve held|536,870,912|536,870,912|
|Global reserve drawn|0|0|
|Separate tmpfs available|16,430,731,264|16,409,886,720|

* Available moved from 96.59 to 94.43 GiB with sampled minimum 92,169,113,600 B (85.84 GiB). Additional sampled peak 11,544,551,424 B (10.75 GiB), below the 28 GiB forecast. The calculated double-peak term rounds up to 22 GiB. The protected 66 GiB still dominates. Filesystem-wide net consumption 2,316,554,240 B (2.16 GiB). Device unallocated fell from 48 to 46 GiB. It remains below target.
* [171 supervised records](storage.tsv) list path relative to the private root, phase status, start, minimum and final bytes. The last line reports the protected reserve, lowest sample and increase from opening. Six real interruptions including the historical recheck, zero real preflight refusals, zero mandatory interruptions. Outside the timing controls the only observed gap above 250 ms was the interrupted opening recheck. All mandatory gaps were below 116 ms. Interruptions identify intervals where the supervisor cannot guarantee continuous observation. The guard observes the foreground group and adopted descendants until drain, without a claim of monitoring unrelated writers. It cannot preclude an unobserved excursion between samples.
* The 2,278 supplementary readings include peak recent some 9.17% and full 9.02%. Closing I/O averages over 10/60/300 seconds were some 0.04/1.92/1.21% and full 0.03/1.89/1.15%, cumulative 356,171,588 and 221,937,387 µs. All device errors remained zero and exclusive operation none. The second partial inventory recorded 1,993,521,090,560 B and the same unrelated inaccessible subtree.
* [14 retirement groups](retired.tsv) total 45,775,380,480 file-allocation bytes (42.63 GiB). They include stopped copies after separate preservation, stage streams, development and extracted builds, writable replays, verified archives' working copies, temporary lists and retained copies of interrupted compilation remnants. The sum covers different times and shared extents. Physical recovery cannot be inferred from it. Filesystem compression, extent sharing and concurrent writes also affect the net figure.
* The private root occupies 2,324,824,064 attributed bytes (2.17 GiB). The one new permanent worktree occupies 46,637,056 B at cutoff. The disposable A worktree and all new disposable qualification directories were retired. No identified disposable space remains. Retain the private original receipts and streams, immutable inputs, guard logs and pressure sidecars, all partial diagnostics and their inventories, nondeterministic outputs, local packages, architecture reviews and comparison manifests. Recheck [receipt digests](receipts.sha256), each referenced manifest and [package digests](packages.sha256) from the private root before reuse. Keep private material outside Git.
* The final checks reverified 5,774 original files, 23,797 snapshot hashes, original index, status including untracked files, staged and unstaged binary patches, full modes, types and symlinks. The 20 approved sharing destinations and 12 canonical paths matched hashes and the recorded extent inventory. The privacy hook and delegated checker retained their identities. GD41 patch, receipt and package manifests and historical protection records matched. Historical files modified or removed by this work **zero**. No maintenance performed.

**Next admission requires a fresh assessment.** Closing available space is about 0.57 GiB short of 66 + 28 + 1 GiB for another full forecast. Do not assume admission, reduce the reserve, repeat optimistic historical figures or automatically reclaim existing work. If additional capacity is needed, inventory candidate paths and seek owner approval separately.
