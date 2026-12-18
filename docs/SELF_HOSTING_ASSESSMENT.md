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

A fixed point only establishes agreement under the chosen inputs. Shared parser errors, inherited miscompilations, compromised seeds, runtimes, assemblage of executable files, OS services and processor behavior remain trusted. Independent semantics, diverse bootstrap checks where authorized in the future, and external review remain necessary. No bootstrap implementation was attempted.
