# Frontend measurements at 9ce402e

Intel Core Ultra 9 288V, eight logical CPUs, CPU 3 after release validation, Fil-C 0.687 with strict C23 warnings as errors, -O2 -g and debug path mapping. The paired [frontend](frontend-performance.tsv) and [summary](frontend-scaling.tsv) tables give CPU milliseconds, extrema, median, IQR, deltas and observations. One warm-up each followed by nine interleaved pairs alternating first host. The review package retains frontbench.c, series.c, driver.c, extra.c, supporting files and logs. Checked stage includes parsing and analysis. Lowering repeats on resident checked trees with fresh storage. Hashes sample terminators, predecessor counts and event kinds for lowering and function counts for complete runs. Equal observations are a workload check only.

|Size 32|100 lowerings before → after|10 complete checks before → after|Candidate locals / blocks / statements|MIR capacity bytes / arena bytes|
|---|---:|---:|---:|---:|
|Field path|2.095 → 2.104|7.085 → 7.538|5 / 2 / 16|15040 / 576|
|Locals|9.208 → 9.169|25.448 → 25.435|68 / 3 / 201|88224 / 104|
|Branches|11.044 → 11.711|27.604 → 26.927|68 / 99 / 169|294048 / 616|
|Defers|6.668 → 6.360|12.496 → 12.582|68 / 3 / 137|88224 / 1128|
|Expressions|3.741 → 3.657|3.208 → 3.061|36 / 3 / 74|52384 / 104|
|Calls|3.691 → 3.703|3.209 → 3.302|36 / 3 / 42|36512 / 360|
|Loops|6.021 → 5.383|14.944 → 14.533|4 / 99 / 41|164896 / 616|

Peak process RSS across frontend runs was 144656 → 146656 KiB. Capacity sums function records and allocated locals, blocks, statements and predecessor vectors. The second number is the lowering arena counter, excluding standalone heap scratch. No persistent verifier state enters production. Generated cases at 2, 8 and 32 exercise lookup, projection, temporary creation, dispatch and cleanup together. Individual helper costs were not isolated. Per lookup allow linear visible bindings, per projected traversal linear path length plus child evaluation, and per emitted event amortized constant vector insertion excluding payload. Repeated extraction, lexical searches and replicated exit bodies can dominate. Predecessor inversion is now linear including geometric growth. The two size-32 increases above 5% reversed on CPU 7 (field check −2.33%, branch lowering −0.34%, while other cores ran qualification). No consistent regression established. Raw secondary runs are final-perf.log and final-matrix.log.

The 4-function, 16-leaf ring measured 4.651 → 4.635 ms (IQR 0.195 → 0.180), versus historical 102.646 → 4.549. Both sides retain five rounds, 576 returns, 1152 writes and exits each, 576 reads and 8640 path-relative extras. Summary matrix peak RSS was 47136 → 45528 KiB. Single exploratory candidate widths 32, 64 and 128 took 14.270, 47.970 and 190.786 ms. CPU 7 measured 7.154 → 7.222 for the paired ring and 22.872, 80.852 and 306.271 for the wider runs. Timing is hardware dependent. No semantic gate uses elapsed time.
