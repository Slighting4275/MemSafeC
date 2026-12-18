# Cost of call substitution and copied-parent scans

Parent 3350c99 and candidate e374243 used Fil-C 0.687, C23, -O2 -g,
-fdebug-compilation-dir=. and the repository warning policy. CPU ms from
three runs per implementation in interleaved order, with min and max where
shown. Raw readings including smaller subjects are in the review replay
directory. No statistical significance claim. Frequency and concurrent
build load affect these runs. Historical [root measurements](root-performance.md)
are separate.

|Subject|Parent median (range)|Candidate median (range)|
|---|---:|---:|
|50k state initialization|14.892 (14.879–14.964)|14.944 (14.942–15.024)|
|50k ancestry extension|11.770 (10.247–12.426)|11.154 (11.149–12.442)|
|50k blocks|222.273 (198.732–228.994)|216.747 (174.596–225.576)|
|50k functions|374.363 (369.352–417.021)|369.107 (328.283–419.032)|
|128-site copies|26.081 (22.378–29.570)|22.803 (22.654–29.563)|
|128-site joins|13.606 (11.907–15.628)|11.760 (11.664–14.910)|
|100 largest CFGs|1040.070 (846.211–1051.777)|851.355 (844.586–1095.082)|
|16-level projections|60.187 (59.917–60.822)|60.332 (59.226–63.323)|
|16-leaf indirect stores, 16 targets|200.610 (197.194–206.484)|203.548 (195.768–206.805)|
|Copied parent, first 50k|25.560 (25.514–25.589)|7.003 (6.803–7.564)|

CPU 3 main run maximum RSS 43,720 and 42,316 KiB. 100,000 sweeps for
50k function calls. Scaling at holders/sites/depth/blocks 8/8/2/2,
16/32/4/8 and 32/128/8/32 took 200 sweeps per 100 analyses. Bit payloads
including direct parent rows were 432, 2,672 and 37,344 bytes (add
8(K−1)ceil(K/64) to the printed legacy estimates). The two 19-file compiler
runs per side gave CPU midpoints of 140.902 vs 139.387 ms release and
212.229 vs 204.510 ms debug. CPU 2 shared fixture, largest row, had medians
0.554 vs 0.544 ms clear and insert, 1.308 vs 1.290 ms alternating unknown
target selection and 1.424 vs 1.279 ms root lookup.

## Why copied parents cost more

The historical 2.871 to 33.847 ms observation included newly required
comparisons on misses. In shared.c the alternating last field mismatch
reaches both scans with one low ancestor in a 128-bit row. Each old loop
tested up to 128 positions on misses. Each new loop visits two words and
one bit. With just the projected scan changed the first batch median
was 12.930 ms, with just the fallback changed 12.649 ms (separate
interleaved runs, replay/f and g series). Combined changes preserve set-bit
order, projection traversal, parent intersection and variant decisions.
No new metadata, layout reconstruction, temporary allocations or cache
are involved. Individual helper, traversal and branch times cannot be
separated from these aggregate measurements. Dense worst case stays
linear in sites plus the same per-selected-site comparison costs.

## Recursive call rings

F definitions form one cycle. L aggregate leaves, A rotating value
arguments and O output arguments. Every function offers a base case.
The measurement includes creation, solution, stable replay and independent
prefix comparisons through depth 2F. The two byte columns count summary
bit payload and a five-row-per-slot working estimate from ring.c, excluding
descriptors, other rows, allocation overhead and the activation oracle.
Candidate peak RSS 43,056 KiB. Each lane can accumulate A return sources.

|F/L/A/O|Rounds|Summary B|Work B|Parent median|Candidate median (range)|
|---|---:|---:|---:|---:|---:|
|1/1/2/1|2|32|280|0.089|0.090 (0.086–0.110)|
|2/2/2/2|3|176|1120|0.117|0.130 (0.128–0.142)|
|4/4/4/2|5|672|5120|0.666|0.794 (0.780–0.936)|
|8/4/4/2|5|1344|10240|1.326|1.626 (1.460–1.719)|
|16/4/4/2|5|2688|20480|2.390|3.070 (3.027–3.278)|
|32/4/4/2|5|5376|40960|5.376|6.737 (6.651–6.820)|
|4/8/4/2|5|2624|19200|1.482|2.126 (2.050–2.141)|
|4/16/4/2|5|7776|55680|4.192|6.138 (5.972–6.211)|
|4/4/8/4|8|2368|18560|2.356|3.126 (3.087–3.209)|

The 16-leaf workload costs about 46% more. Even disjoint rows pay
for scanning possible sources. With U callee atoms, I formal inputs,
M output lanes and V caller atoms, each expanded row costs at most
O((U+1)(I+I M (ceil(U/64)+V²))) plus lookup costs. Empty writes skip
the pair scan. Persistent summary payload stays O((1+L+2M)ceil(U/64))
words. Active row scratch grows only on a larger request and is reused.
Arena allocations at earlier capacities persist until scratch teardown,
so a series of successive increases can retain the sum of those capacities.
An unresolved lane can add one slot per block state. No new pair matrix.
