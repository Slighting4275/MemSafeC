# ADR 0005: Mach-O runtime and checked argv

Status: accepted

## Context

Native Mach-O already uses `LC_MAIN` and declares a dependency on
`/usr/lib/libSystem.B.dylib`. The M19 CLIs also need file and arena operations
to obey the Darwin ABI and the compiler to recognize checked `argv` on macOS.

## Decision

- Keep `LC_MAIN` pointing to generated `main`. Dyld supplies `argc` and
  `argv` in `w0` and `x1` on arm64, and in `edi` and `rsi` on x86-64.
  Arm64 enters with a 16-byte-aligned stack. On x86-64, `rsp + 8` is aligned
  at entry. Return the C `int` result to dyld for process exit. The shared
  checked subscript compares the index with `argc` before reading `argv`.
  Zero arguments therefore require no read through a possibly null vector.
- Bind only the runtime symbols used by the image, in a stable order. Place
  contiguous non-lazy pointers in `__DATA` and describe them with
  `LC_DYLD_CHAINED_FIXUPS`, `DYLD_CHAINED_PTR_64_OFFSET`, and strong
  `DYLD_CHAINED_IMPORT` records at library ordinal 1. Use 16 KiB pages on
  arm64 and 4 KiB on x86-64. Resolve the arm64 call through an
  `adrp`/`ldr`/`blr` sequence and the x86-64 call through a RIP-relative
  memory operand. Finalize the chain before deriving a debug UUID or hashing
  the signed pages.
- Use Darwin's open and anonymous mapping flags and the target C calling
  convention. Place the variadic `open` mode at `[sp]` in an eight-byte
  arm64 slot within a 16-byte stack reservation. On x86-64, place it in
  `edx` and clear `al`. Keep POSIX `-1` error returns, sign-extend
  `int` results, and normalize `mmap`'s `MAP_FAILED` to a null pointer
  for the shared arena failure check. Diagnose runtime operations outside
  this supported set on the Mach-O backend.

The Linux gate verifies the Mach-O layout and code signature independently.
It also calls the emitted entry under the target calling convention with
local stand-ins for the six libSystem functions. The actual macOS loader and
libSystem are covered by the macOS release smoke test.

[Apple arm64 ABI](https://developer.apple.com/documentation/xcode/writing-arm64-code-for-apple-platforms)
· [dyld startup](https://github.com/apple-oss-distributions/dyld/blob/dyld-1042.1/dyld/dyldMain.cpp)
· [Chained fixup format](https://github.com/apple-oss-distributions/dyld/blob/main/include/mach-o/fixup-chains.h)
