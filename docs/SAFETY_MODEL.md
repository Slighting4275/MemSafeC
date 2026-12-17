# MemSafeC safety model

Memory safety for every program accepted by a supported compilation path is a release requirement. The statement is conditional on the target and the trusted computing base (TCB). The [verification dashboard](VERIFICATION_STATUS.md) reports the evidence available for this requirement.

A checked program starts with objects described by its declarations or by a documented runtime boundary. An object has a storage identity, a live interval, an extent, alignment, a type or active variant, and an initialization state. A source reference additionally carries authority to access some portion of that object. Access requires all these conditions at the point of use. A numerically equal address may denote different objects at different times. Arena reset and reuse never restore the validity of an old borrow.

## Enforcement

1. Preprocessing, parsing and type checking fix the source operations, target types, layouts, ABI and checked interfaces. All user-supplied translation units enter through this path. Source-side FFI annotations express contracts and provide no authority to link external code.
2. Range and thread checks run before MIR lowering. MIR represents places, control-flow edges, borrows and moves. Move checking tracks initialization and consumption. Borrow checking determines overlapping active loans at use points and invokes region checking. Flow checking enforces additional control-flow restrictions. Code generation requires successful completion of the checked frontend.
3. Runtime guards check values still needed to validate an operation. Bounds are checked before access, nullable values require a proven refinement before dereference, and arithmetic with observable defined traps preserves those traps. A static fact used to remove a guard must hold on every incoming path and survive changes through aliases and calls.
4. Emitted C23 realizes these rules with sequenced expressions, checked operations and compiler/runtime contracts. The native path realizes them through LIR, target-specific lowering, optimization, encoding and linking. Fil-C also protects the host implementation under its own model. Native output depends on MemSafeC's generated code, its runtime and the platform ABI.

[Frontend pipeline](../src/driver/frontend.c) · [MIR](../src/mir/mir.h) · [C23 emitter](../src/codegen/emit_c23.c) · [Native backend](../src/backend/native.c) · [Trusted computing base](TRUSTED_COMPUTING_BASE.md)

## Observations and failure

The intended observable behavior includes returned values, defined output bytes and I/O effects, mutations visible to the program, the order of destructor and defer effects, and the effects preceding a defined trap. A trap ends execution at the failing operation. This contract provides deterministic cleanup on language scope exits, with abrupt process termination, traps, external signals and resource exhaustion governed by their respective contracts. It makes no promise of termination, deadlock freedom, recovery from OS failure, or a specific diagnostic for all unsupported syntax.

Source requiring unchecked behavior is rejected. An invalid dynamic index for an otherwise well-formed checked expression can trap. Target-dependent integer and layout choices, supported CPU instructions and OS behavior must be taken from the chosen target. Use the same target and options for parity comparisons, with explicit translations for process trap delivery. Compare defined bytes and fields, with padding and absolute addresses outside the comparison unless specified by a contract.

[Engineering language specification](SPEC.md) · [Invariant traceability](SAFETY_INVARIANTS.md) · [Validation methodology](SAFETY_VALIDATION.md)
