# GD37 follow-up · Validation record

The initial implementation is `99bb118b5e37460722dbcef67d9a3cd38f825957`, directly above `a358f5ce0c10b78ae3b0022c016f1ced618041fd`. The cross-target logging fix follows at `6f165600a9451681690d247299c5036b86246b5f`. The [27-execution campaign](validation.md) belongs to the historical implementation. This follow-up uses a development worktree and a separate detached checkout. Neither is an independently extracted distribution.

## Focused checks

The following comparisons cover the initial implementation.

| Check | Evidence |
| --- | --- |
| Compiler policy | Fil-C 0.687 revision `36f07a2f8f8141b3488d7ca20a680fd629886eeb`, all 17 installed components matched. 324 dry-run commands, ten rejected overrides, two rejected implicit rules. |
| `make -j6 verify-gd37` | Passed in the development tree and from a clean detached checkout. The argument certificate, status, seed certificate and seed status matched between trees. Production refusal 86 retained. |
| Independent seed replay | Four actual executions with ten invalid mutations. Truncated and concatenated traces returned 1. Directory input returned 2. Failure diagnostics matched exactly. |
| `make -j6 verify-gd37-tools` | Checked ten qualification executables. The original three GD37 executables and three new seed programs have separate audits in `verify-gd37`. |
| `make -j6 verify-gd37-qualified-inputs` | The original and compact GD29 roots each compared successfully against GD21. All 6,723 rows in 55 units matched. Generated 294 inputs, checked 1,433 identities and compared four exports and diagnostics. All four invocation lists matched the preserved ordering. |
| Git checks | Published ancestor accepted and old local main refused. File-only Git fixtures reproduced all four expected branch tips. Changing just the expected GitLab wiki tip failed. No live publication was attempted. |

The [seed certificate](retro.md) hashes to `9ac61a9c4036e6e21f2a84a3cb45660cd6e1f24c990f17dbb8fbfd59080b8ab8` and its status to `c3e779142dc266aee8b34784c87f33bb4b23b1f1cee3177886344fe27a432ff5`. Both are reproducible from the checked sources. These results eliminate zero original universal premises.

## Historical reconstruction

The 17 original [helper identities](helpers.sha256) matched the retained files. The portable comparison reproduced the 99-row plan audit and two nine-row omission checks. The three syntax comparisons reproduced 11,516 lines, 14,156 label occurrences and 11,221 distinct labels per comparison. The fuzz summary matched the retained 261 resolutions, 60 exclusions and 33/24/3 stage counts.

The first attempt to stage via linked build directories placed the temporary input lists beside the physical roots. The comparison stopped on the missing staging lists. The corrected recipe uses the campaign root explicitly and unites the package list with the input inventory before archiving. All three stages verified the same 165 standalone inputs before and after extraction. Both rebuilt review archives replayed successfully. Each of the three original builds matched all 170 selected paths in both reconstructed review copies. The rebuilt hardware package matched. All four [historical package identities](packages.sha256), including the existing source distribution, checked successfully.

## Review dispositions

**Specification.** The initial trace left the interner lookup and the final paste copy to the observer. The reader now independently checks the watched first-bucket inverse and both operands through the copied bytes. It checks observed coordinates against the registered file with GD31 access rules. Spacing and retained descriptor checks remain observer-side.

**Standards.** Added exact diagnostic comparison, separate read-error classification and a same-length failed-cache mutation. The four export invocations remain explicit to preserve the historical filenames. The historical fuzz counter is limited to aggregate results and the excluded set. Full decision comparison remains separate. Both independent reviewers cleared the corrected implementation for its stated scope.

The historical checker, its mathematical ledger and the public compiler are unchanged. Machine-readable follow-up results are in `build/gd37/seed.tsv`. The [next inference](handoff.md) still needs general lifetime and suspended-heap preservation.

## Cross-target diagnostic and retries

On `99bb118`, `make -j6 verify-proofs`, `make -j6 safety-validation` (7/7) and the separate vector gate passed. The first `timeout 300 make -j3 verify-cross-targets` returned Make 2. Three AArch64 fixtures trapped with the required status −5 and exact stdout but QEMU supplied no stderr. The historical host record used QEMU 11.1.4. The current host runs 11.2.0. Replaying the same division fixture with guest error logging produced the required “uncaught target signal 5” substring. The core limit, executable and target arguments were unchanged. The complete retry with `QEMU_LOG=guest_errors` returned 0.

The only change in `6f16560` sets that logging default on the cross-target Make goal and its prerequisites. Explicit user settings still take precedence. Both reviewers checked that the existing status, stdout and stderr tests remain intact. No timeout increased.

### Final revision

All nine local gate names passed on `6f165600a9451681690d247299c5036b86246b5f` across two worktrees.

| Command | Result |
| --- | --- |
| `make -j6 safety-validation` | Exit 0. The [seven recorded gates](retro-safety.json) passed with no omissions, including verify-proofs and verify-optimizations. Native SSE2 executed. |
| `env -u QEMU_LOG timeout 300 make -j3 verify-cross-targets` | Exit 0 in the detached checkout. The Make default supplied the logging setting. Reference parity, Core 4, packed layout, alignment and ABI checks passed. |
| `make -j2 verify-vector-targets` | Exit 0 in the detached checkout. QEMU ran AVX2 and NEON. |
| `make -j6 verify-gd37-tools verify-filc-policy` | Exit 0. Ten helper audits and the compiler policy passed. |
| `make -j6 verify-gd37-qualified-inputs` | Exit 0 in the detached checkout with the original private review root and staged corpora. The seed certificate matched byte for byte. |

The reporter recorded stable inputs and a clean implementation. Full target evidence remains missing. Linux AArch64 ran through QEMU and Windows x86-64 through Wine. Both macOS targets received encoding checks only. Four physical qualifications and independent external assessment remain outstanding. No new release or three-distribution qualification is claimed.
