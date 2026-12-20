# Restricted local evidence for GD32

Use the detached memsafec-msc024-gd32-validation worktree. The [original package identities](packages.sha256), [independent copies](reconstructed.sha256), [payload manifests](manifests.sha256), [workflow logs](workflows.sha256) and [replay records](replays.sha256) use paths relative to that worktree. Keep the review payloads local. The [replay procedure](review.md) distinguishes the candidate, generated outputs, retained evidence and review supplements.

The parent source, original review, compact review and hardware archives match [GD31](../gd31/packages.sha256). Its two disposable replays each gave 360 accepted and 60 expected unsupported outcomes, with 282 independent fixtures. The early GD5 executable and GD17 review tarballs remain unavailable.

| Inventory | GD31 | GD32 | Reason for change |
|---|---:|---:|---|
| Review checksums | 63,911 | 75,738 | Three new build roots, validation and review evidence, retained history |
| Review modes | 67,065 | 79,467 | Additional files and directories, including the manifest paths |
| Writable fixtures | 282 | 330 | Three further roots with 16 fixtures each |
| Hardware payload hashes | 370 | 375 | GD32 inputs, joint certificate, checker report and two observation streams |
| Hardware output comparisons | 21 | 21 | Unchanged subject set |
| Raw instances in the new generation | 747 | 741 | Every instance of each differing path across three builds |

The compact staging step linked 4,600 files in the current roots. The same manifests apply to both packages. All 21 route, 15 deep and 294 primitive fixtures have independent backing. The compact format excludes mutable trees from linking. The review includes the parent generations intact and keeps the earlier differences. Archive times are fixed for reproducible tar output. Compared object and executable bytes retain host differences.

The hardware extraction reproduced the package byte for byte and verified 375 payload, 51 hardware and 17 runtime identities before and after the 21 local comparisons. These checks do not cover the four outstanding physical qualifications.

## Completed replay

Both independent reconstructions matched their archives byte for byte before replay. Both replay commands returned 0. The [per-generation counts](replay-counts.tsv) match in the two logs. Each archive recorded 432 accepted and 72 expected unsupported outcomes. GD32 contributes 72 and 12 across three roots, in addition to the inherited 360 and 60. The runner counts exclude the [separate GD25–GD32 checks](generation.tsv). Each current root reproduced joint.cert, the source extract, the observed output and diagnostic, the conditional checker report, the reverse derivation review and the descriptor projection. The post-replay audits retained all 330 distinct writable fixtures, all sealed hashes and all original modes. Extra generated paths are outside the sealed set.

| Package | SHA-256 |
|---|---|
| Source | `14b04db66f90f55c86f8252b30603a028d3cd433031cdf3ec4c5a0b44e2d6f16` |
| Original review | `c2ce05614a1bb29875ec76a5afaa794428770d1c8fc8d19ff30cc565958a867d` |
| Compact review | `5e1791531b03cc79f9ceea543fc6d4d54db1c19e0e9247b55f47a0109916f8ce` |
| Hardware | `9fa042a22207852feb7ecc8a92035520a9c0d0031c86bad897aa3e4974fb992b` |
