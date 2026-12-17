# Packed record layout and MSC-015

## Root cause

The parser already set `ScDecl.record.is_packed`, type checking copied it to `ScStructInfo`, and the target layout engine selected effective member alignment 1. For a byte followed by a 64-bit integer, it computed member offsets 0 and 1, size 9 and alignment 1. Native member lowering used those offsets. The C23 emitter emitted an ordinary struct definition, so Fil-C correctly laid that emitted type out at offsets 0 and 8, size 16 and alignment 8. Safe C23's `alignof` folded the target value while emitted `sizeof` measured the C declaration. This split also affected array stride, by-value copies and target classification.

The emitter now uses Fil-C's C23 `[[gnu::packed]]` attribute and emits constant layout assertions for the size, alignment and every field offset. These fail if the receiving toolchain lays the type out differently. The shared frontend rejects a typed borrow from a packed field whose natural alignment exceeds one byte. Reads and writes use the packed member directly. A checked compound update evaluates the record place once and keeps the packed member expression for the load and store. The pointer used during that update names the containing record, whose required alignment is one byte.

The native SysV classifier walks the naturally aligned leaf types and their actual record offsets. A packed label alone does not force a memory-class aggregate. The two-byte record with only byte fields uses direct passing. The nine-byte record containing the unaligned integer uses a stack copy for arguments and an indirect result. Win64 passes and returns the nine-byte record indirectly. AAPCS64 uses two integer parts for the same shape. The production caller materializes ABI-rounded temporaries before whole-word transfers and uses the target layout's actual byte count when copying the record itself.

## Supported representation

The checked subset accepts nonempty packed records with non-volatile ordinary integer fields, other supported packed records, and arrays whose supported element type has natural alignment one. It permits ordinary records and arrays containing these packed values, by-value calls and returns, and aligned one-byte field or record references. The packed subset excludes pointer and slice fields, owned and interior-mutable representations, tagged records, custom destructors, bitfields, and ordinary unpacked record fields inside packed storage. Nested wide-alignment array elements are rejected because indexing and slicing can form an aligned element pointer. The restrictions apply in the shared frontend before either backend.

A Fil-C probe with a byte followed by a stored pointer did lay out the field at byte 1, then trapped when its pointer representation required eight-byte alignment. The checked subset rejects that representation even if an individual object instance would happen to land at a favorable address. It uses no unchecked pointer conversion or capability bypass.

| Measurement | Observed result |
| --- | --- |
| Pair size, alignment, emitted member offsets | 9 bytes, alignment 1, offsets 0 and 1 |
| Two-element pair array | 18 bytes, stride 9 |
| Packed enclosing record with one byte, one pair and two trailer bytes | Size 12, offsets 0, 1 and 10 |
| Ordinary record containing a byte and the packed enclosing record | Size 13 |
| Local Fil-C driver, emitted C23 at Fil-C `-O3`, native x86-64 | Matched sizes and behavior for dynamic indexing, bounded copies, updates, pointer-free field reads and borrow of an alignment-one field |
| Cross-target execution | Matched on QEMU AArch64 and Wine Win64 |
| Independent C field offsets | The emitted assertions compile using Fil-C's standard C23 `offsetof`. Checked Safe C23 has no general `offsetof` operator. Native field offsets also have direct target layout tests. |

The target tests cover five modeled target descriptions. The native alignment probe additionally measures the packed stride and nested member addresses using the generated program's actual addresses. Physical AArch64, Win64 and both macOS runs remain pending. MSC-015 retains broader stack, allocator and production proof obligations. MSC-027 also requires independent boundary and physical target evidence. [Native alignment qualification](NATIVE_ALIGNMENT.md)

[Layout regression](../verification/packed.sc) · [Target and ABI tests](../tests/m1_5_target_layout_test.c) · [Packed diagnostics](DIAGNOSTICS.md)
