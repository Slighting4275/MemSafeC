# MSC-024 local candidate validation

Tested source commit `fcc7b594393a8dbe821a6d1ccbb464b6e2b3825b` on `verification/msc024-frontend`, based on `f9fcf8d7c133621511d97934ac84391bcee6421a`. The subsequent local documentation record retains the tested commit identity. [Machine-readable report](fcc7b59.json) · [Proof definitions, premises and source inventory](../FRONTEND_CLEANUP.md)

All nine existing gates passed with zero omissions. Both before/after source manifests matched, and the candidate was clean. Fil-C 0.687 (`36f07a2f8f8141b3488d7ca20a680fd629886eeb`) compiled the project executables under `-std=c23 -Wall -Wextra -Werror`. The release qualification command returned make status 2 because same-source physical target qualification is still pending (all individual gate statuses were 0).

| Command | Result |
| --- | --- |
| `make -j6 verify-proofs` | Pass, including conditional cleanup derivations |
| `make safety-validation` | Seven local gates passed |
| `VERIFY_CROSS=1 make -j6 release-validation` | Nine gates passed; expected release qualification pending |
| `make -j6 prepare-hardware-probes` | Four target packages prepared |
| `make -j4 FILCC=/opt/fil/bin/filcc TRANSLATION_REV=fcc7b594393a8dbe821a6d1ccbb464b6e2b3825b release verify-proofs verify-coverage prepare-hardware-probes` in extracted source | Pass |
| Independent original-artifact replay | Six accepted plus two unsupported subjects in both sealed translation modes; arena LIR, register allocation, both linked arena subjects and cleanup source replay passed |

The newly checked source-body scopes are five exit functions, eight move functions, seven construction functions and six emission functions. The eight additional dispatch sites are recorded separately. Eleven mutated source subjects and twelve missing-premise derivations (seven cleanup and five arena entry) were rejected. The theorem is conditional on the premises documented in the frontend proof specification.

The original 23 direct acceptance-path refinements, nine dedicated native arena helpers, six of nine general-function refinements, nine scoped arena-origin functions, sixteen lifecycle rules, four affine implications and independent register allocation evidence retain their original scope. The optimizer checks retain seven pass instances, 83 blocks, 441 original instructions, two initial maps, five growth/commitment fragments, eight drain loops, one reset tail, fourteen promoted slots and fifteen symbolic LIR guard sites. Linked replay retains 20 symbolic guard positions, 44 concrete scenarios and 16,268 steps. Three allocation subjects accepted, one unsupported, and one accepted subject has linked-machine evidence.

### Reproduction

- Two source archives produced using the Fil-C package tool matched byte for byte. SHA-256 `3367b363edb580f07a02bc625035fcb30ddc2405a3ef52306f81beed5e52e136`.
- The extracted source reproduced all twelve preprocessed units (eight previous subjects and four newly retained cleanup subjects), both Linux native lifecycle images, the Fil-C C-emission lifecycle executable, all nine LIR snapshots, two observer-linked images, all 44 cross-target binaries and nine accompanying fixture/expected files. The eight previous proof units, nine LIR snapshots, two observer-linked images, both Linux native lifecycle images and 44 cross-target binaries also match the preceding candidate's retained artifacts byte for byte.
- Direct independent sealed-artifact replay matched all sixteen expected statuses, four of which remain unsupported. The original compiler and producer identities were used in the manifests. An independently rebuilt checker additionally replayed the packaged proof subjects.
- The review archive at `build/frontend-candidate/msc024-frontend-review-fcc7b59.tar.gz` and its independently recompressed copy from the extracted package matched byte for byte. SHA-256 `ae824281e6ae3069e536d2352368a1126b199eb58f3eb4e64576b26f28b84c7a`. All 265 listed files passed checksum verification, including the 34 proof-input manifest entries. The previous package listed 225 files; the increment retains extra source/object subjects, proof executables and replay records. The first recompression exposed extraction's umask removing group/other permissions from some executable records. Re-extraction with `tar -xpzf` preserved modes and the deterministic sorted archive reproduced exactly.

The local report directory is `build/verification.mpuRlG/`. The review package has the source archive, complete cross-target probes, proof-input digests, sealed observations, exact candidate reports and replay logs. Execution classifications remain physical Linux x86-64, QEMU AArch64, Wine Windows x86-64, and cross-built macOS Intel and Apple Silicon. Supplementary lifecycle images returned zero under QEMU and Wine. The missing physical runs, full frontend correspondence, artifact-fidelity and native instruction refinement, general per-runtime failure contracts and independent external review remain open. MSC-024 is partial.
