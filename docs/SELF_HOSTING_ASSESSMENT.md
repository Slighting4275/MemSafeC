# Compiler independence assessment

This feasibility study changes no host policy. Stage zero remains the strict C23 implementation compiled by Fil-C 0.687. The native backend writes target images independently of a target C compiler. That is a different claim from compiling its own implementation.

## Measurement

Using the 55 source paths in the production inventory, I ran build/safec23 check -I src -I include --no-review on each unchanged translation unit. All 55 returned status 1. The review package records each input and diagnostic in replay/survey.log. The arena.h line 20 parameter declaration alone appears 35 times. Early failures in shared headers mask other obstacles. The experiment establishes zero unchanged translation units accepted in this configuration and cannot count translatable functions. Ordinary C23 pointer declarations, preprocessing and library use do not provide checked origin, extent, nullability, mutability and ownership contracts by themselves.

A lexical survey of the 55 src C files found 33 mentioning direct malloc, calloc, realloc or free calls, 29 mentioning memset, memcpy, memcmp or memmove calls, 12 with FILE or common file operations and one with va_list, va_start or va_arg. Five include unistd.h, sys/, fcntl.h or dirent.h paths. These overlapping text counts include potential comments and omit wrappers. They exclude tests and packaging. The [inventory](verification/semantic-function-inventory.tsv) counts definitions from headers too.

| Work area and definition count | Existing checked constructs | Estimated migration effort and evidence needed |
|---|---|---|
| Common 68 | Unsigned bit operations, fixed arrays, structures, loops, explicit slices and lexical arenas | High. Replace untyped chunk allocation with typed storage or indices. Bound interner byte slices, hash probes and growing arrays. Reacquire references after resizing. Bitsets need checked length rounding and tail invariants. |
| Front 102, semantic analysis 180 | Tagged data, calls, recursive functions, arena objects, scalar parser indices | High. Use explicit IDs for mutually linked trees, resolve symbol ownership and lifetimes, bound recursion and protect parser snapshots from invalidation. Establish tag/payload relations and replace unconstrained pointer unions. |
| MIR 46, checkers 180 | Index-based CFGs, set operations, branch and loop syntax | High. Preserve worklist convergence, joins and aliased slot semantics through checked mutable views. Show that call summaries and reference graphs survive the representation change. |
| Backend 632, code generation 39 | Integer encoding, arrays, explicit target layout, deterministic traversal | Very high. Preserve offsets, signed conversions, relocation ranges, buffer growth, binary output, ABI layout and every encoder. Validate all target images independently. |
| Driver 38, main 7, tools 2 | Scalar option processing, checked string traversal and ordinary function calls | High. Audit file handles, directory traversal, errors, mapped data, subprocesses, variadic formatting and OS-specific services. Require narrow checked interfaces with explicit lifetime and failure contracts for any missing library support. |

The existing checked tools and fixtures demonstrate algorithms on the admitted surface. They do not establish that the required libc or OS interfaces exist for this compiler. Verification programs would also need independent file parsing, process isolation, timeout and hashing support. Packaging adds permission preservation, directory enumeration, compression and Git identity. Keep an independent Fil-C checker and packager during any future study. No extensions are assumed or introduced here.

## Potential bootstrap

0. Record Fil-C identity, dependencies, source and validation evidence for the present compiler.
1. Only after a future policy decision, use stage zero to compile an admitted checked implementation with the native backend.
2. Use stage one to compile exactly the same source with pinned target, runtime, headers, options and input ordering.
3. Repeat with stage two. Compare the complete stage two and three executables, embedded metadata, generated images, diagnostics, traces, emitted IR and all validation outcomes. Preserve every variant. Repeat in clean directories and verify physical ABI behavior separately.

A fixed point only establishes agreement under the chosen inputs. Shared parser errors, inherited miscompilations, compromised seeds, runtimes, assemblage of executable files, OS services and processor behavior remain trusted. Independent semantics, diverse bootstrap checks where authorized in the future, and external review remain necessary. This study attempted no bootstrap implementation; the section below records the first one.

## Stage 1: the SemVer core

One compiler module is now written in Safe C23: `src/pkg/semver.sc`, which holds SemVer parsing, precedence and requirement matching. The rest of the compiler is still C23, and Fil-C still compiles everything, so this narrows no trust in the host toolchain.

The build has three steps and uses no checked-in generated C:

1. `filcc` compiles `build/safec23-stage0`, which is the frontend, the checkers and the C23 emitter with a driver that accepts only `emit-c --lib` (`src/stage0.c`). It contains nothing from `src/pkg/`, so it does not depend on the module it translates.
2. Stage 0 checks `src/pkg/semver.sc` and writes `build/selfhost/semver_sc.c` and `build/selfhost/semver_sc.h`.
3. `filcc` compiles that unit into `build/safec23` with the other sources. `src/pkg/semver.c` keeps the C API of `semver.h`: it owns allocation and error text and calls the generated functions through the generated header, so a signature or layout mismatch fails to compile.

`emit-c --lib` runs every check that `emit-c` runs and keeps the bounds checks. It differs in output only: static functions may be unused, and `main` is rejected with `SC0016`. The checker guarantees the unit's own code, not its C callers. A C caller must pass non-null pointers and slices whose length matches their storage.

`make selfhost-wf-test` requires that `build/safec23` emit the same bytes as stage 0 for the unit and its header, that the module give the same answers through `filcc`, the native backend and the C API, and that both stages reject unsafe library units. The fixed point covers emitted C text, not executables: `filcc -O2` output varies between runs.

### Adding a module

**Standalone module** (checked alone via `emit-c --lib`):

1. Write `src/DIR/NAME.sc`, and the C file that includes `NAME_sc.h`: `src/DIR/NAME.c`, or `src/DIR/NAME_host.c` if stage 0 needs the module too and keeps a `NAME.c` in C23.
2. Add `DIR/NAME` or `DIR/NAME_host` to `SELFHOST_HOSTS` in the `Makefile`, and the C file to the list of its folder.
3. Add a row to `MODULES` in `tests/selfhost_wf_test.c`, with a test.
4. Add a row to `modules` in `verification/filc_policy.c`. That file checks what the `Makefile` runs, so it does not read the list from there.

**Checked multi-module bundle** (checked together via `emit-c --lib --lib-split --lib-exports`, per [ADR 0011](adr/0011-checked-compiler-bundles.md)):

1. Place the checked `.sc` partitions and any shared checked headers in `src/DIR/`, declare the exact C-callable public entry points in an explicit `.exports` file, and keep each Stage 0 C23 twin (`NAME.c`) alongside its Stage 1 C host adapter (`NAME_host.c`).
2. Wire the bundle inputs, split `.c`/`.h` outputs (`selfhost_types.h`, `selfhost_internal.h`, the public header, and per-partition `.c` files), and `.i` -> `.o` proof compilation rules in `Makefile` without disturbing standalone `SELFHOST_HOSTS`.
3. Register the bundle descriptor, fixed-point output list (across the host and all five targets), linked symbol audit, and real-Makefile incremental rebuild checks in `tests/selfhost_wf_test.c`.
4. Register every bundle emission, preprocessing, compilation, and link command—plus Stage 0 twin exclusion rules—in `verification/filc_policy.c`, and update `verification/report.c` and any live proof validators that pin the replaced module.

## Stage 2: SHA-256

A second module is now written in Safe C23: `src/backend/sha256.sc`, which holds SHA-256 compression, streaming init, update and final, and the one-shot digest. `src/backend/sha256.c` keeps the C API of `sha256.h` and only calls the generated one-shot function.

The bootstrap has the same three steps for both modules. Stage 0 emits `semver_sc` and `sha256_sc` separately, and their private functions stay static, so the two units link together without clashes. Stage 0 contains no SHA-256 code, so the bootstrap is not circular.

`make selfhost-wf-test` covers both modules:

- `build/safec23` and stage 0 must emit the same `.c` and `.h` bytes for each module.
- `tests/selfhost/sha256_harness.sc` must print the same digests through `filcc` and the native backend. The expected digests are fixed in the test and came from coreutils `sha256sum`. They cover the NIST vectors, one million `a` bytes and lengths 55, 56, 63, 64, 65, 119, 120 and 128. The C API must give the same digests.
- For each of those eight lengths, every first-update size, followed by updates of 1, 3, 55, 63, 64 or 65 bytes, must give the one-shot digest.
- An output slice shorter than 32 bytes must trap on both backends.

This module has a wider reach than SemVer. It hashes Mach-O code signatures, package archives and verification evidence, so the packaging and evidence tools now link code that this compiler emitted. A miscompiled SHA-256 could therefore affect both a result and the tool that records it. The fixed digests above and the `sha256sum -c` checks of the evidence archives do not depend on this code.

## Stage 3: the TOML parser

The third module is `src/pkg/toml.sc`, the parser for `safec23.toml` and `safec23.lock`. It is the first ported module that reads whole files written by others: manifests and lockfiles arrive with downloaded packages. It holds scanning, string escapes, integers, table paths, duplicate keys and all resource limits. `src/pkg/toml.c` keeps the C API of `toml.h`.

The C parser built its tree with one allocation per value and freed partial trees on each of its error paths. The Safe C23 parser allocates nothing. It writes nodes that refer to each other by index into an array the caller supplies, and decoded strings into a second one, so a failure leaves nothing to free. The shim gives it `length / 2 + 16` nodes and `length` bytes. No document needs more, and if that were wrong the parser would report an error rather than write past the end. The shim then copies the finished tree into `ScTomlValue`. For the largest accepted file, 1 MiB, the node array is about 40 MiB while parsing runs.

Stage 0 contains nothing from `src/pkg/`, so the bootstrap is still not circular, and the three units link without clashes.

`make selfhost-wf-test` checks for this module:

- `build/safec23` and stage 0 must emit the same `.c` and `.h` bytes, as for the other two.
- `tests/selfhost/toml_harness.sc` must print the same trees and errors through `filcc` and the native backend, and `toml.h` must give the same trees and the expected error text. The cases cover blanks, comments, line ends, escapes, integer bounds, table rules, and each limit at its largest value and one past it.
- For each valid document, every smaller node or byte array must be refused without a trap, and the smallest accepted node array must hold exactly the tree.
- Following a tree through a slice that is one node short must trap on both backends.

The port was also compared once with the C parser of v20.5.0, linked into the same Fil-C program. Results, trees and error text, including truncated error buffers, agreed on 20.8 million inputs: every string of up to four bytes over the TOML punctuation, both sides of every limit, 20,500 TOML and lock files with mutations, and generated documents. Six faults planted in the new parser were each found. That program is not part of the repository, because it needs the old source.

The Safe C23 parser first kept one flaw of the C parser: `"\u0000"` was accepted, and because the C API returns C strings, the value ended there. The key `"a\u0000b"` was read as `a`. Both `\u0000` and `\U00000000` are now errors in strings and quoted keys, with the text `NUL escape is not permitted in strings or keys`. A raw zero byte was already an error anywhere in a file. This is the only input on which the port now differs from the C parser on purpose, and it departs from TOML 1.0, which allows the escape.

## Stage 4: the registry index

The fourth module is `src/pkg/index.sc`, which reads what a package registry sends. It was chosen over the other two candidates because more of it is pure parsing. `lockfile.c` mostly walks directories and checks a tree that `toml.sc` has already parsed, and `manifest.c` resolves paths on disk between its checks.

The module holds the JSON parser with its limits, the checks on `config.json` and on each entry of a package file, the splitting of package files into lines, the rules for registry and download URLs, the path of a package in the index, and the ETag taken from a cached file or a response header. It allocates nothing and builds the same kind of tree as `toml.sc`. An exported function counts the brackets and commas of a text to bound its nodes, so the usual `config.json` needs only a few.

`src/pkg/index.c` is larger than the other shims because it is also the transport: it runs `curl`, writes the cache and reads the files. The two rules that other modules own stay with them. Package names are checked by `sc_pkg_valid_name`, and versions and requirements by `semver.h`. The core tells the shim which fields it accepted before it stopped, so the shim can check them in the original order and report the same first error as before.

Stage 0 contains nothing from `src/pkg/`, so the bootstrap is still not circular, and the four units link without clashes.

`make selfhost-wf-test` checks for this module:

