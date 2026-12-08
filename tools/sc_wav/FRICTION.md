# M14a compiler friction

The implementation uses the existing compiler and runtime interfaces.

| Construct | Result | Approach in `sc_wav` |
|---|---|---|
| A guarded header defining records included in each input translation unit | Whole-program merging registered duplicate records. Backend A emitted empty redefinitions, and native lowering used incorrect field offsets in the initial multi-include build. | Include `wav.h` once through `main.sc`, following the whole-program declaration model. |
| `sc_read_fd(fd, &view[offset], remaining)` and the corresponding write from a slice | `SC0225` proves byte extents for fixed arrays, but cannot derive the remaining byte extent from this slice expression. The bounded array path also needs an explicit remaining-extent guard. | Anchor I/O on fixed-size array fields and check the offset and remaining extent before each transfer. Pass slices through the parser and DSP. |
| Creating two mutable array slices through separate fields of the same arena pointer in one call | `SC0401` treated the second field access as a read of the root pointer while its first field was mutably borrowed. | Allocate planar float and PCM backing buffers separately in the same arena. Return the shortened slices through the shared channel record. |
| Array bounds computed from an arithmetic expression and enum constants returned through enum-typed functions | The declaration reported `SC0206` for the computed array bound. Returning the enum constant reported `SC0232`. | Use literal-sized macros for storage and integer status values. |
| Widening sum of squares | The vectorizer emits both operand loads for the self-product. They address the same sample vector, with no stack spill or reload inside the SIMD loop. | Keep the direct widening-dot expression so the current vectorizer recognizes it. |
