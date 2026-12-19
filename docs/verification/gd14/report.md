# MSC-024 GD14 results

The local implementation 24d21b4c4284535496ae4a2bb83b1564ce8d7634 follows GD13 documentation f383d0375dd5ee2ca7c7a8e8f229ebcfebfd0e72. The validated parent is 81eda1e2a130acadc335196e3f8c888ded41f508. Its direct ancestors are GD12 ff851997014bef895082f2309b0eee18987ece29 and d0323a4704a78bd6c6f1247bd2cd4093375ce5a5. The separate publication merge 9d0e250 is outside this branch.

**The four original requirements remain partial.** The [model](model.md) and [inventory](acceptance.tsv) record the scope. The implementation moves reference-bearing overwrite effects after the replacement, using a fresh capture for the previous contents. This removes a mismatch in event ordering between analysis and runtime. The old ownership decision remains before the write. This change adds three expression dispatch decisions, bringing the inventory to 83. The proof checks the post-store capture use and rejects a mutation of the cleanup phase.

|Requirement|New evidence|Remaining work|
|---|---|---|
|024-B1|Two-leaf projected replacement checked in MIR on five targets, support and demand transfer, generated C arena arguments and reads|Derive event, generation, descendant and alias coverage for all admitted executions and prove lowering for every applicable caller|
|024-A1|Single-chunk allocation, initialization and release observed across three iterations|Heap, page, host and resource ownership contracts across runtimes|
|024-A2|Previous stream and failure tests replayed|General induction over partial service effects and all permitted successors|
|024-A3|New program executed on Linux x86-64, AArch64 QEMU and Windows Wine|Physical Linux AArch64, Windows x86-64, Intel and Apple Silicon macOS, remaining service fault coverage|

All seven work packages remain open, including independent assessment. The historical 79 conditional refinements and 95 restricted transfer properties receive no increment from the new finite fixture. No unrestricted primitive family or historical assumption is claimed discharged. The next necessary step is to derive actual caller target and kill facts for the support lemma, including coexisting dynamic descendants and overlapping indirect targets. Then connect those facts to complete cleanup demand and the generated release argument. Timing estimates for full closure would be speculative given those dependencies and external qualification.

## Evidence

The validation root is ../memsafec-msc024-gd14-validation/build. Raw job logs are in ../gd14-records. The exact implementation passed verify-filc-policy, verify-proofs and the 269 historical decisions (136 accepted, 133 rejected). The clean standard run is verification.x93irL. The [nine-gate result](gates.json) is verification.iFMrll. Every gate exited zero with no omitted cases. The release command returned 2 from Make because the report program returned 1 pending same-source hardware evidence. The Linux host is physical. QEMU and Wine provide supplementary execution. Both macOS builds are cross-compiled.

The native program printed 199299399 and exited zero in all three local execution environments. The generated C observer produced build/tests/gd14.cert, 209 bytes with SHA-256 53e2be043bfc468450a87295dff1ce2d5aa8704ed018718de772503cff250f99. Run make verify-gd14 for the event, native output and trace checks. The checker rejected 209 one-bit alterations and 209 strict prefixes. CPU 3 measured 6 ms for generation and 7 ms for replay including refusals, with peak 30528 and 32840 KiB. CPU 7 measured 8 and 12 ms with peaks 32592 and 32776 KiB. These timings include process startup. The supplementary count checker is outside the validated build. Compile verification/gd14_multiplicity.c with /opt/fil/bin/filcc -std=c23 -Wall -Wextra -Werror -O2 and run the resulting binary.

The archived GD13 source and both review hashes matched [the GD13 inventory](../gd13/archives.tsv). The GD13 full hardware archive SHA-256 is bc97daa9ea388f82e1c8430188ae4a9bbb2f98ca4068a355ce02684d5073351e. Both archived copies agree and the 80 hardware and 227 payload entries verify. The published 1a2e93c9 digest belongs to qualification-81eda1e.tar.gz, the shorter filename. The historical manifests were preserved.

## Reproduction

