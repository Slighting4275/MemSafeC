# Expression performance and storage

Intel Core Ultra 9 288V, eight logical CPUs. One warmup per host then nine alternating pairs on CPU 3 after release validation and both rebuilds. CPU 7 repeats the frontend and summary comparison. Each TSV reports CPU milliseconds, ordered samples 1,5,9, IQR as sample 7 minus sample 3, median differences and workload observations. Fil-C release objects use -O2 -g and the project warning flags. Parent objects come from the validated 9ce402e tree. Build variation and machine activity remain possible.

[Frontend CPU 3](expression-performance.tsv) · [CPU 7](expression-core7.tsv) · [Summary CPU 3](expression-scaling.tsv) · [CPU 7](expression-scaling7.tsv) · [Audit](expression-audit.tsv)

Each lower sample runs 100 fresh lowerings from one analyzed tree. Each check sample runs ten complete checked frontend executions including loading source. Sizes are 2, 8 and 32. All supplied shapes matched their paired observations (terminator, predecessor count and statement kind digest or checked function count). The digest prevents elision but cannot establish semantic equality. Raw logs also give local, block and event totals, allocated vector capacity bytes and lowering arena usage. The series driver and benchmark sources are in the review archive.

| 100 lowerings, size 32 | Parent ms | Candidate ms |
|---|---:|---:|
| Field depth | 2.059 | 1.981 |
| Locals | 8.048 | 7.894 |
| Branches | 10.945 | 10.700 |
| Defers | 6.165 | 6.092 |
| Expression chain | 3.622 | 3.857 |
| Nested calls | 3.133 | 3.224 |
| Loops | 5.505 | 5.637 |
| Dynamic index | 17.081 | 17.397 |
| Slice | 31.052 | 31.055 |
| Nested subslice | 32.292 | 33.235 |
| Assignment with nested call | 15.246 | 13.593 |
| Compound | 8.867 | 9.674 |
| Aggregate | 10.081 | 10.730 |
| Owned replacement | 8.764 | 9.078 |

The 16-leaf solve measured 4.584 → 4.608 ms on CPU 3 (IQR 0.139 → 0.158). Historical medians were 102.646 before indexing, 4.549 after indexing and 4.635 for frontend preservation. The separate make invocation under build load took 7.036 ms for this row. The paired measurements avoid that overlap. Summary peak RSS was 45,528 → 45,228 KiB. The larger frontend workload reached 186,500 → 186,484 KiB. The earlier 146,656 KiB measured fewer workloads.

The audit columns are two repetitions of the same candidate binary, with no parent counterpart. For 100 traversals of the checked generated program, admission medians were 12.395 and 12.542 ms, evaluation including MIR matching 63.359 and 63.918 ms. Peak 94,584 KiB includes the frontend. No audit collection runs in ordinary compilation.

Production adds no persistent fields. At size 32 the nested view workload uses 329 locals, 3 blocks, 750 events, 303,264 bytes of MIR vector capacity and 152 bytes of lowering arena requests. These are not total process allocations. Computed updates can add two events per missed write. The capture decision scans at most three member chains with constant auxiliary space. It adds at most linear work in their lengths per selection, with an extra base binding for early capture. MIR append remains amortized constant under representable vector growth. Predecessor construction stays amortized O(V+E). Reference evaluation stores a dynamic trace per active frame, geometric capacities linear in high-water use, with linear binding searches and linear scans of definitions per call. Deep expressions, repeated lookups and repeated place extraction can incur quadratic total work.

CPU 7 measured 7.260 → 7.108 ms for the same ring. At size 32, the CPU 3 compound and aggregate lowering increases reversed on CPU 7. The expression chain increased 6.49% and 6.20% on the two cores, while the corresponding full checks differed by +0.07% and −0.76%. A focused follow-up used 1,000 lowerings per sample on CPU 3. The [original build](expression-depth.tsv) measured 44.002 → 44.686 ms and the [independent rebuild](expression-depth-b.tsv) 44.144 → 43.753 ms. The initial change did not persist at the larger repetition count. The arithmetic branch has no new storage or traversal step. These observations do not establish a constant timing guarantee.