- `build/safec23` and stage 0 must emit the same `.c` and `.h` bytes, as for the other three, and the header must not name the parser's state, its output buffer type or its limits.
- `tests/selfhost/index_harness.sc` must print the same trees, entries, URLs, paths, ETags and errors through `filcc` and the native backend, and `index.h` must give the same results with the expected error text. ETags are the exception: `index.h` does not expose them. Each limit is tried at its largest value and one past it.
- For each valid JSON text, every smaller node or byte array must be refused without a trap. The same holds for every output buffer too small for a path or URL.
- Following a tree through a slice that is one node short, reading the `registry` of a dependency that way, and asking for the path of an empty name, must trap on both backends.

The port was also compared once with the C version it replaces, both compiled into one Fil-C program with their files in memory. Results and error text, including truncated error buffers, agreed on 22.8 million inputs: every string of up to four tokens from a set of 28, both sides of every limit, and generated and mutated JSON, `config.json` and package files, URLs, templates and headers. That comparison includes the two ETag readers. Eighteen faults planted in the new code were each found. That program is not part of the repository, because it needs the old source.

The port first kept two oversights of the C version: a dependency that is not an object, or whose `kind` is not a string, was rejected with an empty error message. Both now have a message. The core holds that text, so the harness compares it on both backends. The transport in `index.c` had more such cases, for paths and URLs that are too long, temporary files and starting `curl`, and these have messages too.

One limit of library units showed up here and is now gone. Two headers written by `--lib-header` could not be included in the same C file if both used a slice type, because each defined `sc_slice_c_uint8_t` and the pinned `filcc` does not accept the repeated definition. Each slice type now has its own guard, and the gate compiles the module headers together in every order. Slices of enums and `_BitInt` at first shared the name `sc_slice_any`, so headers with slices of different enums still conflicted. They now have names of their own, such as `sc_slice_c_enum_Shade` and `sc_slice_bitint_17`, and so do slices of `unsigned long` and other integers spelled with several words, whose names were not valid C before. So do slices of arrays and function pointers. Only slices of `nullptr_t`, and of pointers to or slices of it, still share a name, and a `static_assert` stops headers that disagree about it. Records and enums have no such guard: two units that export the same `struct` or `enum`, for example from a shared include file, still cannot share a C file.

## Stage 5: the dependency solver

The fifth module is `src/pkg/resolve.sc`, which chooses the version of every registry package. It is the last file in `src/pkg/` whose core is mostly computation: the search touches the disk or the network only when it needs a package it has not seen. `manifest.c` still resolves paths between its checks, `lockfile.c` mostly walks directories, and `graph.c` loads, fetches and hashes packages as it goes.

The module holds the search with its limits, the rules for yanked, `filc-c` and too new versions, lockfile pins, the check that a package comes from one registry, and the choice of the failure to report. It allocates nothing.

One library unit cannot call another, because `emit-c --lib` rejects a call to a function that is only declared (`SC0226`). So the solver cannot use `semver.sc`, and it cannot call back into C to load a package either. It is written as a search that stops and asks. `sc_resolve_core_run` returns when it needs a package, needs to know which versions meet a requirement, or needs a longer array. `src/pkg/resolve.c` adds the answer to its tables and calls again with the same search. The solver sees versions only as positions in descending order, so SemVer stays with `semver.h`.

`resolve.c` keeps the manifests, the index and the text of the messages. `resolve.h` is unchanged. Stage 0 contains nothing from `src/pkg/`, so the bootstrap is still not circular, and the five units link without clashes.

`make selfhost-wf-test` checks for this module:

- `build/safec23` and stage 0 must emit the same `.c` and `.h` bytes, as for the other four, and the header must not name the limits. The five headers must compile alone and together in every order.
- `tests/selfhost/resolve_harness.sc`, which includes `semver.sc` and `resolve.sc` in one program, must give the same answers through `filcc` and the native backend. `resolve.h` must choose the same versions from index files on disk, or give the expected error text, also when it is cut short.
- The limits are tried on both sides: 256 and 257 packages, 4095 and 4096 steps back, and 64 and 65 requirements compared for a message.
- One name in two registries must be refused with the names of both, or avoided by an older version, whichever of the two was chosen first.
- A table of matches or of requirements that is one item short must trap on both backends.

The port was also compared once with the C version it replaces, both compiled into one Fil-C program with their registries in memory. Results, error text, truncated error buffers and the order in which packages were loaded agreed on 549,903 generated cases. Twenty-four faults were planted in the new code. Twenty-three were found, there and again by the cases in the repository, and the other does not change what the code does. That program is not part of the repository, because it needs the old source.

Two differences are known. Without an error buffer, the C version took a registry conflict, a failed load or a limit for an ordinary dead end and went on searching. The new one always stops. The matches of each requirement are kept until the end, one byte for each version, so a very large registry takes more memory than before.

Both versions had a gap that is now closed. If a package had been chosen from one registry and a later package needed the same name from another, the solver used the copy it had. A package is now identified by its name and its registry. When a choice puts requirements for one name from two registries in force, the solver takes the choice back, so an older version that avoids the second registry can still be found. If the search fails, it reports the first such pair, whatever else failed. Registries are compared by their number in `resolve.c`, which gives one number to each normalized URL. Compared once with the solver before this change, 45,000 random graphs in one registry gave the same output. On 45,000 more over two registries the new solver agreed with an exhaustive search on whether there is a solution, and its answers were valid.

Two ways to lose track of a registry remained outside the solver. Both are closed:

- `graph.c` found a registry package by its name alone. The solver sees neither a package from a `url` nor the manifest of a registry package, only its index entry, so such a package could get `core` from the wrong registry or in a version it does not accept. `graph.c` now works out the registry of every registry dependency from the manifest that declares it, and compares it and the version requirement with what the solver chose. It does so on every run, also with `--locked`, so a changed lockfile cannot get around it. The solver still does not take the dependencies of a `url` package as inputs. If nothing else needs such a package, the error asks to add it to the app.
- The index had no field for the registry of a dependency, and a published manifest that named one was accepted. `pack` and `registry-add` now refuse a manifest that names one, `index.sc` refuses an index entry that does, and `registry-verify --tarballs` compares the dependencies of each entry with those in the archive.

While closing these, a `path` dependency in a downloaded archive was found to reach directories outside the package cache. It must now stay in its archive.

## Stage 6: the target table

The sixth module is `src/common/target.sc`: the facts about the five targets, the lookup of a `--target` name and the list of targets in `--help`. It is small and does no more than a table did before. It was chosen because it is the first module from the core of the compiler, which stage 0 needs too.

### Two implementations of one header

The modules before this one are not in stage 0, so stage 0 could emit them without having them. Stage 0 cannot do anything without a target. It therefore keeps the C table, and each compiler links its own:

| | Stage 0, `build/safec23-stage0` | Stage 1, `build/safec23` |
|---|---|---|
| Table and lookup | `src/common/target.c` | `src/common/target.sc`, emitted by stage 0 |
| C API of `target.h` | `src/common/target.c` | `src/common/target_host.c` |

`target.c` did not change. `target_host.c` finds the host with `#if`, checks for null pointers and converts the result to `ScTargetInfo`. It leaves `x86_avx2` false, since only `options.c` sets it. Its `static_assert`s compare the values of the enums and the place and size of every field, so a field added to one side alone does not compile. `target.h` and its callers are unchanged.

The price is a second copy of the table. A change to a target must be made in both, and the gate fails if they differ.

### Strings with a terminator

C callers use the triple and the help text as C strings. Two forms were tried through `--lib-header`, `filcc` and the native backend:

- A function that returns `const char *_Static` gives C a plain `const char *`. But the module cannot read such a string itself: `sc_bytes` takes only a literal (`SC0225`), and a raw pointer cannot be indexed (`SC0202`). The lookup would need a second copy of each triple.
- `const uint8_t[_Slice]` with an explicit `\0` in the literal, as in `"aarch64-macos\0"`, serves both. The length counts the terminator, so the lookup compares all but the last byte, and `target_host.c` passes on the pointer.

The second form is used. A static slice cannot be initialized (`SC0214`), so the triples are not in the static table. A function returns them from a local array, which also makes a target past the last trap.

### The gate

`make selfhost-wf-test` checks for this module:

- `build/safec23` and stage 0 must emit the same `.c` and `.h` bytes for all six modules, for the host and with each of the five `--target` values. The two stages use different tables, so this also compares the tables in use. Three targets change what is emitted for `toml.sc` and `index.sc`.
- `tests/selfhost_target.c` includes `target.c` under other names and compares it with the shipped table: all 19 fields of each target, the terminators, the help text, null pointers, and 3055 names that must be refused without writing the result. These include every name one edit away from a triple.
- Both tables must choose the same target on each of the five hosts. The host macros are defined after the system headers, so this needs no other machine.
- `tests/selfhost/target_harness.sc` must print the same through `filcc` and the native backend as `target.c` holds. A target past the last must trap on both.
- The header must not name the table, its size or the private functions, and the six headers must compile together in every order.

