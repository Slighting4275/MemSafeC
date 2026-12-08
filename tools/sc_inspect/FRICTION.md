# M7b dogfooding log

Initial probes ran against M7a commit `259dfe0`. The reproducers record the original diagnostics and failure before the M7b fixes. All changes use the existing built-in surface.

## 1. Safe mode rejects indexed access to `argv`

`build/m7b-probes/argv-path.sc:3` exits 1 from `safec23 check` on Linux x86-64, Linux AArch64, and Win64. `SC0202` reports raw pointer indexing despite the preceding `argc` check. `SC0225` independently reports missing string provenance at the file-open call. The raw-pointer rule is in `src/sema/typeck.c:907`.

```c
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    return sc_open_read(argv[1]) < 0;
}
```

## 2. A checked, non-null argument still lacks file-path provenance

`build/m7b-probes/path-provenance.sc:6` isolates `SC0225` on the same three targets. A narrow `__unsafe` block in this diagnostic probe removes the indexing error. The null check leaves `sc_open_read` without the string-literal provenance it requires. The rule is declared at `src/sema/typeck.c:1232` and enforced at `src/sema/typeck.c:1292`.

```c
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    const char *_Nullable path = nullptr;
    __unsafe { path = argv[1]; }
    if (path == nullptr) return 2;
    return sc_open_read(path) < 0;
}
```

At the M7a checkpoint, the checked interface could express non-nullness but had no way to carry the CRT's NUL-termination guarantee for an argument within `argc`. This also affected the checked string operations needed to parse checksum arguments.

**Resolution for items 1 and 2.** The compiler recognizes the Linux and Win64 CRT entry signature and tracks the original parameter bindings. It elides a subscript check when VRP proves `0 <= i < argc` and inserts an unsigned bounds check otherwise. The result is a read-only CRT string with NUL provenance. A qualifying local initialized from the result retains that provenance, including a nullable local after a null check. The checker rejects reassigned `argc`, escaped `argv`, writes through these checked subscripts, and ordinary calls to the CRT entry point when it uses these guarantees. `tests/cli_io/` covers both accepted and rejected uses.

## 3. Native Win64 emits Linux file-descriptor syscalls

`build/m7b-probes/win64-open.sc:2` fails under Wine even when the path is a literal and the file exists. The minimal probe exits 71 with empty stdout and stderr. The PE disassembly shows Linux `SYS_openat` number 257 followed by `syscall`. The x86-64 encoder emits Linux `openat`, `read`, and `close` unconditionally in `src/backend/enc_x86_64.c:1132`, `:1145`, and `:1165`. The runtime probe stops at `open`, so the Win64 read and close paths were observed in the encoder rather than reached at runtime.

```c
int main(void) {
    int fd = sc_open_read("build/m7b-probes/fixture.bin");
    if (fd < 0) return 71;
    return sc_close_fd(fd) == 0 ? 0 : 73;
}
```

Save the source to `build/m7b-probes/win64-open.sc` and run from the repository root.

```sh
printf X >build/m7b-probes/fixture.bin
./build/safec23 build --backend=native --target=x86_64-windows-msvc \
    -o build/m7b-probes/win64-open.exe build/m7b-probes/win64-open.sc
env WINEDEBUG=-all firejail --quiet --deterministic-exit-code \
    /usr/bin/wine build/m7b-probes/win64-open.exe
```

**Resolution.** PE imports `CreateFileA`, `ReadFile`, `WriteFile`, and `CloseHandle` through its IAT. Native Win64 keeps full-width handles behind the existing integer descriptor interface, returns `-1` for failed Win32 operations, and reports EOF as a zero-byte read. The Wine regression covers open, write, read, EOF, close, missing paths, and invalid or closed descriptors.

## 4. Checked CRT argument strings initially could not be indexed as bytes

`build/m7b-probes/argv-byte.sc:3` reported `SC0202` after the path fix because the second subscript was still classified as raw pointer indexing. FNV-1a verification needs to validate each digit and assemble the full unsigned 64-bit value.

```c
int main(int argc, char **argv) {
    if (argc != 2 || sc_strlen(argv[1]) == 0) return 2;
    return argv[1][0] == 'X' ? 0 : 1;
}
```

**Resolution.** A byte subscript directly on a checked CRT argument uses the existing string-length implementation and traps before a negative or out-of-range read. The `argv_trap.sc` regression covers an index at the NUL terminator. The inspector parity checks cover both valid and invalid hexadecimal checksum arguments.

## Original five-configuration file-I/O probe

