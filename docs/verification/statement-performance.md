# Statement performance and storage

Intel Core Ultra 9 288V with eight logical CPUs. The Fil-C 0.687 release builds used the [recorded configuration](995428f.md). After release validation and both extracted builds, each program ran once for warmup and nine times with alternating order on CPU 3. CPU 7 repeated both principal suites. TSV files include process CPU milliseconds, min/median/max, interquartile range (sorted positions 7 minus 3), absolute and relative differences and the observation hash. Every pair matched its check value. These are descriptive measurements. The frontend hash covers statement kinds, terminators and predecessor counts for lowering and function counts for full checking. Semantic validation runs separately.

[Frontend CPU 3](statement-performance.tsv) · [CPU 7](statement-core7.tsv) · [Recursive CPU 3](statement-scaling.tsv) · [CPU 7](statement-scaling7.tsv) · [Verification only](statement-audit.tsv) · [Longer repeat](statement-repeat.tsv) · [Independent build](statement-independent.tsv)

Each size 2, 8 and 32 uses 100 lowerings from an analyzed tree and ten complete frontend checks including input loading. Labels use forward conditional jumps. The join workload uses backward jumps to one target. MIR has at most two successors per block, so a high fan-in stresses predecessor capacity without introducing an impossible dense edge matrix.

| 100 lowerings at size 32 on CPU 3 | Parent ms | Candidate ms |
|---|---:|---:|
| Field depth | 1.937 | 2.001 |
| Locals | 8.335 | 7.948 |
| Sequential branches | 11.070 | 12.007 |
| Nested defer | 6.248 | 6.415 |
| Loops | 5.081 | 5.249 |
| Slice | 30.821 | 31.508 |
| Nested subslice | 32.872 | 32.414 |
| Switch cases | 10.050 | 10.194 |
| Labels | 18.866 | 19.693 |
| Backward join | 5.244 | 5.279 |
| Nested arenas | 4.979 | 5.065 |
| Empty blocks | 1.943 | 1.778 |
| Nested if | 5.782 | 5.210 |
| Same-scope defers | 6.021 | 5.875 |

The 16-leaf ring measured 4.633 → 4.736 ms (IQR 0.042 → 0.032) on CPU 3 and 7.132 → 7.089 on CPU 7. The standalone make sample under simultaneous rebuild load was 6.597 ms. Historical medians were 102.646 before indexing, 4.549 after indexing, 4.635 for frontend preservation and 4.608 for expression semantics. Neither summary propagation nor predecessor construction changed.

Peak RSS in KiB on CPU 3 was 196,396 → 196,752 for the expanded frontend, 45,180 → 47,132 for summary and up to 126,960 for the separate audit driver. The size-32 label workload allocated 314,016 bytes of tracked MIR vectors and function records, 131 blocks and 616 lowering arena bytes. Nested defers used 1,128 lowering arena bytes. The benchmark excludes allocator internals and does not individually count type-checker allocations. The scope chain adds one pointer and depth per block, for or switch, plus one pointer per jump site, held until checker arena teardown. Hiding declarations can add interned names. The unchanged predecessor pass is amortized linear in blocks plus distinct edges. Label resolution can still be quadratic. Verification-only trace and pending arrays grow with events and live registrations. The validator allocates one key per MIR local.

The audit driver ran the same candidate twice. For 100 expression traversals the admission medians were 12.101 and 12.176 ms. Evaluation plus matching took 67.133 and 67.067 ms. Ten repetitions of 64 statement inputs with the second parameter fixed at zero took 21.003 and 21.586 ms including matching. These checks add no instrumentation to normal compilation.

Two complete checks at size 32 were slower on both CPUs in the first series. Nested calls increased 5.85% and 5.76%, assignments 5.30% and 10.08%. Empty block checks increased 11.71% on CPU 7. To separate short sample variation from implementation cost, a CPU 3 repeat ran 100 checks per sample, also linking against the second extracted candidate build. The working candidate measured −2.67%, −0.54% and −2.60% respectively. The independently rebuilt candidate measured +1.13%, +1.64% and −2.00%. The larger changes did not persist. The branch-only lowering increase of 8.46% on CPU 3 reduced to 2.21% on CPU 7, with complete checking slightly faster on both.
