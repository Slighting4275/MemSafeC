# MSC-024 ownership dataflow candidate validation

Tested commit `4a7a2dc57ebe1b8231b33c414dc71f2d33f6cf60`, local branch `verification/msc024-drop-flags`, based on `c9da9c83f5d2dc12294b6c962db3fbfbdff5d04f`. The following local documentation record preserves the tested revision. [Exact gate record](4a7a2dc.json) · [Mathematical domains, inventory and remaining premises](../FRONTEND_DROP_FLAGS.md)

## Validation

All nine gates passed with zero omissions and stable, clean inputs. Fil-C 0.687, revision `36f07a2f8f8141b3488d7ca20a680fd629886eeb`, compiled executable project code under `-std=c23 -Wall -Wextra -Werror`. Release validation returned make status 2 because same-source physical target qualification remains pending; every individual gate returned 0.

| Command | Result |
| --- | --- |
| `make -j6 verify-proofs` | Pass, including previous proof subjects and new conditional flag and borrow checks |
| `make safety-validation` | Seven local gates passed |
| `VERIFY_CROSS=1 make -j6 release-validation` | Nine gates passed, release qualification pending |
| `make -j6 prepare-hardware-probes` | Four target packages prepared |
| `make -j4 FILCC=/opt/fil/bin/filcc TRANSLATION_REV=4a7a2dc57ebe1b8231b33c414dc71f2d33f6cf60 release verify-proofs verify-coverage prepare-hardware-probes` in mode-preserving extracted source | Pass |
| Independently rebuilt checkers on retained original artifacts | All 16 sealed translation outcomes matched, arena LIR, register allocation, both linked arena models, cleanup, flags and borrow replay passed |

The new proof checks cover the full original 7/7 exit and 12/12 move source inventories under their declared contracts. Twenty additional body checks comprise two exit, four move, six native, four C emitter and four construction functions; ten dispatch sites are scoped separately. Twelve mutated source subjects and ten missing inference premises rejected. Borrow projection checks four original borrow functions, one inline place comparator and three dispatch sites; four mutated source subjects rejected. Eight independent destructor event traces matched in the driver Fil-C, optimized emitted Fil-C, retained-check native and optimized native workflows. The old 26 checked frontend bodies and eight scoped sites retain their previous proof scope.

The historical evidence retains all 23 guarded LIR acceptance-path functions, nine dedicated arena helpers, original six general whole-function checks out of nine, nine arena-origin source functions, sixteen ownership transition rules, four affine implications, and seven optimizer instances covering 83 blocks and 441 original instructions. All 15 symbolic LIR guard sites, 20 linked symbolic guard positions, 44 linked concrete scenarios and 16,268 instruction steps retain their exact counts. Three register allocation subjects accepted, one unsupported and one checked linked-machine subject.

## Reproduction

Two canonical source archives produced by the Fil-C package executable matched byte for byte. Source SHA-256 `0c8a040a2a1d5f554cdd0b5f481a96907acd8f6063f59776836379d4cb4b6126`.

The extracted Fil-C build reproduced thirteen preprocessed subjects (twelve existing and the new borrow-checker subject), nine LIR snapshots, both native Linux arena images, both observer-linked images, all 44 cross-target binaries, and nine hardware fixture/expected files. The twelve previous proof subjects, both native images, all nine snapshots, both observer-linked images and all 44 cross-target binaries also match the preceding package. All four additional drop-flag fixture binaries, both emitted C files, the fixture and its two expected traces independently reproduced byte for byte. Independent sealed-artifact replay accepted twelve outcomes and retained the four expected unsupported outcomes.

The supplemental C-emission arena lifecycle executable did not reproduce byte for byte. The preprocessed input matched exactly, SHA-256 `a4d587a7319018f5680185456a172b4e597ac30925c659e158cbed6be7bd4b58`. Original and extracted executable digests were `4a6aed355b10cc4c1730fe467224626793ba3fdeb31e33724a8315b376589a41` and `53d3c39083042480b29ace24f77f631cb01344b6b6657839b7f9aeeab4737895`, respectively. Repeating the same Fil-C command with the same working directory, preprocessing input and output filename yielded distinct bytes again (one repeat digest `092c4be6d1381e5bd924f1a294af61d5c82da06cffbcfc312ce1f12d2dad5a63` and the other equal to the original). The original, extracted and both repeat variants returned 0 with empty output. The cause inside the installed compiler remains unestablished. Preserve this limitation and its evidence without changing compiler flags or the reproducibility criteria.

The independent review archive at `build/drop-flags-candidate/msc024-drop-flags-review-4a7a2dc.tar.gz` reproduced byte for byte after mode-preserving extraction and deterministic recompression. SHA-256 `4eca712fa37fda74e30261affd33b98e4078231abc330c80dd489418b00ba6d1`. All 283 listed files passed checksum verification, including the 37 proof-input entries. Additional artifacts account for the increase from 265 listed files in the previous review package, including the borrow preprocessing/object, concrete flag trace artifacts, supplementary C executable variants, and new replay records.

Report directory `build/verification.1mbXFP/`. Review archive replay records include exact compiler and producer identities, preserved artifact subjects and the C executable variation. Execution remains classified as physical Linux x86-64, QEMU AArch64, Wine Windows x86-64, cross-built macOS Intel and cross-built macOS Apple Silicon. Both supplemental QEMU/Wine native lifecycle images returned zero. Full frontend ownership, flag binding, borrow/alias, temporary/destructor effects, general lowering and instruction correspondence, per-runtime service failures, the C executable variation, physical runs and independent external review remain outstanding. MSC-024 remains partial.
