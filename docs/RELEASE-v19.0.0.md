# MemSafeC v19.0.0 release notes

MemSafeC v19.0.0 brings checked `argv` and native file and arena I/O to both macOS architectures. The built-in and intrinsic freeze continues. [Compiler specification](SPEC.md#417-m19--mach-o-checked-argv) · [Changelog](../CHANGELOG.md)

## Changes

- `sc_inspect`, `sc_wav`, `sc_img`, and `sc_pack` build unmodified for `aarch64-macos` and `x86_64-macos`. Both build modes produce signed executables, and `-g` adds matching dSYMs.
- Mach-O uses dyld's direct `LC_MAIN` entry and deterministic chained binds to `libSystem.B.dylib` for file I/O and arena mapping. Checked `argv` traps on invalid indices, including a zero-length vector. [ADR 0005](adr/0005-macho-runtime-and-argv.md)
- Native ELF and Mach-O debug builds emit DWARF 5. Compiler-generated locals carry `DW_AT_artificial`, and ELF machine code and unwind data match with and without `-g`.
- Runtime drop flags preserve scope-exit drops and whole-variable overwrites for conditionally live owned values. `SC0308` is retired. Writes to fields of a maybe-moved owner still fail with `SC0302`. [ADR 0004](adr/0004-drop-flags.md)

## Release verification

The Linux-hosted `make pre-tag` and `make -j4 test` gates cover Backend A, Fil-C, native ELF on SSE2 and AVX2, AArch64 ELF under QEMU, and Win64 under Wine. The tests check the frozen inventory of 44 built-ins, checked traps, ownership drop ordering, and debugger behavior.

The M19 Mach-O validation covers 16 shipping CLI builds across both architectures and debug modes. It checks `LC_MAIN`, libSystem chained binds and Darwin calling conventions, independently verifies SHA-256 signature pages, and compares `__text` across debug modes. It checks matching executable and dSYM UUIDs, strict DWARF verification, and reproducibility. On Mach-O AArch64, `sc_pack` retains four static trap sites in `pack_find_matches` and one in `pack_decode_tokens`, with a shared cold exhaustion path and no inner-loop bounds traps. All 162 non-debug identity units match the pre-M19 baseline `a63cfb8` in each of `emit-c`, ELF SSE2, ELF AVX2, AArch64 ELF, and Win64.

The live macOS smoke passed in 1m 12s on `macos-15` (arm64) and `macos-15-intel` (x86-64), using workflow revision `34b13b943146f92a7da0efe00748a6b074f321b4`. It verified strict `codesign` and `dwarfdump --verify`, checked `argv` success and bounds traps, and exercised all four CLIs under dyld and AMFI in default and `-g` builds. The runtime checks compare exit status and fixture output bytes and exercise libSystem file I/O and arena mapping. [macOS smoke run #1](https://github.com/Slighting4275/MemSafeC/actions/runs/48919087247)

## Source archive

`make dist DIST_REV=v19.0.0` creates the canonical source tarball and SHA-256 checksum. Both release hosts distribute those same bytes. Use the canonical assets to verify the source download. [Packaging and asset verification](../README.md#install-and-package)