Three independent source packages match at 3363143 bytes and SHA-256 9afb250e8ad8d91d417a51cfcfcdf1dfc31b45da6a67cc7854405a344893be7f. Two permission-preserving extractions passed verify-proofs and probe preparation. The comparison includes 585 distinct paths, of which 416 matched across all builds. All 507 instances of the 169 differing paths are preserved in build/final/treeA, treeB and treeC. Original object and executable bytes were compared directly. Of 113 host objects, 51 matched. Of 57 tools, six matched. GD14 events and trace executables differed. The standalone checker, generated C, native image, output and certificate matched. The 224 preprocessing cases, 204 GD13 inputs, four new verification inputs, 44 cross programs, nine LIR snapshots and 100 repeated object and executable pairs matched. All 17 toolchain hashes verified. The early GD5 executable remains unavailable.

The new physical package qualification-24d21b4.tar.gz is 17066737 bytes with SHA-256 3e17c40cb04e0369d0afffda47401dfda92a5dc735247965eca3b09fe16e0aac. Its 51 hardware and 102 payload hashes cover this focused package. Historical fault-injection payloads are retained separately in the GD13 evidence.

## Solver

The historical and current solver exports agree byte for byte on 921 inputs, 3813 block entries and 77182 statements, plus the 512-source set with 1280 entries and 27904 statements. Both use the GD14 frontend. The production borrow solver source is unchanged. Instrumentation at 1024 holders recorded 1026 rounds, 3077 transfers, 375787856 compared, 3161097 changed and 376276368 copied words. Compared and copied word reductions were zero. At 2048 holders both builds recorded 2050 rounds and 6149 transfers. The arena observer at 1024 recorded 152190 requests, 51968362 cumulative bytes, 2886 chunks and 28550928 bytes of peak reservation. Peak process RSS was 188056 KiB. Measurements overlapped other validation work, so elapsed differences cannot establish a performance improvement.

|CPU|GD13 median ms, 1024|GD14 median ms, 1024|GD13 ms, 2048|GD14 ms, 2048|
|---|---:|---:|---:|---:|
|[3](scale3.tsv)|5778.488|5531.822|39568.697|38316.904|
|[7](scale7.tsv)|7410.766|7781.120|55706.617|48160.967|

The 1024 harness alternated nine measured pairs after warmup. The 2048 runs are single instrumented samples. CPU 3 and 7 changed in opposite directions at 1024. The performance campaign does not justify a solver change.

## Legacy input handling

The initial saved-decision run lacked native-coverage inputs. Repeating with the preserved GD13 objects matched all 321 rows with 57 diagnostics and three unsupported rows. Ordinary fuzz-replay exited 2 with 87 of 107 inputs resolved on each target, matching the recorded 261 resolutions and 60 exclusions. Both attempts remain in gd14-records.

## Review and replay

Under the validation root, final/msc024-review-24d21b4.tar.gz is 1543727927 bytes, SHA-256 57694b4890ba7fcffdcd676ab479f922d88def8ad7b93dd75745e802d005401d. It carries 12765 checksums and 13355 modes. compact/final/msc024-review-24d21b4.tar.gz is 802742299 bytes, SHA-256 dc978fa0a1d5d9a2379ca76144f1f6bb0106e3cd7d010b900af1f6a08c352265. It carries 12766 checksums and 13356 modes. Both reconstructions matched byte for byte. Both verified permissions, passed certificate replay and returned 72 successful plus 12 expected unsupported sealed outcomes. Rechecking all packaged digests and 2634 detached digests succeeded after each replay. See REPLAY.md in the extracted root.

The archives include the clean nine-gate report and preserve the original and rebuilt comparison subjects. Their inventories differ from the GD13 packages. They omit some earlier supplemental runtime campaigns, including platform-specific injected failure payloads. Those remain in the GD13 archives. The GD14 packages were sealed before the separate legacy test completed. The final legacy log is held outside both packages.

The full legacy test finished with zero failures and four unsupported groups. Pre-tag finished with zero failures and three unsupported groups. Both Make invocations exited 2 as in GD13. The 294 compression rows matched GD13 byte for byte (SHA-256 1fd6477eafc9ae694b4f9b16a99509021f45161c7379945f0d38cd3961cbfba7). Final logs under ../gd14-records are test.log (SHA-256 f4a7afa9b725aa6b5aa3243352ec5d6b57bf781420416167a6d86dfd21b82c78) and pre-tag.log (SHA-256 22a1ac3142da2cd01ae96ef826551b13aed37005b81134f0cbdfb16fa2c183ec).
