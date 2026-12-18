# 3350c99 performance and invalidity analysis

The review archive includes the strict C23 benchmark sources, counter-only
copies of both borrow checkers, inputs and raw runs in replay. Compare
8b7656d and 3350c99 on CPU 3 in ABBAAB order using their own release
headers and support objects, 50,000 operations unless specified. Values
are median process CPU milliseconds [min, max]. Other builds were active.
These are observations on this host, without a statistical speed claim.

| Work | Parent | Candidate |
|---|---|---|
| State init | 10.696 [10.552,11.072] | 10.181 [10.128,10.353] |
| Extend synthetic ancestor | 7.062 [6.817,7.147] | 7.120 [7.028,7.142] |
| Block | 165.756 [164.066,169.707] | 164.736 [163.475,165.150] |
| Function | 295.467 [294.588,295.675] | 296.383 [295.715,297.747] |
| 128-site copy | 22.247 [21.383,43.593] | 22.989 [22.557,23.748] |
| 128-site join | 11.832 [11.660,15.353] | 11.918 [11.755,12.035] |
| Origin update at 128 sites | 0.585 [0.564,0.589] | 0.588 [0.573,0.590] |
| 5,000 ancestor closures at 128 sites | 4.963 [4.807,4.971] | 4.726 [4.711,4.805] |
| Eight-selector comparison | 0.288 [0.280,0.293] | 0.310 [0.302,0.313] |
| 100 analyses at largest size | 814.511 [806.326,815.923] | 822.056 [820.574,826.927] |
| 16-level region projection | 80.452 [79.807,81.651] | 83.055 [82.087,85.286] |
| Store 16 lanes × 16 targets | 264.805 [264.122,265.271] | 275.390 [264.055,370.577] |
| Storage lookup including unknown local | 1.776 [1.731,1.808] | 1.782 [1.705,1.898] |
| Target lookup alternating unknown and represented | 2.618 [2.617,2.645] | 1.589 [1.486,1.732] |
| Copied-parent query, alternating last selector | 2.871 [2.832,2.978] | 33.847 [33.846,35.294] |

The last row deliberately exercises an expensive miss. The parent answers
both hits and misses positively. The candidate consults the fields and
scans 128 potential ancestors on misses. The shared.c synthetic child
lacks its optional parent row. With an allocated direct edge and weak
unknown summary (edges.c, CPU 4), the last three candidate medians were
0.924, 1.311 and 33.412 ms. The old microbenchmarks likewise omit direct
rows in synthetic extension. Full function analysis allocates them.
Removing the first-edge scan on a miss would need a complete negative
index. No additional transitive cache or relaxation of snapshot semantics
was used.

For (holders, sites, depth, blocks) equal to (8,8,2,2), (16,32,4,8)
and (32,128,8,32), median CPU for 100 analyses was 1.832, 40.518,
814.511 before and 1.944, 40.876, 822.056 after. Each had 200 sweeps.
The main benchmark had 100,000 sweeps over 50,000 analyses. Peak RSS
across the main runs was 44,904 vs 45,100 KiB. The separate origin
gather test (1,4,16 lanes and alternatives) used 64,400,4624 bytes of
bit payload with medians 4.614,24.639,216.523 ms. Peak RSS was 42,780
KiB. Frontend process CPU for the 19 authority cases in ABBA order was
108.386 vs 108.897 ms release and 164.664 vs 159.332 ms debug (two
observations each). See release-perf.log, debug-perf.log, projected-*.log
and origin-perf.log for all samples.

For H holders, K sites, B blocks and W=ceil(K/64), copy and join cost
O(HW). With K-1 derived sites the historical bit counts including one
temporary state are 376, 2424 and 35312 bytes. Direct rows add
8(K-1)W bytes, yielding 432, 2672 and 37344. This excludes descriptors,
diagnostics and call scratch. A question about a single child costs
O(K(W+D)) in the worst case with D retained selectors. Storage for
direct edges is O(KW), the order of the existing closure. Imported
sites increase K by one per exported incoming lane. Address and indirect
load snapshots reuse existing targets and call_entry storage. Unknown
memory costs one region slot per state for functions with indirect stores,
plus the corresponding synthetic holder. A region transfer scans origin
IDs and processes selected widths in bitset words.

## What the 48 extra facts mean

The old collector still compares 38 reachable states, 132 binding bits,
28 ancestor witnesses and 48 required invalidity bits across two epochs.
An extra fact is a triple of concrete state, holder and may-invalid bit
with no concrete conflict on that path. It is counted per epoch and can
repeat at one program counter. Among the 48 extras, 18 are root one
before the write (loop merge), six are root two before the write
(loop and origin merge), and 24 are root two after the write (alternative
origin in a merged holder). Neither a variant nor UNKNOWN participates.
These counts do not isolate independent static-site or field errors.

Eight extras and four necessary cases occur at the field input to the
load and reborrow at block 3. The other 40 extras are outside that
observed input. Replaying all six blocks with diagnostics leaves semantic
outputs equal, reports one SC0401 per epoch at that one syntactic site
and produces no exclusively conservative site. A concrete conflicting
path exists. Removing the fact wholesale would lose that witness.