`build/m7b-probes/file-io.sc` opens the known file, reads and checks one byte, closes the descriptor, and prints the result. All five builds succeed. The Win64 failure occurs before inspection and checksum handling.

| Configuration | Exit | stdout | stderr |
|---|---:|---|---|
| Backend A (`-O3 -Wall -Wextra -Werror`) | 0 | `read X\n` | empty |
| Native Linux x86-64 | 0 | `read X\n` | empty |
| Native Linux AArch64 (QEMU) | 0 | `read X\n` | empty |
| Native Win64 (Wine) | 71 | empty | `open failed\n` |
| `--verify-filc` | 0 | `read X\n` | empty |

The pre-fix outputs are in `build/m7b-probes/file-io-result.tsv`. The corrected outputs in `build/m7b-probes/file-io-fixed.tsv` show `read X` followed by a newline, empty stderr, and exit 0 on all five configurations.

## Inspector layout and verification

- `main.sc` validates arguments, reads in chunks, captures the needed header bytes, and manages arena-backed working state.
- `elf64.sc`, `pe32plus.sc`, and `macho64.sc` decode and validate their header formats. The PE parser exercises bitfields when checking COFF flags.
- `report.sc` defines and prints the tagged-union report and folds the FNV-1a checksum over each chunk.

`make test` runs the inspector parity gate. To run it on its own, build `make build/tests/filcc_workflows` and run `build/tests/filcc_workflows inspect ./build/safec23` from the repository root. The runner writes the compiled inspectors and per-case results to `build/sc-inspect-parity/`. The CLI accepts `sc_inspect FILE [FNV1A64]`. The optional checksum is exactly 16 hexadecimal digits with an optional `0x` prefix.

All 27 cases matched independently generated expected output and status on each of the five configurations (135 runs). Cases include compiler-produced x86-64 and AArch64 ELF64 and Mach-O files, PE32+, a PE header split across read chunks, a path containing spaces, valid and mismatched checksums, truncation and corruption in each format, missing files, and invalid CLI arguments.

## M7c closure

Follow-up probes at M7b checkpoint `a94a66a` exposed gaps in all four fixes. The inspector now declares `main` with `char *argv[]` and stores the checked input path and checksum in named `const char *` locals.

| Original issue | Follow-up and fix | Regression in `make test` |
|---|---|---|
| 1. CRT bounds | The array spelling was rejected as a VLA at `build/m7c/array-main.sc:1`. Type checking adjusts unsized `char *argv[]` to the CRT pointer ABI before classifying the original parameter bindings. A local initializer cannot shadow one of the two bindings used by its checked subscript. | `tests/cli_io/argv_array.sc` runs with the checked, proven bound. The runner verifies GCC emission omits the check and rejects an incompatible element type or a shadowed count. |
| 2. String provenance | A second local copy lost the proof at `build/m7c/named-path-copy.sc:5`. String operations now follow declaration identities back to a checked CRT argument or string literal. Mutating or taking the address of any source binding invalidates the chain. | `tests/cli_io/path_copy.sc` opens through a second local copy. Negative probes reject mutation, address-taking, and a self-shadowed initializer. |
| 3. File-I/O parity | A read on a write-only descriptor returned zero under Backend A at `build/m7c/file-mode.sc:7` and a negative result under Wine. The portable runtime now distinguishes stream errors from EOF. `build/m7c/fd-capacity.sc:8` also returned `-1` from the Win64 `sc_open_write` after truncating its target. Win64 reserves a descriptor before calling `CreateFileA`. The portable runtime checks for a free slot before `fopen`. | `tests/cli_io/file_mode.sc` checks wrong-mode reads and writes, then successful I/O and EOF. `tests/cli_io/fd_capacity.sc` fills the table, verifies the failed open preserves the file, and verifies slot reuse after a failed open. |
| 4. Argument bytes | A named copy of a checked argument still hit `SC0202` at `build/m7c/named-byte.sc:4`. Byte indexing now uses the shared provenance proof for stable CRT string copies and checks the index before loading a byte. | `tests/cli_io/argument_byte.sc` reads a copied argument and traps on an empty string in GCC and native builds. Negative probes reject arbitrary raw pointers and address-taken source bindings. |

The M7c rerun matched stdout, stderr, and exit status on all 27 inspector cases across the five configurations. `make test` passed, and `make fuzz-replay` resolved 107/107 dependency cases per target. Seven benchmark runs gave median paired ratios of 0.98x for Backend A and 4.65x for native x86-64 against Plain C `-O3`.