Six headers have 720 orders, which took about 35 seconds. Seven would have 5040. Since [stage 7](#stage-7-the-bit-sets) the gate uses a bounded set of orders instead: all headers forward and in reverse, and every ordered pair. A conflict between two headers shows in one of the pairs.

## Proof policy for pinned core leaves

Several proofs under `verification/` read the C source of a small core module, or its preprocessed `.i` file, and are pinned to its text. Two kinds of gate do this:

| Pinned by | Modules |
|---|---|
| Live gates, which `make verify-proofs` and `make safety-validation` run | `bitset`, `arena` and `intern` in `src/common/`, and `parse` in `src/front/` |
| The archive only, GD20 to GD44, which runs with `VERIFY_HISTORICAL_ARCHIVE=1` | `span`, `diag`, `lex` and `pp` |

`span` and `diag` have no pins in a live gate. The archive describes the sources of its time and also reads some of the live modules. `target` had no pins of either kind.

If such a module were ported as `target` was, its C file would stay in the repository for stage 0. The proof would still read that file and still pass, but about code that `build/safec23` does not contain. So this rule applies:

**Before a pinned module is ported, its proofs must verify the code that `build/safec23` links.** That is one of:

1. the `.sc` source, or
2. the preprocessed `.i` file of the unit that stage 0 emits from it, built from the same bytes that are linked.

The change that ports the module must also move its proofs. A proof that reads only the stage 0 C file may be kept for stage 0, but must say so and does not count as evidence for the shipped compiler. A proof that cannot be moved yet blocks the port. Comparing the two implementations, as the gate does for `target`, is a test and does not replace the proof. For a `--lib-split` bundle, every linked C host adapter and every emitted `.sc` partition that participates in the pinned contract must be compiled from its preprocessed `.i` file (`foo.i` -> `foo.o`) and verified together, with the Stage 0 C23 twins exercised as negative controls.

## Stage 7: the bit sets

The seventh module is `src/common/bitset.sc`: the word loops of the bit sets in the borrow checker, the region checker and the back ends. It is the first module that live proofs read, and the first use of the policy above in its second form.

### Two implementations again

Stage 0 needs bit sets to check any module, so each compiler links its own, as with `target`:

| | Stage 0, `build/safec23-stage0` | Stage 1, `build/safec23` |
|---|---|---|
| Word loops | `src/common/bitset.c` | `src/common/bitset.sc`, emitted by stage 0 |
| Allocation and C API of `bitset.h` | `src/common/bitset.c` | `src/common/bitset_host.c` |

`bitset.c`, `bitset.h` and the callers did not change. `bitset_host.c` computes the number of words, allocates them, and passes each set to the module as a slice of `num_words` words. Its `static_assert`s compare the two forms of a set.

The loops take the length from the slice, and the operations on one bit also take `num_bits`. A bit at or past `num_bits` returns before a word is read, as in `bitset.c`. Lengths of zero need no special case.

C callers may pass the same set twice. This needs no guard: a loop reads both words before it writes one, and the emitted slices are passed by value without `restrict`. Safe C23 callers cannot do it at all (`SC0401`).

### What the proofs read

`bitset_sc.o` and `bitset_host.o` are compiled from `build/obj-release/selfhost/bitset_sc.i` and `build/obj-release/common/bitset_host.i`, not from the sources a second time. `make verify-filc-policy` checks this, and that `build/safec23` links them and not `bitset.o`. Five live checks read these two files: `--bitset`, `--loan-state` and `--borrow-transfer` of `check_validator_input`, `gd15_helpers` and `gd17_source`.

The emitter wraps comparisons, shifts, subscripts and compound assignments in statement expressions. `verification/bitset_units.h` replaces each known wrapper by the C it stands for. A wrapper must match in every token. One that does not stays as it is, and its reserved names then refuse the whole unit, so a changed or missing check is never read as a check. A checked and an unchecked subscript stay distinct in the result.

The five checks then share these steps:

1. Both units must match from the first slice type to the end. No other function or statement is accepted.
2. No subscript can be out of range, and so no check in the module can fail, for a set whose words `sc_bitset_new` allocated for its `num_bits`. The slice length must be that number of words, a bit below `num_bits` must be in word `bit >> 6`, and every loop must stop at the length of each slice it reads.
3. 68 changes must be refused: each bounds check changed in three ways, each shift check weakened, each guard and loop bound moved by one, another shift and mask, the lengths in `bitset_host.c`, and stage 0's `bitset.i` in place of either file or both.

After that each check reads the operators of the functions it needs, and its own inductions and mutations are the same as before. Two steps changed with the code. Equality is now a scan of the words instead of `memcmp`, and clearing a set is a loop instead of `memset`, so these two no longer assume what the C library does.

The inductions cover allocation, set, test, clear all, union, equality and common bits. Clear, copy, intersection, difference and count have no induction, as before. Their text is fixed and their subscripts are proved in range, and the gate compares what they return with `bitset.c`. The premise that `num_words` belongs to `num_bits` is a property of the callers and is not proved here. Every set in the compiler comes from `sc_bitset_new` or `sc_bitset_clone`, or takes both numbers from one that does.

### The gate

`make selfhost-wf-test` checks for this module:

- `build/safec23` and stage 0 must emit the same `.c` and `.h` bytes for all seven modules, for the host and with each of the five `--target` values.
- `tests/selfhost_bitset.c` includes `bitset.c` under other names and compares it with the shipped functions at widths 0, 1, 63, 64, 65, 127, 128, 129, 256 and 1000. The 8253 comparisons include bits out of range, sets of different widths, bits past the width, and every operation on a set with itself. The same comparison must find a fault in each of 12 operations.
- `tests/selfhost/bitset_harness.sc` must print for 840 pairs of sets what `bitset.c` returns, through `filcc` and the native backend. A bit whose word is not in the slice must trap on both.
- The header must not name the two private functions.

Header orders are bounded from this stage on. Each header compiles alone, all seven forward and in reverse, and every ordered pair: `n(n-1) + 2`, or 44 for seven. Each compile uses the types and functions of every header it includes. A slice type that two headers define under one guard must have the same bytes in both, so which header comes first makes no difference.

## Stage 8: the lexer

The eighth module is `src/front/lex.sc`, the lexer. It is the first module of the front end, and the largest part of stage 0 to be written in Safe C23 so far.

### Two implementations again

| | Stage 0, `build/safec23-stage0` | Stage 1, `build/safec23` |
|---|---|---|
| Scanning, keywords, numbers, escapes, operators, names of kinds | `src/front/lex.c` | `src/front/lex.sc`, emitted by stage 0 |
| Token vector, interning, float conversion, messages | `src/front/lex.c` | `src/front/lex_host.c` |
| Joining lines that end in `\`, and places in the source | `src/front/splice.h` | `src/front/splice.h` |

`lex.c`, `lex.h`, `token.h` and the callers did not change. A change to the language's tokens must be made in both, and the gate fails if they differ.

`sc_lex_core_next` reads one token and moves a cursor. The result is one flat structure, since an untagged union is refused (`SC0201`): the kind, the place of the token, the decoded value of an integer or a character, the flags of `ScToken`, and the place and nature of its text. The text is a name, a string or the digits of a float. A status says what is wrong and a third span says where. The two statuses for integers come with a token, and the other four end the source, as in `lex.c`.

`lex_host.c` turns that into an `ScToken`. It interns a string without escapes straight from the source. A float, or a string with escapes, is first copied by the module into 128 bytes on the stack, or into an allocation if it is longer, so nothing is cut short. Its `static_assert`s compare all 118 kinds, and a status without a message does not compile.

### What the dialect asked for

- A static slice cannot be initialized (`SC0214`), so the keywords are not a table. A `switch` on the length of a name leads to at most 12 comparisons. This is also why it is faster than `lex.c`, which walks a table of 61 for every name.
- The name of an operator is its text, so its length comes from `sc_lex_core_kind_name`. Brackets and digraphs are the exception: `[[` and digraphs do not have one spelling, so `bracket_or_digraph` returns their length.
- C joins a line that ends in `\` with the next one before it looks for tokens. `src/front/splice.h` does that once, for both lexers: the module reads the joined text, and `lex_host.c` turns the place of each token and error back into the one in the source. A source without line splices is read as it is. So names, numbers, strings, comments and operators can all go on in the next line, and no function of the module has to know. The module only tells the host where each `//` comment is, and the host warns if it took in a line of code.
- Bytes past the end read as 0. No comparison is with 0, so a NUL in the source is still an unexpected character.
- The harness could not pass a buffer and a separate length to `sc_write_stdout` (`SC0225`). It makes a slice of the used part first.

No rule had to be relaxed and the module has no `__unsafe`.

### What still reads lex.c

No live gate has a proof about the lexer. The archive does: GD22 to GD44 read `lex.c` or its `.i` file. Those proofs describe the sources of their time. From this stage on `lex.c` is only in stage 0, so by the policy above they are not evidence about the lexer that `build/safec23` links. `gd26_fault` still includes `lex.c`, and leaves out both parts of the shipped lexer.

### The gate

`make selfhost-wf-test` checks for this module:

- `build/safec23` and stage 0 must emit the same `.c` and `.h` bytes for all eight modules, for the host and with each of the five `--target` values. The two stages use different lexers, so this also compares them on every module.
- `tests/selfhost_lex.c` includes `lex.c` under other names and compares it with the shipped lexer: the 16 fields of each token with all bits of its value, the names it interned and their numbers, the result, the text of every message, the span of every error, `sc_lex_is_pp_number`, and the names of all 65536 values of a kind. The texts are 390 edge cases in ten surroundings each, every string of up to three to five bytes over six alphabets, about a thousand source files of the project, and 48 mutations of each. A change to any one field of a token must be seen. Both lexers join lines with the same code, so another check does not rely on their agreement: a line splice at any place of an edge case, with LF or CR LF, must change where the tokens and errors are, by its length, and nothing else.
- `tests/selfhost/lex_harness.sc` must print for 993 of those texts what `lex.c` makes of them, through `filcc` and the native backend. A cursor past the end gives the last token on both, and a buffer that is too small for a float or a string traps on both.
- Six sources, one for each message, must give the same output from both compilers.
- The header must not name the private functions. The eight headers compile together in 58 orders.

34 faults planted in `lex.sc` were each found by these comparisons. The first run missed one, an exponent marked with an uppercase `P`, and an alphabet was added for it. Tokens past 4 GiB, whose places need the high words, were compared once by hand and agree. The gate does not repeat that.

| Lexing 2.69 MB of the compiler's sources, 507967 tokens | Before | After |
|---|---|---|
| Best time | 174 ms | 85 ms |
| Per token | 343 ns | 168 ns |

## Stage 9a: the #if evaluator

The ninth module is `src/front/pp_eval.sc`, which evaluates the integer expressions of `#if`, `#elif` and `#embed limit(...)`. The preprocessor is done in two steps, because most of `pp.c` is macro expansion, which allocates and shares token lists. The evaluator needs none of that.

### One pp.c, two evaluators

| | Stage 0, `build/safec23-stage0` | Stage 1, `build/safec23` |
|---|---|---|
| Macros, `defined`, `#embed`, character values, messages, stack check | `src/front/pp.c` | `src/front/pp.c` |
| Precedence, arithmetic, signs, depth, the token at fault | `src/front/pp_eval.c` | `src/front/pp_eval.sc`, emitted by stage 0, with `src/front/pp_eval_host.c` |

`pp_eval.h` is the boundary. `pp.c` turns each expanded token into a kind, a 64-bit value and a sign, and passes them with the depth allowed. It gets back a value, a status and the position of the token at fault, and it has a message for each status. `pp_eval.c` is the code that was in `pp.c`. A change to the rules must be made in both evaluators, and the gate fails if they differ. The `static_assert`s of `pp_eval_host.c` compare all 32 kinds and 17 statuses.

### The stack

The C evaluator called `sc_recursion_enter` at every level, which counts the depth and looks at the stack. A Safe C23 module can count but cannot see the stack, so `pp.c` now checks it once, before the call.

What `sc_recursion_enter` keeps free is 256 KiB. That is enough for depth 256 in a release build, where a level takes about 290 bytes. In a debug build it takes 11 KiB, and depth 256 takes 2.8 MiB. Without a larger allowance, a debug compiler with a stack between 352 KiB and 2.8 MiB ran out of it inside the module. So the check asks for 1 KiB for each level, or 16 KiB without optimization, on top of the 256 KiB. The levels are at most the depth allowed and at most one more than the number of tokens, so an ordinary `#if` asks for little. The module itself refuses more than 256 levels, whatever its caller allows.

This makes one difference. At depth 256 a release build needs a stack of 576 KiB, where 384 KiB was enough. A debug build needs 4.5 MiB in place of 1.75 MiB. With less, the error is `SC0011` as before.

### What the dialect asked for

- `pp_eval.h` and the module have separate token types, and C does not allow one to be read as the other. `pp_eval_host.c` copies them, into 64 tokens on the stack or an allocation if there are more.
- The parser keeps its state in one structure that holds the slice of tokens, and the functions that need an operator take its position. The bounds check on that slice is the only one there is.
- Mutual recursion, `ckd_add` and its relatives, and a switch over an enumeration needed no change.

No rule had to be relaxed and the module has no `__unsafe`.

### The gate

`make selfhost-wf-test` checks for this module:

- `build/safec23` and stage 0 must emit the same `.c` and `.h` bytes for all nine modules, for the host and with each of the five `--target` values.
- `tests/selfhost_pp_eval.c` includes `pp_eval.c` under other names, and `pp.c`, whose every call goes to both evaluators. Value, sign, status and the token at fault must be the same. 235 expressions have their answer written beside them, and all 256 characters are tried on each target. Every operator is applied to every pair of 44 boundary values and compared with exact 130-bit arithmetic, alone and in six places where it is evaluated or not. Every sequence of up to three tokens, every sequence of up to six from the eight that shape an expression, and 300 thousand random expressions follow. The nestings go to each limit and past it, up to 256 levels accepted and 257 refused.
- `tests/selfhost/pp_eval_harness.sc` must print for 5051 of those lines what `pp_eval.c` makes of them, through `filcc` and the native backend. An expression that stops too soon is an error on both, and asking for an operator past the end of the tokens traps on both.
- 18 sources, with at least one for each message, must give the same output from both compilers.
- The deepest `#if` is compiled with 31 stack sizes from 128 KiB to 2 MiB. Each must accept it or refuse it with `SC0011`.
- The header must not name the parser's state or its private functions. The nine headers compile together in 74 orders.

52 faults planted in `pp_eval.sc` were each found by these comparisons, two of them because the module's own checks trapped.

The change was also compared once with the `pp.c` before it. Tokens and messages agreed for 160 thousand random files, on all five targets and with several depth limits, for both evaluators. Of 30 thousand random expressions, `filcc -E` gave every one of the 25 thousand accepted the same value and sign. The 4867 refused are errors or overflow warnings in `filcc`, except for 367: shifts by 64 or more or of a negative value, and one `INT64_MIN % -1`. MemSafeC refuses those on purpose. These programs are not part of the repository.

### What still reads pp.c

No live gate has a proof about the evaluator. The archive does: GD27 and GD29 quote its text in `pp.c`. Those proofs describe the sources of their time.

Stage 9b, below, is macro expansion.

## Stage 9b: macro expansion

The tenth module is `src/front/pp_expand.sc`, the table of macros and their expansion. It completes the preprocessor's core. What stays C in `src/front/pp.c` is the directives, files, `#include` and `#embed`, and the messages of `#if`.

### One pp.c, two expanders

| | Stage 0, `build/safec23-stage0` | Stage 1, `build/safec23` |
|---|---|---|
| Directives, files, `#embed`, `#if` | `src/front/pp.c` | `src/front/pp.c` |
| The table, calls, arguments, `__VA_OPT__`, hide sets, rescanning, the budget | `src/front/pp_expand.c` | `src/front/pp_expand.sc`, emitted by stage 0, with `src/front/pp_expand_host.c` |
| The text of `#` and `##`, names, messages | `src/front/pp_expand.c` | `src/front/pp_expand_host.c` |

`pp_expand.h` is the boundary. The expander keeps the macros, so `pp.c` passes only definitions and lines. `pp_expand.c` is the code that was in `pp.c`. A change to the rules must be made in both expanders, and the gate fails if they differ. `sc_pp_check_body` in `pp.c` has the rules of `#` and `__VA_OPT__` too, because it checks a body before any call, so a change to those must also be made there.

### How it works without recursion or allocation

The C expander called itself for every argument and allocated a list for each. The module has six arrays, which the C side owns and which are used as stacks. An argument that has to be expanded suspends the list around it as a frame. What the argument adds to the arrays is above what the suspended lists have.

The module stops in three cases, as the dependency solver does: it needs a longer array, the token that `##` makes, or the string that `#` makes. The C side answers and calls again. A token in the module is 40 bytes: two numbers that refer to the C side's tokens, one for its value and one for its place, then its hide set, name and kind. The C tokens themselves never cross the boundary.

Hide sets are lists of nodes in one array. A node never changes, so sets share their ends, and tokens with the same set share the result of a union. The nodes start again with each line.

### What is different

- Arguments inside arguments no longer use the C stack. `SC0011` for too much nesting comes at the same depth as before. The other `SC0011`, for a stack that is too small, can no longer come from the arguments of macros.
- It is faster, because no list is allocated for each call and each argument. Processor time of `sc_preprocess_file`, best of five, both built with `-O2`:

| Input | `747c27a` | Stage 9b |
|---|---|---|
| 300 macros that pass 1000 tokens along | 257 ms | 22 ms |
| 36 thousand calls of 800 macros, with `#`, `##` and `__VA_OPT__` | 871 ms | 300 ms |
| 40 thousand lines with one object-like macro each | 472 ms | 280 ms |
| 20 thousand macros defined, used and removed | 294 ms | 177 ms |

Tokens, spellings, messages and the work counted against the limit are the same.

### What the dialect asked for

- A Safe C23 module cannot call C (`SC0226`) and cannot stop in the middle of a recursion, so the frames are explicit and `now.phase` says where to go on.
- One structure holds the arrays and another the state. They are separate parameters because the first is only read: its slices do not change during a call, but their elements do.
- The module asks for room before it writes. If it asked for too little, the bounds check on the write would trap.

No rule had to be relaxed and the module has no `__unsafe`.

### The gate

`make selfhost-wf-test` checks for this module:

- `build/safec23` and stage 0 must emit the same `.c` and `.h` bytes for all ten modules, for the host and with each of the five `--target` values.
- `tests/selfhost_pp_expand.c` includes `pp_expand.c` under other names, and `pp.c`, whose every definition and line goes to both expanders. Every field of every token must be the same, and so must its spelling, the messages, the names interned and the work counted. 176 sources have their expansion or error written beside them. The budget, the longest spelling, all spellings together and the depth are tried on both sides of their limits. 30 thousand random sources and every `.sc` and `.c` file of the repository follow.
- `pp.c` checks a body where it is defined, so four of the expander's errors can no longer come from a source: a `#` without a parameter, and a `__VA_OPT__` without its `(`, without its `)` or inside another one. The expanders keep them. The test hands both some bodies that `pp.c` would refuse, in written cases and in half of the random sources.
- `tests/selfhost/pp_expand_harness.sc` must print for 454 of those lines what `pp_expand.c` makes of them, through `filcc` and the native backend. Each line is run again with every smaller budget, up to 48, and with depths 0 to 3, which makes 8989 runs. Every array is only as long as the module asked for. Five numbers that go past the end of an array trap on both backends.
- Nine sources, one for each message that a short one can give, must give the same output from both compilers. `pp.c` reports those four before an expander is called.
- The header must not name the module's constant or its private functions. The ten headers compile together in 92 orders.

`make pp-wf-test` links the shipped expander and looks at its arrays each time it stops. [The written induction](verification/pp-wf-induction.md) says what must hold there.

97 faults were planted in `pp_expand.sc`. The comparisons, the harness and the watched arrays found 93. The other four change nothing that `pp.c` lets through: it refuses `__VA_ARGS__` in a macro that is not variadic, an unused argument is never looked at, a `#` and its parameter differ in no field that the string takes, and the token before those of a `__VA_OPT__` is always its `(`. Five of the 93 were found only after the written cases were extended.

The change was also compared once with the `pp.c` before it. Tokens and messages agreed for 1.1 million random files. For 175 thousand of them `filcc -E` gave the same breakdown for both: 148559 the same text, 24846 refused by both, and 1494 different, which are the same files before and after. Most of those are joins that `filcc` accepts and MemSafeC refuses, or `..`, which MemSafeC takes as one token. These programs are not part of the repository.

## Stage 11: checked compiler bundles and production storage cutover

The eleventh and twelfth checked compiler modules are `src/common/arena.sc` and `src/common/intern.sc`. Unlike the first ten standalone modules, the interner calls the checked arena directly (`arena_append`), so they are checked together as a single semantic graph and emitted as a two-module `--lib-split` storage bundle under [ADR 0011](adr/0011-checked-compiler-bundles.md).

### Split bundle architecture and Stage 0 twins

| | Stage 0, `build/safec23-stage0` | Stage 1, `build/safec23` |
|---|---|---|
| Checked storage logic | `src/common/arena.c`, `src/common/intern.c` | `src/common/arena.sc`, `src/common/intern.sc` emitted with `--lib-split --lib-exports=src/common/storage.exports` |
| Allocation and C API (`arena.h`, `intern.h`) | `src/common/arena.c`, `src/common/intern.c` | `src/common/arena_host.c`, `src/common/intern_host.c` |

`src/common/storage.exports` exposes exactly five C-callable entry points (`storage_plan`, `storage_copy`, `storage_init`, `storage_rehash`, and `storage_intern`). `arena_append` remains hidden at link time and is called directly only by `intern.sc` inside the checked bundle. Stage 0 preserves `src/common/arena.c` and `src/common/intern.c` as its C23 twins; `build/safec23` links only the four release storage units (`arena_host`, `intern_host`, `arena_sc`, and `intern_sc`).

The ten standalone modules (`semver`, `sha256`, `toml`, `index`, `resolve`, `target`, `bitset`, `lex`, `pp_eval`, `pp_expand`) keep their existing per-module rules and produce 20/20 byte-identical `.c`/`.h` emissions across stages. The storage bundle adds a 6-file Stage 0/1 fixed point across the host and all five `--target` triples.

### Verified 11.4b production cutover evidence (musl CI)

Production admission of the split storage bundle was verified at commit `79e4f2f057ca4baf4f68b727a81120fcd7cb5db1` by GitHub Actions `safety.yml` Run #175 (`52634658254`):

- **CI outcome:** `SUCCESS` in 30m 15s (safety job 30m 11s), 7/7 validation gates passed, 0 omitted cases, `linux-safety-validation` artifact SHA-256 `5f844f522509fff4a6fb5e53c507a78f69f6d5526c4e9ee11243dcc6ab8333bc`.
- **Linked proof units:** All four production storage objects (`arena_host`, `intern_host`, `arena_sc`, `intern_sc`) are compiled from their preprocessed `.i` files (`foo.i` -> `foo.o`) and verified directly by the live proof gates.
- **Negative controls & proof validators:**
  - 76 storage mutations + 4 Stage 0 twin substitutions rejected by the ownership/storage proof checks.
  - 255 GD17 incomplete-state rejections.
  - 489 GD19 refusals and verified 229-byte 6-digest certificate binding the linked units.
  - 68+2 preserved bitset controls unchanged.
  - 75/75 refinement hashes matched.
- **Fixed point, symbols & incremental builds:** 20/20 byte-identical standalone emissions, 6-file storage bundle fixed point across the host and five target triples, linked executable symbol audit confirming `arena_append` stays hidden and Stage 0 twins are absent, and isolated real-Makefile incremental rebuild checks.

## Stage 12: extended storage qualification

Stage 12 extends qualification of the production checked storage bundle at commit `be9fcfc6a66161e87d09da66f8d1ba4a446db755` (direct parent `79e4f2f057ca4baf4f68b727a81120fcd7cb5db1`).

**Verification scope distinction:** Commit `79e4f2f` is verified by musl CI (Run #175 above). Commit `be9fcfc` has passed 8/8 local glibc gates under Fil-C 0.687 (`36f07a2`)—all seven `safety-validation` gates with zero omissions plus `verify-filc-policy` (314 commands)—with musl CI pending workflow dispatch on `selfhost/stage12-storage-qual`.

### P0 and P1 qualification coverage (`be9fcfc`)

- **P0 dual-backend parity (`tests/selfhost/storage_growth.sc`):** Exercises the actual `arena.sc` and `intern.sc` sources with identical Fil-C and native traces across 80 inserts (including zero-length and embedded-NUL keys), 80 lookups, 3 entry-array expansions, and 2 full rehashes.
- **P0 stale-view survival across forced moves (`tests/selfhost/storage_stress.c`):** Intercepts host allocations so every entry-table growth moves to a fresh allocation before freeing the old buffer, verifying every live spelling pointer, length, hash, byte, NUL terminator, and checked view after each move and rehash.
- **P0 arena lifetime discipline:** 12 destroy/reset/reuse cycles verify that resets are blocked while borrowed, the interner is destroyed before reset, previous slabs are released, and the newest head chunk is retained and reused across fresh interner initializations.
- **P1 scale stress & independent reference model:**
  - **100k keys** (run in the default `selfhost-wf-test` suite): 13 forced moves, 13 duplicate-triggered rehashes, 610 slabs, 24 oversized spellings, 3,125 typed records, embedded-NUL keys, 274,115 modeled probe steps.
  - **1M keys** (isolated stress qualification, kept outside the default suite): 16 forced moves, 16 duplicate-triggered rehashes, 6,108 slabs, 244 oversized spellings, 31,250 typed records, embedded-NUL keys, 2,209,370 modeled probe steps.
  - Both scales reconstruct and match an independent ID-ordered linear-probing and chunk-accounting reference model before comparing summaries across isolated processes.
- **`union_find.c` isolation:** Moved `src/common/union_find.c` out of production and Stage 0 `COMMON_SRCS` into `m0_common_test` only, enforced by `verify-filc-policy` (314 commands) and verified with zero `sc_uf_`/`union_find` symbols in the compiler executables.

### Checked storage vs. Stage 0 C benchmark comparison (`be9fcfc`, local glibc Fil-C 0.687)

Five isolated fresh processes per workload and variant in alternating pair order, reporting medians (checked storage hosts + split objects vs. Stage 0 C23 twins linked against the same release compiler objects):

| Workload | Variant | Wall (ms) | CPU (ms) | Peak RSS (KiB) | Allocs | Rehashes | Rehash (ms) | Peak `StorageEntry` reserve |
|---|---|---:|---:|---:|---:|---:|---:|---|
| 100k keys | Checked storage | 70.35 (+20.3%) | 127.66 | 88,144 (+15,432) | 1,248 | 13 | 1.173 | 3 MiB (131,072 cap) |
| 100k keys | Stage 0 C | 58.46 | 99.12 | 72,712 | 1,248 | 13 | 1.234 | 0 |
| 1M keys | Checked storage | 711.40 (+25.1%) | 1,416.03 | 348,520 (+120,280) | 12,250 | 16 | 10.517 | 24 MiB (1,048,576 cap) |
| 1M keys | Stage 0 C | 568.78 | 1,193.76 | 228,240 | 12,250 | 16 | 11.773 | 0 |
| Self-host emit | Checked storage | 359.68 (+7.0%) | 483.20 | 123,504 (+1,988) | 5,991 | 1 | 0.003911 | 12 KiB (512 cap) |
| Self-host emit | Stage 0 C | 336.06 | 449.71 | 121,516 | 5,991 | 1 | 0.003354 | 0 |

The logical `StorageEntry` reservation accounts for 3 MiB at 100k keys (131,072 capacity), 24 MiB at 1M keys (1,048,576 capacity), and 12 KiB during whole-compiler self-host emission (512 capacity); the remaining peak RSS delta—particularly at 1M keys (+120,280 KiB total vs. 24 MiB logical view reserve)—includes allocator behavior and Fil-C runtime overhead rather than logical view storage alone.

## Stage 13: source spans and diagnostics engine cores

Stage 13 self-hosts the source-span core (`src/common/span.sc` + `src/common/span_host.c`) and the diagnostics engine core (`src/common/diag.sc` + `src/common/diag_host.c`) as the 11th and 12th standalone `SELFHOST_HOSTS` modules, while keeping the two-module `--lib-split` storage bundle (`build/selfhost/storage/`), all live storage/bitset proof units, and the Stage 0 C23 twins (`src/common/span.c`, `src/common/diag.c`) completely untouched.

### Stage 13a: source spans (`6f02175`, GitHub musl CI verified)

- **Host/core boundary:** `src/common/span.sc` (zero `__unsafe`, zero heap allocation, explicit unsigned range comparisons without `<stdckdint.h>`/`ckd_*` macros) implements checked line-start indexing, binary-search line/column lookup, CRLF-safe line slicing, capacity-doubling planning, overflow-safe span merging, and explicit-length source deduplication. `src/common/span_host.c` keeps the exact `span.h` ABI, filesystem I/O, heap ownership, NUL-terminated copies, and `ScSourceManager` lifecycle in C.
- **Qualification & musl CI verification:** Verified at commit `6f021759dc47671e725794ee3f3f6c1c75f6b21f` by GitHub Actions `safety.yml` Run #180 (`53033916846`, `SUCCESS`, 7/7 safety gates passed, 0 omitted cases, `linux-safety-validation` artifact SHA-256 `45275420c667642cb0be1e154a1fd2939082d6fd1ecb6de723cbc630bd13340b`). `tests/selfhost_span.c` and `tests/selfhost/span_harness.sc` cover 9 edge-case families (17 buffers, 432 differential comparisons against Stage 0 `span.c`, 16 merges, 8 planted faults detected, 50 dual-backend queries, 3 OOB slice traps) and 5-target Stage 0/1 byte fixed point (`0` target divergences).

### Stage 13b: diagnostics engine (`8f2897e` + `3292eec`, GitHub musl CI verified)

- **Host/core boundary & `diag_codes.c` exclusion:** `src/common/diag.sc` (zero `__unsafe`, zero heap allocation, explicit unsigned bounds) implements severity naming, the `sc_diag_emit` state machine, overflow-safe caret/indent planning (eliminating the `diag.c:85` `uint32_t` wrap hazard), tab-preserving gutter filling, edit-suggestion gating, recursion-step planning, error predicates, and checked recursion-limit decimal formatting. `src/common/diag_host.c` preserves the exact `diag.h` ABI, `_GNU_SOURCE` ordering before `<pthread.h>`, Linux stack-floor probing, `FILE *` formatting, variadic `sc_report_error`, `offer_edit` callback dispatch, and `diag_codes`/`srcmgr` lookups. `src/common/diag_codes.c` remains in C because it is a static read-only diagnostic catalog table containing NUL-terminated C string literals with no mutable state or parser logic.
- **Musl lifetime fix (`3292eec`):** Run #182 (`53049633719`) on `8f2897e3d919cd23b25ec2b7759093cdaecdda90` caught a real POSIX `open_memstream` lifetime bug in `tests/selfhost_diag.c` under musl Fil-C: `mem_open()` previously passed addresses of a local `MemStream` (`&m.data`, `&m.size`) to `open_memstream()` and returned the struct by value, leaving dangling `bufp`/`sizep` pointers across stream lifetime. Commit `3292eecb811567140f97c50c70c4a50a2c5f20e7` changed `mem_open` to initialize caller-owned `MemStream *` storage in place across all 16 call sites.
- **Qualification & musl CI verification:** Verified at commit `3292eecb811567140f97c50c70c4a50a2c5f20e7` (fast-forwarded onto `main`) by GitHub Actions `safety.yml` Run #183 (`53063213682`, `SUCCESS` in `31m 28s`, safety job `31m 23s`, 7/7 safety gates passed, 0 omitted cases, `linux-safety-validation` artifact SHA-256 `eb2d7dd7fabe80e197d219591dd79e82486c33b557c6536d45f0bd03cb7e13c8`). Covers 11 edge-case families (30 comparisons against Stage 0 `diag.c`, 10 planted faults detected, 59 dual-backend harness queries, 4 OOB traps), 5-target Stage 0/1 byte fixed point (`0` target divergences), the 134-order header matrix (`12 * 11 + 2`, 47 shared slice definitions), 22/22 unchanged prior standalone emissions, 6/6 unchanged storage bundle outputs, and all live proof controls (`verification/storage_units.h`, `verification/bitset_units.h` 68+2 controls, `verification/report.c` 75/75 hashes).

## Stage 14: standalone preprocessor core

Stage 14 self-hosts the preprocessor core (`src/front/pp.sc` + `src/front/pp_host.c`) as the 13th standalone `SELFHOST_HOSTS` module (Option B) across commits `f4906ecaae18cd1f6c5ef78a467be786a3ffedd0`, `f38de243c648fce6e2e3023f66b6a00ab7132450`, and `49eb1791599379b09c1c96b29e5eb10fc69a5544` (fast-forwarded onto `main` at `49eb179`), bringing the compiler to 15 checked modules (13 standalone + the frozen 2-module `--lib-split` storage bundle).

**GitHub Actions musl CI verification:** Verified at `49eb1791599379b09c1c96b29e5eb10fc69a5544` by GitHub Actions `safety.yml` Run #185 (`53068380744`, `SUCCESS`, 7/7 safety gates passed, 0 omitted cases, `23m 2s` total / `22m 59s` safety job, `linux-safety-validation` artifact SHA-256 `a0165129ed99ab8a0216bd5d672f5bebc215d4f5ea7641f5cd8c68d28cf5d876`), after which `main` fast-forwarded to `49eb179`.

### Standalone rationale and host/core boundary

- **Why standalone (not bundled):** `pp_host.c` orchestrates C-side file I/O (`sc_srcmgr_load_file`), `ScTokenVec` ownership, and the existing standalone `lex_host`, `pp_eval_host`, and `pp_expand_host` C APIs without needing hidden cross-partition Safe C23 calls into `build/selfhost/storage/`. Keeping `pp.sc` standalone preserves 24/24 byte-identical prior standalone module emissions, 6/6 byte-identical storage bundle outputs (`split == 1`), and zero churn to live storage/bitset proof units.
- **Core (`src/front/pp.sc`):** Zero `__unsafe`, zero heap allocation, and explicit unsigned range comparisons (no `<stdckdint.h>`/`ckd_*`) for byte-identical emission across glibc, musl, and all five targets: POD `struct PpTok` view, directive keyword classification, curated standard header & limit checks, conditional-stack state machine (`SC_PP_MAX_IF_DEPTH = 64`), `#define`/`#undef` validation (`SC0029`), `pp_scan_defined`, `pp_eval_kind`, `#embed` parameter & limit validation (`SC0030`, 16 MiB cap), `#line` operand validation (`SC0029`), include-depth (`SC0020`) & overflow-safe eval stack budget, strict-progress `pp_next_span`, checked `pp_join_path`, and line-splice-stripping angle-header assembly.
- **Host (`src/front/pp_host.c`) & white-box cutover:** Preserves exact `pp.h` (`ScPpOptions`, `sc_preprocess_file`) ABI, compile-time `static_assert` parity against `pp_sc.h`, 4-tier include/`#embed` search, `<stdint.h>` shared `builtin_file` caching, `pp_expand_host` / `pp_eval_host` integration (preserving 1 MiB spelling / 64 MiB total caps), Linux `__builtin_frame_address(0)` stack-floor probing, exact `SC0020–SC0030` diagnostics, and Stage 0 `src/front/pp.c` untouched as Stage 0 twin, reference oracle, and GD20–GD44 pin. `tests/pp_wf_test.c` now includes `src/front/pp_host.c` against `selfhost/pp_sc.o` (preserving the exact `PASS [pp_wf_test] ...` banner verified by `verification/report.c`).

### Dual-toolchain local qualification (`f38de24`)

- **Defensive lifetime fix (`f38de24`):** `run_pp()` in `tests/selfhost_pp.c` was updated to initialize caller-owned `PpOutcome *o` storage in place rather than returning `PpOutcome` by value, ensuring `o->intern.arena` and `open_memstream` buffers remain strictly anchored to live caller storage.
- **Coverage:** `tests/selfhost_pp.{h,c}` and `tests/selfhost/pp_harness.sc` verify all 7 preprocessor edge-case families (`125` differential comparisons against Stage 0 `pp.c`, `0` mismatches), `8/8` planted-fault detectors, `89` dual-backend (`filcc` + `native`) harness queries, `4` OOB slice traps (`splice_empty`, `splice_short`, `angle_oob`, `defined_oob`), 5-target Stage 0/1 byte fixed point for `pp.sc` (`0` target divergences), and the 158-order header matrix (`13 * 12 + 2`, `61` shared slice definitions).
- **Local dual-toolchain matrix (`f38de24`) & musl CI closeout (`49eb179`):** Both local glibc Fil-C 0.687 (`36f07a2`) and CI musl Fil-C 0.687 (`e7947f0`) passed `make verify-filc-policy` (`323` dry-run commands, `13 standalone, 1 split`), `make pp-wf-test`, `make debug`, all 7 `safety-validation` gates (`0` omitted cases), `git diff --check`, 24/24 + 6/6 unchanged emission parity against `3292eec`, and 2/2 musl-vs-glibc byte parity for `pp_sc.{c,h}`. GitHub Actions musl CI Run #185 (`53068380744`, `SUCCESS` 7/7, `23m 2s` total / `22m 59s` safety job, artifact SHA-256 `a0165129ed99ab8a0216bd5d672f5bebc215d4f5ea7641f5cd8c68d28cf5d876`) subsequently verified `49eb179` and closed Stage 14 on `main`.

## Stage 15: standalone recursive-descent parser (`parse.sc` + `parse_host.c`)

Stage 15 self-hosts the full recursive-descent parser (`src/front/parse.sc` + `src/front/parse_host.c`) as the 14th standalone `SELFHOST_HOSTS` module (`split == 1`), bringing the compiler to 16 checked modules (14 standalone + the frozen 2-module `--lib-split` storage bundle) while keeping `src/front/ast.h`, Stage 0 `src/front/parse.{h,c}`, and `build/selfhost/storage/` completely untouched.

**GitHub Actions musl CI verification:** Stage 14 (`49eb179`, Run #185), Stage 15a (`c0afc8c`, Run #187), Stage 15b (`d87dc91`, Run #189), and Stage 15c (`bc11aa1` / `278c767`, Run #191) are all verified by GitHub Actions musl CI and merged onto `main`.

### Stage 15a: standalone parser scaffold & live GD17 proof cutover (`c0afc8c`, GitHub musl CI verified)

- **14th standalone module (`split == 1`):** Wired `src/front/parse.sc` and `src/front/parse_host.c` into `SELFHOST_HOSTS` without expanding `build/selfhost/storage/`, preserving `src/front/parse.c` intact as the Stage 0 C23 twin and differential oracle.
- **Live proof & white-box cutover:** Cut the live `GD17` ownership proof over to the linked Stage 1 parser host (`front/parse_host.i` -> `front/parse_host.o`) while preserving `sc_check_source_tokens` verbatim and keeping all 75/75 `verification/report.c` refinement hashes intact; cut `tests/parse_wf_test.c` over to `src/front/parse_host.c`.
- **GitHub Actions musl CI verification:** Verified at `c0afc8ca283b35eb1fdb5667c04f668e0d239f10` by `safety.yml` Run #187 (`53080386744`, `SUCCESS`, 7/7 gates passed, 0 omitted cases, `35m 52s` total / `35m 48s` safety job, `linux-safety-validation` artifact SHA-256 `e9a71163d2bebb57b0ece28c3c22d4a0d4856c5af1575f2b010473c7a17c517f`).

### Stage 15b: flat AST pools, attributes, types, and expressions (`d87dc91`, GitHub musl CI verified)

- **Checked AST construction & host boundary:** Introduced flat slice-backed POD AST pools (`PARSE_NONE = 0xFFFFFFFFU`, zero untagged unions, zero pointers) and one-pass `ParseTok` pre-classification; migrated attributes, lifetimes, diagnostic messages, types, declarators, expressions, and initializers into `src/front/parse.sc`, paired with non-recursive O(1)-stack `materialize_type` and `materialize_expr` passes in `src/front/parse_host.c`.
- **GitHub Actions musl CI verification:** Verified at `d87dc9133b450afd027b9a42902f0de95934b226` (merged onto `main`) by `safety.yml` Run #189 (`53090078928`, `SUCCESS`, 7/7 gates passed, 0 omitted cases, `33m 44s` total / `33m 39s` safety job, `linux-safety-validation` artifact SHA-256 `294ca7ff514a5f35ffe426210582f5e5d7b9bcfb6e36d802bdc4c16d27995c4d`).

### Stage 15c: full recursive-descent grammar & TU entry (`bc11aa1` / `278c767`, GitHub musl CI verified)

- **Complete grammar migration:** Migrated statements, blocks, structured switches (`[[fallthrough]]`), lexical `arena`/`defer`, nested local-tag scoping, record/enum/typedef/function/global declarations, and whole-TU `parse_translation_unit` into pure Safe C23 `src/front/parse.sc` (`4,577` lines) backed by `19` flat POD pools under a single pure idempotent `PARSE_GROW` contract, thinning `src/front/parse_host.c` to `1,926` lines (token pre-classification, proportional grow-and-retry, O(1)-stack AST materialization and local-tag hoisting, verbatim `sc_check_source_tokens`, and `parse_wf_test.c` hooks). `src/front/ast.h`, Stage 0 `src/front/parse.{h,c}`, and `build/selfhost/storage/` remain untouched.
- **Stack discipline & stress qualification:** Single-pointer `struct ParseCtx *ctx` frames pass the 18-family `make debug` `RLIMIT_STACK` sweep down to `3,072 KiB`; forced cap `0`/`1` `PARSE_GROW` stress exercises all `19` pools; deep AST + `tag_tokens` differential parity matches Stage 0 `parse.c` across `16/16` `src/*/*.sc` corpus files alongside the `184`-order shared-header matrix (`14 * 13 + 2`) and 5-target Stage 0/1 byte fixed point.
- **Local dual-toolchain matrix (`bc11aa1`) & musl CI closeout (`278c767`):** Passed 8/8 qualification under both local glibc Fil-C 0.687 (`36f07a2`) and CI musl Fil-C 0.687 (`e7947f0`) with cross-libc byte-identical generated `parse_sc.c` (`1d612ec647a2272ada98e11c74eb43d8a296b1fabbf12a8b6c77502bba7ffdcb`) and `parse_sc.h` (`c108b437559223c475664e15c3df489ebe5ea2dbf3943d1788142839fdc91f83`). GitHub Actions musl CI Run #191 (`53097300289`, `SUCCESS`, 7/7 gates passed, 0 omitted cases, `29m 43s` total / `29m 39s` safety job, `linux-safety-validation` artifact SHA-256 `64a84c0922fcda4692c6dcf0f6b3782dbd447c65d60059c034936246e5ca3512`) subsequently verified `278c767` and `main` fast-forwarded to `278c767`.

## Stage 16: target layout and C type rules (`layout.sc` + `ctype.sc`)

Stage 16 self-hosts the target layout engine (`src/sema/layout.sc` + `src/sema/layout_host.c`) and the shared C type rules (`src/sema/ctype.sc` + `src/sema/ctype_host.c`) as the 15th and 16th standalone `SELFHOST_HOSTS` modules (`split == 1`), bringing the compiler to 18 checked modules (16 standalone + the frozen 2-module `--lib-split` storage bundle) while keeping `src/sema/type.h`, `src/sema/builtins.c`, Stage 0 `src/sema/{layout,ctype}.c`, and `build/selfhost/storage/` completely untouched.

**GitHub Actions musl CI verification:** Both Stage 16a (`df0d434`, Run #193) and Stage 16b (`99796ca` / `ec3bb4f`, Run #195) are verified by GitHub Actions musl CI (7/7 gates passed, 0 omitted cases) and synced on `main`.

### Stage 16a: target layout & bit-cast validity (`df0d434`, GitHub musl CI verified)

- **15th standalone module (`split == 1`) & `src/sema/%.sc` plumbing:** Added the first `src/sema/%.sc` build and Stage-0-twin plumbing alongside `src/sema/layout.sc` (`381` lines) and `src/sema/layout_host.c` (`258` lines), keeping Stage 0 `src/sema/layout.c` untouched and cutting `m1_5_target_layout_test` over to the linked Stage 1 layout host.
- **Qualification & parity:** 5-target × 7-family differential parity against Stage 0 `layout.c` (`500` comparisons, `10` planted faults detected, `283` dual-backend harness queries, `6` OOB traps), `212` shared-header orders, `17/17` `.sc` corpus AST parity, and cross-libc byte-identical `layout_sc.c` (`cc2e8a3d2889fcab580c61afd715fed340f5d7a294605076b6fba428f035184c`) and `layout_sc.h` (`918ddac1a4646c154a0e448f4a8d7b738fd0fe3174c867f3922b45e45622e2cd`).
- **GitHub Actions musl CI verification:** Verified at `df0d434bb16a8aae4cf85123b3703bc1ae3f817a` by `safety.yml` Run #193 (`53107246727`, `SUCCESS`, 7/7 gates passed, 0 omitted cases, `21m 48s` total / `21m 44s` safety job, `linux-safety-validation` artifact SHA-256 `080d040d61cc735ed202cddaef7057166f833220f04e540d0c5de79f01bfddae`), with `main` synced to `df0d434`.

### Stage 16b: shared C type rules (`99796ca` / `ec3bb4f`, GitHub musl CI verified)

- **16th standalone module (18 checked modules total, `split == 1`):** Self-hosted `src/sema/ctype.sc` (`953` lines) paired with `src/sema/ctype_host.c` (`764` lines), keeping Stage 0 `src/sema/ctype.c` and `build/selfhost/storage/` untouched.
- **5th proved `.i -> .o` route & live GD3 proof cutover:** Routed `sema/ctype_host.i -> sema/ctype_host.o` with verbatim `sc_address_calls` for `verify-gd3` (`gd3_address` untouched: `8` constructors, `32` valuations, `5` mutation rejections), bound `borrow-refinement.sha256` (`176/176`) to `sema/ctype_host.i`, and kept `validator-refinement.sha256` (`75/75`) untouched.
- **Qualification & cross-libc parity (`99796ca`):** Passed 8/8 local dual-toolchain qualification on glibc Fil-C 0.687 (`36f07a2`) + CI musl Fil-C 0.687 (`e7947f0`): 5-target × 7-family differential parity (`6,886` comparisons, `12` planted faults detected, `343` dual-backend harness queries, `7` OOB traps), `242` shared-header orders (`83` shared slices), `18/18` `.sc` corpus AST parity, and cross-libc byte-identical `ctype_sc.c` (`f945cbc0a5c8d0cdf5e99832f4f0c576bafa95f7ee663f09bf14d83c10f80d19`) and `ctype_sc.h` (`cda65f5f8c17554b7ee3af0adf0c1c8a87c5abcdfeeaca99a296db7dd5bd6cda`).
- **GitHub Actions musl CI verification (`ec3bb4f`):** Verified at `ec3bb4f0d684ade87baf31127ceb3dc2b61324ba` by `safety.yml` Run #195 (`53112496804`, `SUCCESS`, 7/7 gates passed, 0 omitted cases, `25m 51s` total / `25m 48s` safety job, `linux-safety-validation` artifact SHA-256 `13160697b25bab220f7ad75ca6173546d3e4e86315d85a97a9af363ac1be221b`), with `main` synced to `ec3bb4f`.

## Stage 17: semantic analysis modules (`ast_query`, `checks`, `exits`, `typeck`)

Stage 17 self-hosts the four remaining semantic analysis modules (`ast_query`, `checks`, `exits`, and `typeck`) as the 17th–20th standalone `SELFHOST_HOSTS` modules (`split == 1`), bringing the compiler to **22 checked `.sc` modules** (20 standalone units + the frozen 2-module `--lib-split` storage bundle) while keeping `src/sema/type.h`, static read-only `src/sema/builtins.c`, Stage 0 C23 twins (`src/sema/{ast_query,checks,exits,typeck}.c`), and `build/selfhost/storage/` completely untouched.

**GitHub Actions musl CI verification:** Stage 17 is **Complete**: Stages 17a (`25d452b`, Run #197), 17b (`22010cd`, Run #199), 17c (`37ea556a` -> `de969240`, Run #202), 17d (`cb1be552` -> `ad3665f4`, Run #204), and 17e (`156b65d4` -> `33b114f0`, Run #206) are all verified by GitHub Actions musl CI (7/7 gates passed, 0 omitted cases) and synced on `main`.

### Stage 17a: AST query & statement-part stepper (`25d452b`, GitHub musl CI verified)

- **17th standalone module (`split == 1`):** Self-hosted `src/sema/ast_query.sc` (`425` lines) paired with `src/sema/ast_query_host.c` (`400` lines), keeping Stage 0 `src/sema/ast_query.c` untouched as bootstrap twin and differential oracle.
- **6th proved `.i -> .o` route (`--storage` / `gd17.mk`):** Preserved `sc_call_target` verbatim in `src/sema/ast_query_host.c` and cut `build/obj-release/sema/ast_query_host.i -> sema/ast_query_host.o` over in `Makefile`, `verification/gd17.mk`, and `verification/filc_policy.c` (17 standalone, 1 split, 6 proof routes), keeping `verification/call_rules.h`, `verification/check_validator_input.c`, and `verification/report.c` (`75/75` `validator-refinement.sha256`, `176/176` `borrow-refinement.sha256`) untouched.
- **Qualification & cross-libc parity:** `1,356` differential comparisons across 6 edge-case families, `10` planted-fault detectors, `289` dual-backend harness queries, `5` OOB slice traps, `274` shared-header orders, `19/19` `.sc` corpus AST parity, and cross-libc byte-identical `ast_query_sc.c` (`43905a686cc3d8466762bf9a75dbd8958379624525ae6218fa1f24124b633e64`) and `ast_query_sc.h` (`ab758af61a6f591432e38dc21bbd8597819c3887a303d1dc63647fe72fba41e3`).
- **GitHub Actions musl CI verification:** Verified at `25d452b4ddc81bf3afffebd0c8d0925af8a680a3` by `safety.yml` Run #197 (`53121628233`, `SUCCESS`, 7/7 gates passed, 0 omitted cases, `25m 59s` total / `25m 54s` safety job, `linux-safety-validation` artifact SHA-256 `6ed86a90bb9f759cbc70e6cf77a506b3a30e1380b38882eeb1c07e411ce77e9b`), with `main` synced to `25d452b`.

### Stage 17b: safety checks, evaluation order & arithmetic plans (`22010cd`, GitHub musl CI verified)

- **18th standalone module (`split == 1`):** Self-hosted `src/sema/checks.sc` (`554` lines, 16 exports) paired with `src/sema/checks_host.c` (`611` lines), keeping Stage 0 `src/sema/checks.c` untouched as bootstrap twin and differential oracle.
- **7th proved `.i -> .o` route (`--expressions`):** Preserved `sc_subslice_capture_first` verbatim in `src/sema/checks_host.c` and cut `build/obj-release/sema/checks_host.i -> sema/checks_host.o` over in `Makefile`, `verification/report.c` (`borrow-refinement.sha256` `176/176` intact; `validator-refinement.sha256` `75/75` untouched), and `verification/filc_policy.c` (18 standalone, 1 split, 7 proof routes), keeping `verification/expression_rules.h` and `verification/check_validator_input.c` untouched.
- **Qualification & cross-libc parity:** `55,226` differential comparisons across 16 exports × 5 targets (6 edge-case families), `13` planted-fault detectors, `242` dual-backend harness queries, `5` OOB slice traps, `308` shared-header orders, `20/20` `.sc` corpus AST parity, and cross-libc byte-identical `checks_sc.c` (`b8aa75848839d9fca87e81fc3934a3a5a0e6711eb7f027ba587798ada32f90b7`) and `checks_sc.h` (`1108cf3a811bda002c9569890c33a9e7e1043c23862053a980d4bb73d4c1e276`).
- **GitHub Actions musl CI verification:** Verified at `22010cd5c21cae33c15262a1f1986ae396e8fea6` by `safety.yml` Run #199 (`53129323497`, `SUCCESS`, 7/7 gates passed, 0 omitted cases, `25m 18s` total / `25m 13s` safety job, `linux-safety-validation` artifact SHA-256 `8d97bca9a138bd8ec6b7ba0e416d0eec872de733b55d9c49868a303b60041670`), with `main` synced to `22010cd`.

### Stage 17c: scope-exit planner, drop-plan classifier & drop-flag helpers (`37ea556a` -> `de969240`, GitHub musl CI verified)

- **19th standalone module (`split == 1`, 9 proof routes):** Self-hosted `src/sema/exits.sc` (`231` lines, 7 exports) paired with `src/sema/exits_host.c` (`194` lines), keeping Stage 0 `src/sema/exits.c` untouched as bootstrap twin, negative-control subject, and differential oracle.
- **Wrapper-proof decoder & live proof cutover:** Added `verification/exits_units.h` (`837` lines: token-level unwrapping, EOF decode of `exits_sc.i` + `exits_host.i`, ABI and `static_assert` parity checks, 64-state drop-guard truth table, overflow/slice-bounds models, and `99` negative controls including `3` Stage 0 `sema/exits.i` substitutions), expanding `validator-refinement.sha256` to `79/79` (`borrow-refinement.sha256` `176/176` intact) and 9 total proved `.i -> .o` routes across `--cleanup`, `--drop-flags`, `--ownership`, `--destructor`, `--surviving`, and `--scaling`.
- **Parallelized header matrix & CI timeout headroom (`de969240`):** After Run #201 hit the 1200s `verify-proofs` timeout, `de969240` added bounded 4-worker `fork()`/`waitpid()` parallelism to `test_shared_headers` in `tests/selfhost_wf_test.c`, raised `GATE_TIMEOUT_SECONDS` from `1200` to `2400` in `verification/report.c`, and raised the `safety.yml` job timeout from `40` to `60` minutes without reducing any coverage.
- **Qualification & cross-libc parity:** `793` differential comparisons across 6 edge-case families, `12` planted-fault detectors, `331` dual-backend harness queries, `4` OOB slice traps, `344` shared-header orders, `21/21` `.sc` corpus AST parity, and cross-libc byte-identical `exits_sc.c` (`8e834d8287fd114b0766db3e3ed54ca6865fc7f4bd1f9947088c4e5b929e7f4cf`) and `exits_sc.h` (`d756c1b6fa4dc059f4d827edc8ec893b5a17ad5d93f6319f5e30977e6a142f1f`).
- **GitHub Actions musl CI verification:** Verified at `de9692409a174175b31a1fa8db44e0cfa708aa3f` by `safety.yml` Run #202 (`53184138909`, `SUCCESS`, 7/7 gates passed, 0 omitted cases, `23m 0s` total / `22m 55s` safety job, `linux-safety-validation` artifact SHA-256 `78d984198522e297716594447d19760eaf012ca730005a64e3690f0ca6429738`), with `main` synced to `de969240`.

### Stage 17d: typeck core, multi-TU mangling & constant folding (`cb1be552` -> `ad3665f4`, GitHub musl CI verified)

- **20th standalone module (22 checked `.sc` modules total, `split == 1`, 10 proof routes):** Self-hosted `src/sema/typeck.sc` (`809` lines, 23 exports, pure Safe C23, zero `__unsafe`, zero heap allocation, `#include <stddef.h>` and `#include <stdint.h>` only, complete `<stdckdint.h>` removal across all `7` `ckd_*` sites in both `typeck.sc` and `typeck_host.c`) paired with `src/sema/typeck_host.c` (`5,540` lines), preserving all `41` verbatim-pinned functions and `10` inline dispatch sites intact alongside untouched Stage 0 `src/sema/typeck.{h,c}`, `src/sema/builtins.c`, and `build/selfhost/storage/`.
- **10th proved `.i -> .o` route & 9-mode live proof cutover:** Cut `build/obj-release/sema/typeck_host.i -> sema/typeck_host.o` and `verification/ownership_test.c:6` over across 9 live proof modes with zero edits to any `verification/*_rules.h` header, `check_validator_input.c`, or `function_inventory.c` (`validator-refinement.sha256` `79/79` and `borrow-refinement.sha256` `176/176` intact).
- **Qualification & cross-libc parity (`cb1be552`):** Passed 8/8 local dual-toolchain qualification on glibc Fil-C 0.687 (`36f07a2`) + CI musl Fil-C 0.687 (`e7947f0`): `1,080` differential comparisons across 8 edge-case families, `14` planted-fault detectors, `902` dual-backend harness queries, `4` OOB slice traps, `382` shared-header orders, `22/22` `.sc` corpus AST parity, `38/38` prior standalone + `6/6` storage outputs byte-identical to `de969240`, and cross-libc byte-identical `typeck_sc.c` (`2f617ace8dd1d26e72feac3a90c4776080a84ed8c9785440f21b1d14ad88b38a`) and `typeck_sc.h` (`e550973ed748f009853613f46ed97b599b2d20566a540b3f96fadf8562fba62e`).
- **GitHub Actions musl CI verification (`ad3665f4`):** Verified at `ad3665f4f6b657b0ac86f00e9124dadcfc7e91e2` by `safety.yml` Run #204 (`53225249544`, `SUCCESS`, 7/7 gates passed, 0 omitted cases, `32m 59s` total / `32m 55s` safety job, `linux-safety-validation` Artifact ID `18437560611`, SHA-256 `2d12db3f0d3b82d9d4849110cfcb1a769cfd7abec39dad14bda2d4f7d81a920b`), with `main` synced to `ad3665f4`.

### Stage 17e (`typeck.sc` Tier 1 + Tier 2 Core Expansion) (`156b65d4` -> `33b114f0`, GitHub musl CI verified)

- **Expanded pure Safe C23 semantic decision core (`split == 1`, zero build/proof churn):** Expanded `src/sema/typeck.sc` from `809` lines (`23` exports) to `2,082` lines (`56` exported `tc_*` functions plus `11` new `static` helpers; pure Safe C23, zero `__unsafe`, zero heap allocation, `#include <stddef.h>` and `#include <stdint.h>` only, zero `<stdckdint.h>`, zero `<math.h>`, non-recursive) covering Tier 1 and Tier 2 semantic decision cores—assignability, pointer/arm joins, write-target/lvalue/lock checks, tagged-union & omission validation, scoped symbol/multi-TU tag merge, `spawn`/`cell`/`ckd_*`/`sc_bytes` call contracts, and `_Generic` selection.
- **Host boundary & preserved proof surface:** `src/sema/typeck_host.c` (`5,540` -> `5,890` lines) delegates in place while leaving all `41` verbatim-pinned functions, `10` inline dispatch sites, and white-box `ownership_test.c` definitions completely untouched, with Tier 3 intentionally retained in the host. Zero edits were made to `Makefile`, `verification/*`, `tests/selfhost_parse.c`, Stage 0 `src/sema/typeck.{h,c}`, `src/sema/builtins.c`, or `build/selfhost/storage/`.
- **Qualification, stack headroom & cross-libc parity (`156b65d4`):** Passed 8/8 local dual-toolchain qualification on glibc Fil-C 0.687 (`36f07a2`) + CI musl Fil-C 0.687 (`e7947f0`): `-O0` `RLIMIT_STACK=3072 KiB` verified on `typeck.sc`, `parse.sc`, and `typeck_harness.sc`; `14` differential families / `1,596` comparisons against Stage 0 `typeck.c` / `28` planted-fault detectors / `1,173` dual-backend harness queries / `9` OOB slice traps; `382` shared-header orders; `22/22` `.sc` corpus AST parity; `79/79` `validator-refinement.sha256` & `176/176` `borrow-refinement.sha256`; `38/38` prior standalone + `6/6` storage outputs unchanged; and cross-libc byte-identical `typeck_sc.c` (`12970588972c74341f2d3d200ca21963694a0a2ea622668e5ab92e66a16decf0`) and `typeck_sc.h` (`8f0d7300e2daf7f32b44f4822064d5fd9406b5c845e630e07a2f4bc759aa91fe`).
- **GitHub Actions musl CI verification (`33b114f0`):** Verified at `33b114f0ba316c27314301db0ed7e5964a100c7f` by `safety.yml` Run #206 (`53240945918`, `SUCCESS`, 7/7 gates passed, 0 omitted cases, `32m 2s` total / `31m 59s` safety job, `linux-safety-validation` Artifact ID `18443937539`, SHA-256 `0a70a021d620fa0cfdd2d319385c49f442a4ec746fb37df29bbc1614fce14ae0`), with `main` synced to `33b114f0` and Stage 17 **Complete**.

## Stage 18: MIR lowering (`lower.sc` + `lower_host.c`)

Stage 18 self-hosts the AST-to-MIR lowerer (`src/mir/lower.sc` + `src/mir/lower_host.c`) as the 21st standalone `SELFHOST_HOSTS` module (`split == 1`, 11 proved `.i -> .o` routes), bringing the compiler to **23 checked `.sc` modules** (21 standalone units + the frozen 2-module `--lib-split` storage bundle) while keeping Stage 0 `src/mir/lower.c`, header-only `src/mir/mir.h` / `src/mir/lower.h`, and `build/selfhost/storage/` completely untouched.

**Verification scope distinction:** Stage 18a (`8e1114c6` -> `d060d92`, Run #208) is verified by GitHub Actions musl CI on `main`, and Stage 18b (`0fe80903` -> `76ae67c`) closed `src/mir/` on `main` after passing full 8/8 dual-toolchain local qualification on glibc Fil-C 0.687 (`36f07a2`) + CI musl Fil-C 0.687 (`e7947f0`) with 0 omitted cases.

### Stage 18a (`src/mir/lower` Standalone Cutover & Tier 1 Pure Core) (`8e1114c6` -> `d060d92`, GitHub musl CI verified)

- **21st standalone module (23 checked `.sc` modules total, `split == 1`, 11 proof routes):** Self-hosted `src/mir/lower.sc` (`660` lines, `22` exports; pure Safe C23, zero `__unsafe`, zero heap allocation, `#include <stddef.h>` and `#include <stdint.h>` only, zero `<stdckdint.h>`, zero `<math.h>`, zero recursion) paired with `src/mir/lower_host.c` (`2,604` lines), implementing Tier 1 pure cores—CFG reachability BFS, null/tag narrowing & 64-bit enum/variant lookup, owned move rejection (`SC0306` vs `SC0307`), span/place/borrow-through projection (`SC_MAX_PLACE_DEPTH = 8`), lock-step/guarded-root/compound-assignment predicates, selection/rewrite plans, and checked `mir.h` inline mirrors (`mir_place_conflicts_core`, `mir_loan_object_core`). Stage 0 `src/mir/lower.c` and header-only `src/mir/mir.h` / `src/mir/lower.h` remain untouched.
- **11th proved `.i -> .o` route, zero validator-rule edits & `STAGE0_SRCS` fix:** Cut all `12` `check_validator_input` modes + `gd19_check` (`489` refusals, exact counters `entries==4`/`done==3`/`arena==17`/`reads==3`/`literals==90`) + `GD4`/`GD5`/`GD6` `-DSC_VERIFY_CONDITION` over to `mir/lower_host.{c,i,o}` while preserving all `43` verbatim-pinned bodies, `sc_lower_expr_impl` (`23`/`97`), and `sc_lower_stmt_impl` (`18`/`31`) intact in `src/mir/lower_host.c`. Zero edits were made to `verification/*_rules.h`, `verification/gd19_scope.h`, `verification/gd19_check.c`, `verification/check_validator_input.c`, or `verification/function_inventory.c`; `Makefile` fixed `STAGE0_SRCS` via `$(MIR_SRCS)` `patsubst` so Stage 0 keeps `src/mir/lower.c` while Stage 1 links `mir/lower_host.o` and `selfhost/lower_sc.o`.
- **Qualification, stack headroom & cross-libc parity (`8e1114c6`):** Passed 8/8 local dual-toolchain qualification on glibc Fil-C 0.687 (`36f07a2`) + CI musl Fil-C 0.687 (`e7947f0`): `-O0` `RLIMIT_STACK=3072 KiB` verified; `422` shared-header orders; `23/23` `.sc` corpus AST parity; `9` differential families / `829` comparisons against Stage 0 `lower.c` / `16` planted-fault detectors / `235` dual-backend harness queries / `7` OOB slice traps; `79/79` `validator-refinement.sha256` & `176/176` `borrow-refinement.sha256`; `40/40` prior standalone + `6/6` storage outputs unchanged; and cross-libc byte-identical `lower_sc.c` (`d7f145adaf751e84a4e657a6a1c06ac5c355bb7f5a0d44c3caab8badbdfb060a`) and `lower_sc.h` (`0171202662e92ddad63386b4a851eb8dde07001cea0e8ff74dbe7f1a934dbd44`).
- **GitHub Actions musl CI verification (`d060d92`):** Verified at `d060d9298b011fa4efe10c1317f6933a9aba404d` by `safety.yml` Run #208 (`53254967474`, `SUCCESS`, 7/7 gates passed, 0 omitted cases, `40m 42s` total / `40m 37s` safety job, `linux-safety-validation` Artifact ID `18450081152`, SHA-256 `f8da4454d671182c75b7c38b7f76bbe76ba575508db38a782ef62ab5dff3ec70`), with `main` synced to `d060d92`.

### Stage 18b (`lower.sc` Tier 2 Core Expansion) (`0fe80903`, local dual-toolchain 8/8 passed, GitHub musl CI pending)

- **Expanded iterative MIR lowerer core (`split == 1`, zero build/proof churn):** Expanded `src/mir/lower.sc` from `660` lines (`22` exports) to `1,333` lines (`36` exported `mir_*` functions; 100% iterative/non-recursive, zero `__unsafe`, zero heap allocation, `#include <stddef.h>` and `#include <stdint.h>` only, zero `<stdckdint.h>`, zero `<math.h>`) covering Tier 2 Ranks `#1–#6`—`mir_may_rewrite_worklist`/`mir_root_variable_idx`, `mir_drop_beside_plan`/`mir_selected_owner_idx`/`mir_keep_owner_ok`, `mir_place_select_idx`/`mir_collect_selects_plan`/`mir_borrow_selected_plan`, `mir_hold_owners_plan`/`mir_finish_value_plan`/`mir_check_evaluated_plan`, `mir_lower_expr_entry_plan`/`mir_lower_expr_exit_plan`, and `mir_plan_tu_funcs`—eliminating `3` recursive host walks.
- **Host boundary & preserved proof surface:** `src/mir/lower_host.c` (`2,604` -> `3,153` lines) delegates in place while leaving all `43` verbatim-pinned bodies, `sc_lower_expr_impl` (`23`/`97`), `sc_lower_stmt_impl` (`18`/`31`), and all `gd19_scope.h` counters (`entries=4`, `done=3`, `arena=17`, `reads=3`, `literals=90`, `roots=1`, `489` refusals) completely intact. Zero edits were made to `Makefile`, `verification/*`, `tests/selfhost_parse.c`, Stage 0 `src/mir/lower.c`, header-only `src/mir/mir.h` / `src/mir/lower.h`, or `build/selfhost/storage/`.
- **Qualification, stack headroom & cross-libc parity (`0fe80903`):** Passed 8/8 local dual-toolchain qualification on glibc Fil-C 0.687 (`36f07a2`) + CI musl Fil-C 0.687 (`e7947f0`): `-O0` `RLIMIT_STACK=3072 KiB` verified; `15` differential families / `2,012` comparisons against Stage 0 `lower.c` / `30` planted-fault detectors / `297` dual-backend harness queries / `16` OOB slice traps; `422` shared-header orders; `23/23` `.sc` corpus AST parity; `79/79` `validator-refinement.sha256` & `176/176` `borrow-refinement.sha256`; `40/40` prior standalone + `6/6` storage outputs unchanged; and cross-libc byte-identical `lower_sc.c` (`96332c2ea1544727076e50955a968349e25cfcb2fd0a60a0936445959ac539fa`) and `lower_sc.h` (`72c7f610d673769cc22303d3b7b5e6028f5bbe69b78879b4cda6a09d3a5cfe93`). Merged onto `main` at `76ae67c3`.

## Stage 19: checker pipeline — flow and lock checking (`flowck.sc`, `lockck.sc`)

Stage 19 opens `src/check/` self-hosting with the flow-sensitive nullability and tagged-union checker (`src/check/flowck.sc` + `src/check/flowck_host.c`, 22nd standalone module) and the MIR lock-discipline checker (`src/check/lockck.sc` + `src/check/lockck_host.c`, 23rd standalone module) under Option B (`split == 1`, 11 proved `.i -> .o` routes unchanged), bringing the compiler to **25 checked `.sc` modules** (23 standalone units + the frozen 2-module `--lib-split` storage bundle) while keeping Stage 0 `src/check/{flowck,lockck}.c`, `src/check/check.h`, and `build/selfhost/storage/` completely untouched.

**Verification scope distinction:** Stage 19a (`37a541f6` -> `bf5f47e4`, Run #212 `53277950718`, `7/7` PASS, `40m 9s`, Artifact ID `18459136959`, SHA-256 `640df25e615ba6c6bbf8c13ae222aecfbccd59b2e5c98681216299b3a0b84cb2`) is verified by GitHub Actions musl CI and merged onto `main`. Stage 19b code commit `b97a109cbc1062ce6d12f44fb0c3717571dd1ef8` passed full 8/8 dual-toolchain local qualification on glibc Fil-C 0.687 (`36f07a2`, `798.20s` / `13m18s`) + CI musl Fil-C 0.687 (`e7947f0`, `669.99s` / `11m10s`) with `0` omitted cases; GitHub Actions musl `safety.yml` is pending dispatch for this docs HEAD on `selfhost/stage19b-lockck`.

### Stage 19a (`src/check/flowck` Standalone Cutover & Parallel Fixed-Point) (`37a541f6` -> `bf5f47e4`, GitHub musl CI verified)

- **22nd standalone module (24 checked `.sc` modules at cutover, `split == 1`, 11 proof routes unchanged):** Self-hosted `src/check/flowck.sc` (`448` lines, `7` exports; pure Safe C23 `<stddef.h>` and `<stdint.h>` only, zero `__unsafe`, zero heap allocation, zero `<stdckdint.h>`, zero `<math.h>`, zero recursion) paired with `src/check/flowck_host.c` (`255` lines, preserving the exact `sc_check_flow` ABI with compile-time `static_assert` parity and bounded stack-with-heap-fallback marshaling) and shared `src/check/` Makefile self-host emission plumbing. Stage 0 `src/check/flowck.c` remains untouched as bootstrap twin and differential oracle, and all live proof surfaces remain untouched (`validator-refinement.sha256` `79/79`, `borrow-refinement.sha256` `176/176`, `11` proof routes).
- **Parallelized `test_fixed_point` (`run_fixed_point_modules`):** Added bounded 4-worker POSIX `fork()`/`waitpid()` parallelization to `test_fixed_point` in `tests/selfhost_wf_test.c` (`SELFHOST_JOBS` clamped `[1, 8]`), cutting standalone `selfhost-wf-test` wall time to `4m54.2s` (glibc) / `4m49.7s` (musl) without reducing fixed-point coverage.
- **Qualification, stack headroom & cross-libc parity (`37a541f6`):** Passed 8/8 local dual-toolchain qualification on glibc Fil-C 0.687 (`36f07a2`, `13m02.8s`) and musl Fil-C 0.687 (`e7947f0`, `11m00.7s`) with `0` omitted cases: `-O0` `RLIMIT_STACK=3072 KiB` PASS; `464` shared-header orders (`170` shared slice definitions); `24/24` `.sc` corpus AST parity; 5-target Stage 0/1 byte fixed point (`0` target diffs); `42/42` prior standalone + `6/6` storage outputs byte-identical; cross-toolchain byte-identical `flowck_sc.c` (`0c2789d733e5384ad2913e81b358272da2a2f1784a00d0793a3fce4ee834b1fb`) and `flowck_sc.h` (`4f8ed2ed9c95f0d0569c1e95eb3589a83a1a1663c92092dc5153261092b601fc`); and white-box Stage 0 differential oracle (`tests/selfhost_flowck.{h,c}`) + dual-backend harness (`tests/selfhost/flowck_harness.sc`) verifying `7` edge-case families, `4,345` comparisons, `14` planted faults detected, `128` harness queries, and `8` OOB slice-trap probes.
- **GitHub Actions musl CI verification (`bf5f47e4`):** Verified at `bf5f47e4a6c2c0a8c677c9f9611591afea7a149f` by `safety.yml` Run #212 (`53277950718`, `SUCCESS`, 7/7 gates passed, 0 omitted cases, `40m 9s`, `linux-safety-validation` Artifact ID `18459136959`, SHA-256 `640df25e615ba6c6bbf8c13ae222aecfbccd59b2e5c98681216299b3a0b84cb2`), with `main` synced to `bf5f47e4`.

### Stage 19b (`src/check/lockck` Standalone Cutover) (`b97a109c`, local dual-toolchain 8/8 PASS, GitHub musl CI pending)

- **23rd standalone module (25 checked `.sc` modules total, `split == 1`, 11 proof routes unchanged):** Self-hosted `src/check/lockck.sc` (`975` lines, `12` exports; pure Safe C23 `<stddef.h>` and `<stdint.h>` only, zero `__unsafe`, zero heap allocation, zero `<stdckdint.h>`, zero `<math.h>`, zero recursion, zero `sync.h` leakage) paired with `src/check/lockck_host.c` (`769` lines, preserving the exact `sc_check_locks` ABI with a compile-time `static_assert` parity suite, lean stack fast-path with overflow-checked `calloc` fallback, O(1) span-hash interning, and exact 8-variant `SC0703` emission). Stage 0 `src/check/lockck.c` remains untouched as bootstrap twin and differential oracle, and all live proof surfaces remain untouched (`validator-refinement.sha256` `79/79`, `borrow-refinement.sha256` `176/176`, `11` proof routes).
- **Qualification, stack headroom & cross-libc parity (`b97a109c`):** Passed 8/8 local dual-toolchain qualification on glibc Fil-C 0.687 (`36f07a2`, `798.20s` / `13m18s`) and musl Fil-C 0.687 (`e7947f0`, `669.99s` / `11m10s`) with `0` omitted cases: `-O0` `RLIMIT_STACK=3072 KiB` PASS; `508` shared-header orders (`208` shared slice definitions; `HEADER_ORDER_BUF` bumped `16 -> 32 KiB`); `25/25` `.sc` corpus AST parity; 5-target Stage 0/1 byte fixed point (`0` diffs); `44/44` prior standalone + `6/6` storage (`50/50`) outputs byte-identical; cross-toolchain byte-identical `lockck_sc.c` (`b11d8b3cb620897d75a6c936aed18c3c84aaef5414ece4cb873f22599c6f03c5`) and `lockck_sc.h` (`c47da8837a64a85bcd9ad5275091d3fed97d1ddd5e91698e9c74af96b58caaf7`); and white-box Stage 0 differential oracle (`tests/selfhost_lockck.{h,c}`) + dual-backend harness (`tests/selfhost/lockck_harness.sc`) verifying `8` edge-case families (`40` differential comparisons including 260-mutex heap-fallback, 72-span rehash/dedup, and 12 end-to-end Safe C23 programs), `14` planted faults detected, `32` dual-backend harness queries, and `8` OOB slice-trap probes. GitHub Actions musl `safety.yml` is pending dispatch for this docs HEAD on `selfhost/stage19b-lockck`.
