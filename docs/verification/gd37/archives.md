# Table T · Archive and host comparisons

[Package hashes](packages.sha256) · [Source replicas](sources.sha256) · [Inventory identities](inventory.sha256) · [Local helper identities](helpers.sha256). The source archive is the exact implementation. The documentation commit is separate. The protected working directory is ~/gd37-local.

## Historical identities

The following twelve original hashes matched their local archives. The [GD35](../gd35/packages.sha256), [corrective](../gd35/corrective/packages.sha256) and [GD36](../gd36/packages.sha256) manifests provide the archive paths. The architecture follow-up has [log identities](../gd36/follow-up-logs.sha256) and a safety record. No separate package digest was recovered for that follow-up. The GD17 review archives and early GD5 executable remain unavailable.

| Generation | Package | SHA-256 |
|---|---|---|
| GD35 | Source | 493a28bcc960b33e83feb97346da7ea5e923012282c7ad8c55e7508b4ccb39d7 |
| GD35 | Review | ca2ad7496ee67b2f1d40f27b4d70918a9e8a963be186bd9bb846e24540b4060b |
| GD35 | Compact | 38d0a08bf5f0b72fef13fcf021a6cee3259c95da636a08eca2aaf1bd62700816 |
| GD35 | Hardware | 5081cb7529851fb942c1b12ad7a731fa0ce68fda9a1ac5ac9ecc5df2fefc7bda |
| Corrective | Source | 7fd67480169fc57d59884ac261c08137cf1f6c81164703d22f4e12040ef44f2c |
| Corrective | Review | 68f487ac6d87f43483aec4a1f93b8c1a398dd862f444bcc8cecf64793bce2c7b |
| Corrective | Compact | b07a1ce8677b340502fba117620d89ac0e3c66aacfcadc83fc293aa57ff49725 |
| Corrective | Hardware | 826a31b1bb954a428dd3097b3da0cb1c7bae724c85b2f195af305b2418131454 |
| GD36 | Source | 61994419b630bcaa167c5c6dc87621aee551f8640b39de892015a452e0b37455 |
| GD36 | Review | 21f696d92afa63214b883e2ef4a13446af4757d9ce85009500450b5ed5b37fab |
| GD36 | Compact | 5272a3b551bef2506ddcb72d695e51d937eeb47a0fc2d598667668c5dc492a1e |
| GD36 | Hardware | 0df6f80bbcb75e659cbb0272bd6a7903bc25d361f2da8e6a73c1955bddb640d0 |

