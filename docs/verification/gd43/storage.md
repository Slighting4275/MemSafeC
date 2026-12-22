# X · Storage and preservation

[Permanent policy](../../STORAGE.md) · [Supervised phases](storage.tsv) · [Retired file allocations](retired.tsv) · [Reproduction](preflight.md)

This is the initial cutoff. The [later assessment and recovery](qualification/storage.md) records separate preflights, the limited extent-sharing approval, the interrupted operations and the admitted qualification.

## Admission and measurements

On 22 December 2026 development, evidence, build output and the private TMPDIR shared one encrypted, single-device Btrfs filesystem with zstd compression. At the first read at 08:47:45 UTC capacity was 1,023,116,574,720 B and statfs available 101,395,410,944 B. The separate /tmp tmpfs had 16,385,269,760 of 16,594,321,408 B available. No bulk output was directed there. The second recorded opening reading at 08:54:03 UTC gave 101,391,917,056 B available and 29,129,182 free blocks at 4,096 B. No unrelated heavy writer was identified. The prior GD42 checkout and private inventory had no approved remaining disposal. No space from them was budgeted.

Keep 66 GiB. The underlying floor is the greatest of 64 GiB, 48 GiB for five percent rounded up and 22 GiB for twice the last comparable 10.75 GiB peak rounded up. The 2 GiB concurrent activity allowance stays. The unchanged 28 GiB forecast covers 3 GiB development, 14 qualification, 7 review including retained evidence and 4 recovery. The extra reaction margin of 1 GiB makes **102,005,473,280 B** the minimum campaign availability. The preferred target is 105 GiB. Neither includes an addition for device-unallocated space.

|Full preflight|Available B|Shortfall B|Result|
|---|---:|---:|---|
|Opening|101391917056|613556224|Refused before launch|
|Exact implementation|101114015744|891457536|Refused before launch|
|Closing|101322407936|683065344|Refused before launch|

The guard refused the full operation. No allocation or child receipt from a full campaign followed. Individual development work used separate smaller scopes, including 1 GiB for inspections and a worktree, 3 for source reproduction, 5 for the independent incremental trial and the historical 12 GiB per support invocation for focused replay. Each is independently useful without any other gate. None was used to assemble a partial mandatory gate.

On Linux 6.18.68-2-lts with btrfs-progs 7.3, device-unallocated space was below the separate 50 GiB health target. Keep the stricter rules for that state. Require no drop in device-unallocated space, charged data headroom for the remaining budget plus margin, at least 4 GiB charged metadata headroom, fully held global reserve, sane device and operation readings and recent some I/O pressure below 10%. The global reserve is internal to Btrfs. It cannot be spent as application budget. Space was sampled nominally every 100 ms with a 250 ms maximum accepted gap. Supplementary readings come at admission, roughly 4.9 seconds apart and at drain with a six-second bound. Gaps between separately supervised commands are unobserved. Timing and telemetry regression cases are synthetic.

Measurements used statfs, filesystem usage in bytes, sysfs, device statistics and Linux I/O pressure. Detailed per-device chunk information and balance state were inaccessible as an ordinary user. Exclusive-operation status alone cannot establish all background state. The historical 926 failed block-group lookups with block_group_tree still rule out using list-chunks zero utilization as evidence. The [guard tests](../../../verification/storage.mk) preserve this rejection. No elevated investigation or filesystem maintenance.

## The six GD42 interruptions

Checked the original guard tails, pressure histories and support launch records against the [GD42 register](../gd42/storage.md) and [per-phase samples](../gd42/storage.tsv). The first operation used the preceding preservation plan. The build and archive subjects use 0f32304ed5cd7a5d50ab06d7a7c7b5083268b957. Every row had guard 125, group termination, complete drain and inspection rather than automatic retirement. Minimum refers to available bytes during that individual command. PSI is the last recorded some ten-second average in percent. No triggered stop proves filesystem exhaustion or identifies a particular concurrent writer.

|Attempt, action, budget GiB|Minimum B, PSI|Trigger and leader outcome|Retained evidence and disposition|
|---|---|---|---|
|preserve, GD41 preserve.mk all, 1|103711731712, 0.66|361.860 ms gap over 250 ms. Leader 2, no adopted children.|Timing interruption. No partial credit. Full preserve2 passed.|
|A-focused-I4jveX, historical focused make -j6 through GD42 and scope entry, 12|102732128256, 0.47|Charged metadata 18219253760 → 22023127040, headroom 3746676736 B. Leader and 12 children TERM.|Seal partial build, verify prerequisites, complete A-focused-7QJBBv.|
|T-test-Uj4NJu, make test, 12|98461704192, 3.48|Charge 20821704704 → 22446981120. Leader TERM, adopted TERM and exit 143.|Keep both streams, hashes, modes and test material. Rebuild with checked native and saved inputs. Complete T-test-xNnLP9, unsupported only.|
|primary-audit, pack.mk check-primary, 6|94691151872, 0.01|Device-unallocated 48 → 47 GiB during extraction. Leader and one child TERM.|8,896 partial hashes and modes, one unmatched graph fragment segregated. Full primary-repeat.|
|compact-audit, pack.mk check-compact, 6|92554334208, 0.50|47 → 46 GiB during A replay. Leader TERM, adopted TERM and 83.|Keep partial reconstruction and logs. Repeat extraction and replay.|
|compact-repeat, same target, 6|92431454208, 4.99|Charge 20665221120 → 22547595264 during B. Leader 2, four adopted TERM.|Recheck sealed layout. Rebuild canonical stream and restart all copies in compact-again.|

