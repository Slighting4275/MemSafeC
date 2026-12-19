# Borrowing solver and memory

Independent GD10 and GD11 release builds used Fil-C 0.687 with the same project flags on an Intel Core Ultra 9 288V. The checked frontend workload in verification/gd8_scale.c shifts one reference per field around a loop. Each pinned series warms up both tools and alternates nine measured pairs. CPU milliseconds below are within-process measurements. [CPU 3](scale3.tsv) and [CPU 7](scale7.tsv) include min, median, maximum, interquartile range, ratio and percentage. The archive retains whole-process elapsed time, CPU, peak RSS, executable identities, processor description and sampled load under build/final. Other validation and desktop activity shared this machine. Small percentage changes on short runs should be interpreted cautiously.

| Holders | CPU 3 parent | CPU 3 candidate | CPU 7 parent | CPU 7 candidate |
|---:|---:|---:|---:|---:|
|1|0.785|0.818|1.407|1.491|
|2|0.827|0.853|1.119|1.216|
|4|1.048|1.024|1.717|1.694|
|8|1.592|1.638|2.592|2.558|
|16|2.891|2.968|4.381|4.324|
|32|7.221|7.080|10.276|10.784|
|64|19.348|18.771|27.680|27.533|
|128|58.862|55.570|87.198|84.114|
|256|236.673|214.420|348.793|334.211|
|512|1118.567|962.984|1512.621|1408.314|
|1024|5627.706|5073.864|8171.612|7136.537|

At 1,024 the median reductions were 9.84% and 12.67%. The 2× goal was missed. Paired process peak RSS in KiB was 235072 to 216744 on CPU 3 and 212272 to 204532 on CPU 7. The instrumented 2,048-holder runs below reverse order on repetition. Two pairs per CPU provide a scale check only. RSS covers the sweep from 1 through 2,048.

|CPU and order|GD10 ms|GD11 ms|GD10 KiB|GD11 KiB|
|---|---:|---:|---:|---:|
|3 parent first|43159.507|30016.312|327560|339736|
|3 candidate first|36413.142|29051.485|352652|352604|
|7 candidate first|54114.007|50585.549|289752|284844|
|7 parent first|53842.877|45428.456|291352|290808|

On CPU 3 ring-4-16-4-2 measured 4.654 to 4.591 ms. Construction measured 5.684 to 5.645 and destruction 1.705 to 1.633 ms. See the corresponding ring and agg tables for both processors.

## Why exchange is equivalent

Consider the projection of each state onto the first H loan rows and their invalidation records. The allocations for the distinct nonempty bitsets are disjoint, arena-owned and equal in width. The solver has no references into those payloads surviving a transfer. On output change, exchange only the words pointers of matching rows and copy invalid, arena cause, span and message. Induct over the row prefix. Each processed output has the former scratch value, unprocessed outputs retain their prior values and the exchange permutes the allocations. Widths, diagnostic order, root cache, extra frozen argument rows and allocation ownership stay unchanged. Before every subsequent transfer and before diagnostic replay the full scratch prefix is reloaded. No predecessor reads scratch. Unchanged outputs and ancestry-growth refresh use identical branches. Induction on scheduled transfers therefore gives identical logical outputs and termination on every input satisfying the same representation contracts, including replacement, kills and weak copies. The argument does not assume a union-only block transfer.

With W words per row the changed output costs O(H) pointer exchanges plus metadata instead of O(HW) word copies. Input loads, dense joins and worst-case equality remain O(HW). Block storage remains O(blocks × H × W) plus scratch and metadata. The 1,024-holder run still has 1,026 rounds, 3,077 transfers and joins, 1,027 skips, 375,787,856 joined words and 3,161,097 changed join words. The loop still propagates one additional field per iteration. No reduction in compared words was measured.

| 1,024-holder movement | GD10 words | GD11 words | GD10 already equal | GD11 already equal |
|---|---:|---:|---:|---:|
|Transfer input|375787856|375787856|365780494|365731450|
|Changed output|375543600|0|371853604|0|
|Diagnostic replay|488512|488512|435899|435899|
|Total|751819968|376276368|738069997|366167349|

[Before](movement10.log) and [after](movement11.log) count logical word assignments in state copies. The old scratch contents differ after exchange, which changes the equal-word count on reload. Total copies fell 49.95%, below 75%. This excludes pointer traffic, transfer-local writes and physical cache effects. At width 1,024 the input sets held 3,161,097 set bits out of 29,483,136 positions. [Compiler arena](memory.log) requests remained 152,190 totaling 51,968,362 bytes with a measured peak of 28,550,928 arena bytes. [Phase counters](phases.log) for gd11.sc distinguish frontend and LIR activity. They do not separately attribute every nested allocation, Fil-C overhead or OS memory. There is no consistent large-run RSS improvement.
