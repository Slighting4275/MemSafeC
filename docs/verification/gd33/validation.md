# Candidate validation

All work stayed local. The [implementation manifest](implementation.sha256) covers the eleven changed files. Production is unchanged. The isolated branch is `verification/msc024-bindgen-heap-refinement` in `~/src/memsafec-msc024-bindgen-heap-refinement`. The detached directories in `~/src` are listed below.

| Directory | Revision and role |
|---|---|
| memsafec-msc024-gd33-baseline | 619553b19404bce39483aec1db4ef1bd633eec5c for the GD32 replay |
| memsafec-msc024-gd33-validation | e3e5ae8f7f26f32e526b439f5d242b3c569b760a for A, proof, policy, safety, release and packaging |
| memsafec-msc024-gd33-aliases | Same exact implementation for focused, alias, borrowing and wide-coordinate checks |
| memsafec-msc024-gd33-test | Same implementation for test and independent distribution |
| memsafec-msc024-gd33-legacy | Same implementation for pre-tag, fuzz, saved decisions and independent distribution |

The baseline replay used the validated GD32 implementation. The implementation is a direct child of the required documentation commit. See [lineage](ancestry.txt), [production identity](production.sha256), [certificate hashes](certificates.sha256), [build identities](builds.sha256), [workflow exits](workflows.tsv) and [attempt history](attempts.tsv). All historical worktrees and the GD32 artifacts are retained.

The compiler was /opt/fil/bin/filcc, Fil-C 0.687 at 36f07a2f8f8141b3488d7ca20a680fd629886eeb with -std=c23 -Wall -Wextra -Werror. [Installed identities](runtime.sha256) and [command totals](policy.txt) cover 17 components and 235, 243, 246, 249, 258, 265, 271, 279, 283 and 286 compiler commands. The three additions are the GD33 extractor, derivation driver and standalone replay. Ten invalid overrides and two implicit rules were refused. The publication exercise recorded 2,472 launches over 32 forced relinks. Three fixed-object relinks had the same digest. No unintended compiler invocation was observed. Existing optimization and protection configurations are unchanged.

[Safety](safety.json) records seven successful gates. The [release report](validation.json) records stable inputs, a clean commit and nine exits of zero without omissions. The full suite includes invariants, semantics, proofs, backends, optimizations, coverage, safety, cross-targets and vector targets. Cross-target validation took 133.332 seconds under the unchanged 300-second timeout. No unexpected resource-limited outcome was observed. The reporter returned 1 and Make returned 2 pending physical evidence. Two production translations and one register-allocation subject remain unsupported. No release was made.

The 4,096 predecessor graphs, 131,072 endpoint checks, 921 solver subjects, [four exports and error streams](solver.sha256), 512 demand programs, 269 historical borrowing decisions and 2,928 code generation comparisons retain their existing acceptance rules. The 1,382 generated input identities matched before the solver exports. The cleanup order remains capture old value, store replacement, then destroy old value. The historical 199299399 and 2 observations remain required. GD28 retains the 500,000-star and 24,000,259-byte regression, plus [wide scanner](wide.tsv) length 4,294,967,296 and next offset 4,294,967,297. The frozen 3/3/3 output subtotal omits one draft and one returning stream error. The independent 4/4/3 check covers all eleven observations with 33 altered observations refused.

[Write counts](write-counts.tsv) preserve 6,716 earlier rows, 6,712 unchanged identities, four remappings, seven additions and no removals. Both complete historical records passed the private verifier against the same 55 production units and the current inventory. No change to the 6,723 current candidates. Only the [digest](write-detail.sha256) and aggregates belong in the public-facing record. The privacy hook remains enabled. Replay requires the restricted local package.

The independent fuzz rerun returned 1. The three 87/107 totals give 261 resolutions. The 60 baseline call-resolution records split across stages 0, 1 and 2 as 33, 24 and 3. Saved decisions verified all 321 rows with 57 diagnostics, three unsupported and zero mismatches. These are distinct from the unsupported foreign-image test groups.

Test and pre-tag returned Make 2 with zero failures. Both retained the unsupported Mach-O runtime, argv and owned-array trampoline groups. Test also retained the foreign record dump group for the four cross targets. The [294 compression rows](compression.tsv) match GD32 byte for byte. Both extracted trees independently completed all nine gates. [Comparison totals](comparisons.tsv) include the historical 203-subject comparison, the 224 preprocessing inputs, 100 object/executable pairs, nine LIR snapshots, 44 target programs and two lifecycle images. The 126 deterministic subjects remain within the historical comparison.
