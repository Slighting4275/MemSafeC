# M14 compiler friction

M14b fixed three compiler issues uncovered while building `sc_wav`. The built-in freeze stayed active. The tool continues to use the existing runtime interfaces.

| Construct | Issue and fix | Result in `sc_wav` |
|---|---|---|
| A shared header defining records and enums | Independent preprocessing registered the same tags multiple times in the whole-program namespace. Backend A emitted duplicate definitions and native field offsets could be incorrect. The compiler now merges identical expanded tag definitions across inputs and diagnoses repeated definitions within one input or conflicting definitions across inputs with `SC0227`. The source manager also reuses the file index for identical loads of a path, which eliminates duplicate DWARF line-table entries. | All three translation units include `wav.h`. |
| Passing pointers into slices to audited I/O built-ins | `SC0225` could prove a fixed-array extent but had no extent for an indexed slice. The checker now computes the remaining byte extent from a tracked slice length and a proven index. It still requires the requested byte count to fit and retains the element bounds check when needed. | The transfer helpers take slices and pass each remaining sub-slice to the existing built-ins. A mutable read evaluates the length before borrowing its data. |
| Taking mutable slices from disjoint fields through an arena pointer | MIR represented a projected array read as a read of the entire root pointer, invalidating the earlier field borrow. Array subslice lowering now records disjoint struct fields while retaining the pointer's lifetime and nullability checks. Overlapping fields and tagged-union alternatives still report `SC0401`, and unproven nullable dereferences report `SC0501`. | Both channel pairs and I/O buffers live in one arena-backed scratch record. Nested slice views still cross the DSP translation-unit boundary. |

`make test` exercises shared tags, incompatible header expansions and same-input duplicates, valid and oversized slice extents, and disjoint, overlapping, and nullable array projections. It also verifies `sc_wav` DWARF and GDB behavior across SSE2, AVX2, and AArch64 NEON. [Targeted fixtures](../../tests/m14b/)

The tool still uses literal-sized storage macros and integer status values within the existing frontend's array-declarator and enum rules. The widening sum-of-squares expression still produces two loads from the same sample vector, which is a vectorization efficiency question for the hot-loop audit.
