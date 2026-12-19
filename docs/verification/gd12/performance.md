# Solver traffic and cost

Both release executables use the project flags and Fil-C 0.687 on an Intel Core Ultra 9 288V. The original parent came from the GD11 distribution. Each pinned series warms both builds and alternates nine pairs on the same generated input. For minimum, median, maximum, IQR, percent and ratio see [CPU 3](scale3.tsv) and [CPU 7](scale7.tsv). Raw CPU and wall times, process RSS, executable hashes, CPU description and load samples are under build/final. Host load fell from 22.31 to 6.29 during concurrent qualification. These data cannot isolate small code generation effects.

| Holders | CPU 3 GD11 ms | GD12 | CPU 7 GD11 ms | GD12 |
|---:|---:|---:|---:|---:|
|1|1.300|1.395|1.826|1.709|
|2|1.379|1.243|1.712|1.738|
|4|1.962|1.897|2.135|2.334|
|8|2.758|2.799|3.339|3.411|
|16|5.013|5.171|5.518|5.664|
|32|11.614|12.418|13.071|13.436|
|64|31.437|33.707|31.967|35.014|
|128|94.517|99.610|100.228|108.789|
|256|364.747|362.199|390.910|401.087|
|512|1610.224|1693.262|1616.736|1789.686|
|1024|8197.527|8797.724|8584.471|8524.799|

At width 1024 CPU 3 was 7.32% slower and CPU 7 was 0.70% faster. A [quieter CPU 3 repeat](confirm3.tsv) gave 4857.724 and 5138.097 ms, 5.77% slower with overlapping interquartile ranges. No speedup established. Paired peak RSS changed from 197464 to 200728 KiB and 202184 to 207020 KiB. A single instrumented run per build at 2048 measured 43.562 to 44.026 s and 51.119 to 48.623 s with 2050 rounds. No inference at 4096. The CPU 3 recursive ring-4-16-4-2 took 6.028 to 5.999 ms. Construction took 6.496 to 6.490 and destruction 1.690 to 1.686 ms. In the archive the auxiliary executable suffixes 10 and 11 denote the first and second position of the reused timing recipe, here GD11 and GD12.

At 1024 the [instrumented solver](movement12.log) still requires 1026 rounds with one additional field reached per loop, 3077 transfers and joins, 1027 skips, 375787856 joined words and 3161097 changed words. There are 375787856 transfer reload words, zero changed-output word copies after exchange and 488512 diagnostic replay words. Total 376276368, reduction 0%. Compared words also fell 0%. With H holders and W words, reload and dense join still cost O(HW). Ancestry can reschedule unchanged inputs.

The [arena probe](memory.log) measured 152190 requests totaling 51968362 bytes and peak reservation 28550928 bytes at width 1024. Peak process RSS for that instrument was 198320 KiB. [Phase accounting](phases.log) attributes selected frontend and LIR phases for one workload. The probes cannot independently attribute all temporary allocations or partition residual RSS between Fil-C metadata, system pages and other live allocations.

## Independent copy experiment

The isolated build/final/delta/check/borrowck.c changes only the row copy primitive. For each word unequal to the immutable input it stores that input. Every equal word already satisfies the postcondition. Induction over the row gives the same state provided rows are separate and initialized. All other metadata assignments, scheduling, kills, ancestry and diagnostics remain unchanged. Against the dense baseline both sets of state traces matched. Of 376276368 logical assignments 366167349 would be avoided, leaving 10109019 stores by the recorded equality counts. But this adds a comparison for every copied word. These are logical stores inferred from unchanged rows, not measured physical cache writes. The [CPU 7 experiment](delta.tsv) gave 7158.663 to 6579.985 ms at 1024, 8.08% faster, with a higher peak RSS. This was kept out of production. It increases comparison traffic and does not address the dense traversal target.

A second [CPU 3 experiment](delta3.tsv) reduced median time at 1024 from 4903.117 to 4511.863 ms, 7.98%, while increasing peak RSS from 213872 to 223300 KiB. Results for this experimental build are separate from the candidate measurements. The verified release retains scratch exchange.
