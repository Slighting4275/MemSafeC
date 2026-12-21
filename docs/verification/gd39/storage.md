# Storage and retrospective · 2026-12-21

[Assessment](report.md) · [Storage policy](../../STORAGE.md) · [Supervised phases](storage.tsv) · [Allocation register](retired.tsv) · [Qualification](validation.md)

## B · Opening assessment

|At entry|Measurement or estimate|
|---|---|
|Filesystem|Btrfs capacity 1,023,116,574,720 bytes (952.85 GiB). Available 110,501,548,032 bytes (102.91 GiB).|
|Profiles|Data single 861,007,261,696 of 963,992,616,960 bytes. Metadata DUP 16,542,531,584 of 25,769,803,776 bytes. Profile figures are before duplication. Detailed per-device information was unavailable to the ordinary user.|
|Reserve|64 GiB, above both the rounded 5% floor of 48 GiB and twice the comparable GD38 9.15 GiB sampled increase. Usable 38.91 GiB before reaction margin.|
|Forecast|3 GiB development, 14 qualification, 7 staging, 4 contingency and retry. Conservative simultaneous 28 GiB. Startup threshold 93 GiB including reaction margin. Fits without historical cleanup.|
|Isolation|One development worktree. One temporary exact detached checkout A. Independent B and C extractions. Separate alias and legacy roots. Overlap only in separate writable trees within the combined forecast. Keep originals until the three-way comparisons and retention checks complete.|
|Guard|Existing strict Fil-C guard, 250 ms sampling. Distinct private log for each supervised phase. Inspect failed runs before clearing any empty new scratch. Keep partial results.|

There were 248 registered worktrees at entry. The preceding development checkout, private evidence and common Git directory reported 45,039,616, 2,471,067,648 and 144,994,304 allocated bytes respectively. The same day's earlier private inventory of 322 historical roots and 3,652,237 distinct files reported 1,889.65 GiB including shared extents. Major categories were executables 1,485.47, review archives 125.60, Wine 113.49, syntax and preprocessing 54.96 and objects 44.59 GiB. GD32 and GD31 validation and GD34 private evidence were the largest roots. These are historical file allocations. They cannot be added to the current physical footprint or credited as reclaimable space.

## Y · Close of qualification

|Measurement|Result|
|---|---|
|Available|Opening 102.91 GiB. Lowest sampled 102,566,416,384 bytes (95.52 GiB). At the post-retention reading before this documentation commit 108,527,276,032 bytes (101.07 GiB).|
|Increment|Opening to low 7,935,131,648 bytes (7.39 GiB) against the 28 GiB forecast. Opening to close about 1.84 GiB net. These are whole-filesystem free-space differences. Overlapping samples are never added.|
|Closing profiles|Data single used 862,981,533,696 bytes. Metadata DUP used 16,551,837,696 bytes. Allocated profile sizes unchanged.|
|Qualification roots|A, B and C together reported 14,115,540,992 allocated bytes (13.15 GiB) at retirement. They are included in the cumulative register below.|
|Temporary material|33,552,543,744 allocated bytes (31.25 GiB) measured across newly created disposable batches and retired after checks. Automatic tool temporaries that disappeared within commands were not separately measurable. No exact exclusive Btrfs recovery claimed.|
|Permanent additions|One development worktree, approximately 43 MiB. Private evidence about 1.76 GiB, including canonical source, both review archives, hardware, raw differences, failed attempts, controls, decisions and reconstruction records.|
|Preservation|249 registered worktrees at close. Zero remaining disposable qualification directories. Zero historical files removed or edited. Zero storage interruptions. No new historical cleanup or deduplication. No further safely reclaimable amount established.|
|Next comparable budget|Allow 28 GiB plus the applicable reserve and 1 GiB reaction margin, currently 93 GiB at startup. Remeasure both profile pressures and forecast before any subsequent campaign.|

The [retirement batches](retired.tsv) give allocated bytes and GiB. Batch 0 covers a temporary control executable and source comparison copy. Batch 1 is probe staging. Batches 2, 4 and 5 are B, C and A staging tar files. Batch 3 is the development build including the incremental trial. Batch 6 covers both restored layouts and their two staging trees. Batch 7 covers B, C and the additional isolated historical extraction. Batches 8 and 9 cover legacy and A. Batch 10 covers the private reporting executables. Retained source, checksums and records permit independent inspection.

Each [phase row](storage.tsv) gives the child exit and byte counts for opening, low and closing free space. The 86 exits in B and C are unmet historical production demands. Private 1 records the intended input refusals. A-gates, T-run and streams include the separately classified nonzero workflows. Newtools records the precommit compiler rejection. No monitor had to terminate a phase.

At entry and close the original follow-up checkout matched 5,774 file hashes, index, status, both patches, types and modes. All 23,797 snapshot hashes matched. The approved 20 archive destinations retained the recorded Btrfs extent accounting. The previous 35.54 GiB deduplication recovery belongs only to the earlier storage operation.

## Z · Retrospective and handoff

|Finding|Decision|
|---|---|
|Production inference|The earlier object expansion is genuinely new. The lexical spelling proof, raw argument recurrence and current-event permissions now share one suffix through resumption. The finite endpoint alone would not establish this.|
|Failed shortcut|The direct K head has the wrong origin and hide for this proof. Reuse only the guards and projections that downstream code reads. Distinguish fresh definition ancestry, retained call span and preserved pending ancestry.|
|Resource rule|Keep indexed separation at 579, explicit rebasing on growth and separate parent authority. Classify empty replacements separately because 577 can change the first pending token.|
|Trust|The shared reader avoids copying GD38. Acceptance still grew by 410 lines. Retain separate generation and review of pinned source transfers. The inventory covers the selected object branches under those transfers. General indirect service effects and every recursive call remain open.|
|Original scope|Zero gross and net eliminations. The object case never disposes a live child argument. [The next smallest implication](acceptance.md#exact-continuation) needs the real 581 iteration and two non-null retirements on the same heap. Use the existing frame and argument rules before extending the representation.|
|Scheduling|Corpus and staging preflight avoided the earlier missing comparison inputs and omitted preprocessed files. Legacy guest diagnostics and split fuzz streams worked. The first safety timeout exposed contention risk. The [updated preflight](preflight.md) separates timed safety from competing verification.|
|Retention|The reserve held. One development checkout sufficed. Keep independent writable roots and raw comparison inputs until reconstruction, then retire the new scratch. Reuse the guard and transcript tools. Keep raw logs private and use short status queries and dashboard links for subsequent review.|

This closes the local investigation. No publication, further milestone or physical qualification is implied.