Three charged metadata stops, two device allocation stops and one timing stop. None triggered on PSI. All six were outside the **27 mandatory completed gates**. The hardware excerpt comparison was a separate content issue. Preserve [GD41's seven interruptions plus one refusal](../gd42/stops.md), [GD40’s 21](../gd41/stops.md) and the [original extraction C ninth-gate limitation](../gd41/historical.md) despite later corroboration.

## GD43 cutoff

An actual stop occurred on the separate **retire-A** operation. The clean checkout had passed its support checks, retained its results and matched the source and mode inventories. The 1 GiB supervised temporary worktree removal started at 100,649,074,688 B available. The Git child finished with exit 0, no signal, no descendants and complete drain. At post-reap the guard returned 125 on a **metadata burst**. Six samples, maximum gap 100,244,445 ns. Availability ended at 100,847,730,688 B. No device-unallocated drop, PSI trigger, device error or global reserve use. The timing flag indicated a valid observation.

Charged metadata rose from 17,286,660,096 to 22,248,210,432 B. The 4,961,550,336 B rise exceeded 2 GiB and left only 3,521,593,344 B of the logical DUP allocation. This met the [burst rule](../../../verification/storage_limits.h). Actual occupied metadata **fell** by 3,883,008 B. Transient charge and occupied usage are distinct. No specific writer can be identified from the aggregate. The stopped attempt remains stopped, with both original log and pressure sidecar hashed. No repeated removal or successful retirement receipt is claimed for A. A and its Git registration were independently absent. A guarded reinspection 33 seconds later matched the issued and retained A evidence with charge back to 17,279,090,688 B. Subsequent verified disposable trees use the previous paced procedure, batches of up to 850 files under one guard per tree with synchronization between batches.

[Sanitized stop measurements](retire-A.txt) and [private log digests](retire-A.stop.sha256) identify the interrupted cleanup. The supervisor remained unchanged. The initially verified GD42 binary was d072bd41ea41983238fa33a3c38a64a5b21643736bbaba2f2fe96812debc8bd7. The strict rebuild used for the committed subject was f5d81c9bd5d03b77128051afbd224c8c4f4f7abb680d5a1d02f77c060198f467. Guard regressions passed, including negative process and timing cases. Different ELF hashes do not entail different policy. No denied phase was rerun with a reduced forecast or weaker supervision.

The read-only recovery proposal is to resample after unrelated activity has subsided. Check statfs, device allocation, charge, reserve, errors, pressure and exclusive operations together and use the existing preflight again with a new log. Prefer at least 105 GiB available with device-unallocated above 50 GiB. If the threshold still fails, retain the blocked state pending additional capacity. No historical archive, worktree, snapshot, Wine state or cache is identified for deletion. Any proposal to remove specific material would need independent evidence and separate approval.

### Closing measurements and preservation

The cutoff was 09:57:22 UTC on 22 December 2026 after the last preflight and prior to the last documentation edits, Git metadata and final patch capture. The first observation supplies the baseline for deltas. The later opening snapshot independently records block counts.

|Metric|Opening|Cutoff|
|---|---:|---:|
|Available, bytes|101395410944|101322407936|
|Available, GiB|94.4318|94.3638|
|Free blocks of 4096 B, second opening reading|29129182|29111356|
|Device allocated, bytes|973723402240|973723402240|
|Device unallocated, bytes|49393172480|49393172480|
|Single data used of 922116685824 B|870113398784|870186401792|
|DUP logical metadata used of 25769803776 B|16574693376|16576430080|
|DUP logical system used of 33554432 B|163840|163840|
|Global reserve used of 536870912 B|0|0|
|Write, read, flush, corruption, generation errors|0 each|0 each|
|Exclusive operation|none|none|
|PSI some 10/60/300 s %, cumulative µs|0/0/0, 357120477|0/0.02/0.04, 361402470|
|PSI full 10/60/300 s %, cumulative µs|0/0/0, 222785849|0/0.01/0.03, 225613234|
|Separate tmpfs available, bytes|16385269760|16439222272|

Read storage.tsv as phase, guard return, start, sampled minimum and end available bytes. Across 55 supervised outer commands the lowest reading was 100,646,580,224 B (93.7344 GiB) during A focused verification. The sampled peak increase over the initial reading was 748,830,720 B (0.6974 GiB). The largest reported sampling gap was 137,432,438 ns. There were 545 pressure records with maximum some avg10 of 1.68%. Four expected exits 86, one interrupted cleanup and 50 successes. Three full-campaign refusals had no launched child and are accounted separately above. No mandatory gates started.

The decrease in filesystem availability was 73,003,008 B. At cutoff the one new permanent development checkout occupied 47,058,944 B by du and the private evidence root occupied 60,137,472 B. The three qualification layouts have been retired. The cumulative allocation estimate of 8,332,853,248 B (7.7606 GiB) covers those disposable trees, development output and verified pacing lists. It includes A whose removal was checked separately after the guard stop. Compression, shared extents, concurrent activity and delayed accounting preclude equating this sum or the private and checkout totals with physical recovery. No GD43 disposable tree remains. Retain the empty interrupted inspection directory and unique evidence including all four intentional refusal transcripts.

Both opening and final preservation commands succeeded under the guard. Rechecked 5,774 original checkout hashes, 23,797 historical hashes, the original index, staged and unstaged binary patches, status with untracked entries, names, modes, types and links. Compared the approved extent records for 20 destinations and the 12 distinct canonical archive identities. The hook digests matched before and after. Preserved historical worktrees, archive sharing, sensitive inputs and owner-only evidence. Zero historical files modified or removed by the work. No historical space is counted as reclaimable.