All retained raw ELF and syntax instance hashes were checked again. The historical counts remain 696/165 for GD35, 687/165 for the corrective campaign and 693/165 for GD36. GD36 matched 124/145 reviewed and 1,078/1,309 extended paths across its three builds. Its three preprocessor comparisons established label bijections. The earlier [independent label comparison](../gd35/corrective/labels.tsv) covered 11,516 lines, 14,156 occurrences and 11,221 distinct labels. Preserve [previous incomplete staging attempts and resolutions](../gd36/archives.md#staging-corrections) separately.

## GD37 reconstruction

Three independent make dist runs in A, T and L yielded byte-identical archives with SHA-256 61187c112355eb7bfff5b0894a5808fb59f58c50b2406c52a5e8262def7cf7b5. B and C use separate mode-preserving extractions from T and L. At entry each matched 2,831 source hashes and 2,955 recorded modes. There were no shared regular files. The qualification and proof replay ran separately with that revision in each extraction.

The hardware kit has SHA-256 f2e8780ed718191d70de7ea7d85c77a82d40d279489a9b567b0a57701358f2d9. The verified GD36 kit supplied the historical layers. The current checkout supplied fresh core, packed layout, alignment and ABI products and the GD37 certificate, service list, source pins and status. The reconstruction matched exactly. All 423 payload hashes, 454 mode entries, 51 hardware products and 17 runtime identities checked before and after 21/21 local comparisons of seven retained probes each on Linux x86-64, QEMU and Wine. These checks do not add physical target observations.

The review staging list includes the source tree plus 239 build paths per root. Preflight against the new runtime manifest identified two missing paths in the old 230-entry list, build/gd20/functions.tsv and build/tests/gd19.cert. The corrected list includes both, the replay manifest and six GD37 outputs and executables. All 165 runtime inputs were then present in the plan. This was an inventory correction before sealing.

Reconstruct in a fresh directory with GNU tar, preserving modes. Use --format=gnu --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner with gzip -n -1 and the original single top-level directory. Compare the packed bytes before replay. From an extracted review37 directory run `make -rR -j3 -f replay.mk all`. The replay uses fresh writable sibling directories. Shared files in the compact layout are confined to build/tests. Check all modes and payload hashes before and after the isolated copies run.

| GD37 package | SHA-256 |
|---|---|
| Source | 61187c112355eb7bfff5b0894a5808fb59f58c50b2406c52a5e8262def7cf7b5 |
| Primary | 2d9ef90b9a69014499a081217b69ca73326a5227f8ab87774fda1071996035ea |
| Compact | f825f380478589e5f4387b7db5db5669029e729f322f3e5872902940eb9425c2 |
| Hardware | f2e8780ed718191d70de7ea7d85c77a82d40d279489a9b567b0a57701358f2d9 |

## New comparisons on identical lists and current lists

Masks 1, 2 and 4 in the comparison transcripts denote AB, BC and CA equality. The inherited reader uses gd35 as a comparison format label. All measurements below concern the **GD37** builds.

| List | Paths | AB | BC | CA | All three |
|---|---:|---:|---:|---:|---:|
| [GD35 original review](old-review.tsv) | 103 | 85 | 85 | 85 | 85 |
| [Corrective review](corrective-review.tsv) | 125 | 107 | 107 | 107 | 107 |
| [GD36 review](gd36-review.tsv) | 145 | 124 | 123 | 123 | 123 |
| [Current review](review.tsv) | 170 | 147 | 146 | 146 | 146 |
| [GD35 extended](reference.tsv) | 1,263 | 1,050 | 1,053 | 1,044 | 1,034 |
| [Corrective extended](corrective-extended.tsv) | 1,286 | 1,073 | 1,076 | 1,067 | 1,057 |
| [GD36 extended](gd36-extended.tsv) | 1,309 | 1,093 | 1,095 | 1,086 | 1,076 |
| [Current extended](extended.tsv) | 1,337 | 1,119 | 1,121 | 1,112 | 1,102 |
| [Separate syntax inventory](ast.tsv) | 55 | 0 | 0 | 0 | 0 |

The current sets add six follow-up headers and 19 additional source and build paths to the prior reviewed set. The extended set also adds three preprocessed GD37 units. The extended comparison includes 180 preprocessed paths. All three agree on the GD37 derivation executable, certificate, service inventory and status. The checker and regression binaries differ. In the full extended set 235 paths contribute [705 raw ELF instances](raw.sha256), 147 objects and 558 executables. The reviewed subset has [69 ELF instances and three pp syntax instances](review-raw.sha256) with differences. These overlap the other inventories. The separate [165 raw AST hashes](ast.sha256) include all 55 dumps per build. Each pp dump has [11,516 lines, 14,156 occurrences and 11,221 distinct labels](labels.tsv) in a bijection with the historical reference. [Raw identities](dump.sha256) remain distinct. This supplies no executable determinism or optimization result.

### Archive integrity

Both review archives were independently extracted with permissions preserved, repacked and compared byte for byte. Each contains 9,221 hashed entries and 9,674 mode records. Every source root carried its own staged payload of 3,070 paths including all 55 pinned units and corresponding syntax dumps. Each replay checked both standalone staging layouts in all three roots. The isolated copies ran the GD34–35 historical checks, 18 forced orders, the conditional and instance GD36 checks, three new proposals, their independent decisions, service comparisons and regression controls per archive. Both full payload and mode inventories matched after replay. All 170 reviewed paths for each root matched its own original and both restored copies. No failed archive build was discarded.
