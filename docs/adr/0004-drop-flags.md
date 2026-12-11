# Drop flags: a runtime record for values owned on some paths only

**Status: accepted (2026-12-10).**

ADR 0001 and ADR 0002 both deferred **drop flags**. A variable that holds an **owned value** on some paths and none on others can be dropped correctly only if the program records, while it runs, which path was taken. Without that record:

- **at scope exit**, a struct, tagged union or owned slice moved on some paths is skipped, so where it was not moved it leaks. This happens on Backend A and in native code alike;
- **at scope exit in native code**, an owned pointer moved on some paths is skipped too. Backend A drops it correctly, because a move zeroes the pointer (`_Take(p)`) and the drop checks for null, so the two backends disagree;
- **on overwrite**, the assignment is rejected (`SC0308`), because nothing tells it whether there is an old value to drop.

We give each such variable a **drop flag**, set where the variable is filled, cleared where it is moved, and tested by the drops that may or may not find a value.

Measured before this ADR, with two throwaway probes and a temporary count over the 152 codegen-identity units:

- `struct Tok t = ...; if (argc > 1) eats(t);` never runs `tok_drop` when `argc == 1`, on Backend A or in native code;
- the same shape with a `struct Tok *_Owned _Nullable` runs `tok_drop` on Backend A and not in native code;
- one exit drop in the 152 units is owned on some paths only: `p` in `tests/pass/01_ownership_move.sc`, a pointer that is null on the path where it was not moved, so neither backend's skip changes what it does;
- `SC0308` is reached only by `tests/fail/41_overwrite_maybe_moved.sc`.

The fix that keeps the hidden names drop flags add from colliding with the program's own landed first, as a bug fix: `2492f97` (`SC0240`) rejects any identifier in the `_sc_` prefix.

## Decisions

1. **Scope: every owned type, every drop that may or may not find a value, both backends.** Drop flags cover scope-exit drops of structs, tagged unions, owned slices and owned pointers; native parity for pointers; and overwrites, which lifts `SC0308`.
2. **One flag per variable, only where it is needed.** A variable gets a flag when the move checker finds at least one of its drops, at a scope exit or an overwrite, `MAYBE`: owned on some paths to it and not on others. Every other variable compiles exactly as before. A flag covers the whole variable; fields get none, so `SC0306`, `SC0307`, `SC0309` and the owned-field writes under `SC0301` and `SC0302` stay as they are.
3. **The flag's life.**
   - **Declaration:** 1 for a parameter or a declaration with an initializer, 0 for a declaration without one. The flag is set where the variable is declared, so a variable declared inside a loop starts afresh on each iteration, and one declared outside keeps its flag across back edges.
   - **Move:** every move of the variable clears it.
   - **Fill:** every assignment of the whole variable sets it, including one over a variable that owns nothing at that point (`owns == NO`), where nothing is dropped.
   - **`_Take`** leaves it alone: the move checker treats a variable emptied with `_Take` as still holding a value, `nullptr`, and the existing null check skips it.
4. **The drop tests the flag only where it must.** Each scope end, `break`, `continue` and `return` has its own exit action with its own `owns`. A `YES` action drops with no test, a `NO` action drops nothing, and only a `MAYBE` action is wrapped in `if (flag)`. The null check on a `_Nullable` owned pointer stays inside it.
5. **Overwrite order** for a flagged variable whose overwrite is `MAYBE`, extending ADR 0002 decision 2:

   `new = rhs; was_live = flag; old = x; x = new; flag = 1; if (was_live) drop(old);`

   `was_live` is read after the right-hand side, so a move of `x` there has already cleared the flag. The flag is 1 and `x` holds the new value while a `[[sc::drop]]` destructor runs on `old`. `old = x` runs whether or not `was_live` is set, which reads no uninitialized memory: since `ff646b8` Backend A gives an owned variable with no initializer `= {}` or `= nullptr`, and a moved-from variable keeps its bits. An overwrite whose `owns` is `YES` keeps ADR 0002's sequence, with no `was_live`.
6. **The move checker marks the AST, and both backends lower the marks.** MIR is the checkers' model and no backend reads it, and each backend found its move positions on its own, which is how they came to disagree. So the move checker, from its MIR statements, writes four marks back onto the AST the backends read: a declaration has a flag; a move site clears it; a whole-variable assignment sets it; an exit or overwrite action tests it. A backend emits what the marks say and decides nothing about flags itself.
7. **Names.** A flag is the hidden local `_sc_live_<name>`, declared in the variable's own scope, so a flag in a sibling or nested block with the same variable name is a different local. Native code gives every declaration a stack slot of its own and resolves a name through the scopes open at that point, exactly as for the variable itself. `SC0240` keeps program names out of the prefix, and `SC0235` already rejects a jump whose drop would reach a variable that an inner one of the same name hides, which covers its flag test too.
8. **Native code still frees nothing** (ADR 0001 decision 7): there a flag decides only whether destructors run.
9. **`SC0308` is retired.** Both of its cases, moved on one branch and set on one branch only, now drop correctly. `docs/DIAGNOSTICS.md` keeps the code as retired, and it is not reused.
10. **Debug information** is unchanged in kind: a flag is described like the existing hidden temporaries `_sc_old` and `_sc_new`, as an ordinary local, by both backends.

## Considered options

- **Keep Backend A's null sentinel for pointers and add flags for other types only:** rejected. Native code would still need a pointer path of its own, and the backends would follow two rules.
- **A flag on every owned variable:** rejected. It would change the code generated for every unit and cost a store at every fill and move, though only one corpus drop needs a flag.
- **Per-field flags:** rejected for now. They would let `SC0306` and the owned-field writes go, but that redesigns partial moves, a separate decision.
- **Flag operations in MIR, lowered by both backends:** not possible as things stand, because no backend reads MIR (decision 6).
- **Hidden names in a spelling programs cannot write:** none exists, since any C identifier can be written; reserving a prefix (`SC0240`) is the only fix.

## Consequences

- Values moved on some paths no longer leak at scope exit, and native code agrees with Backend A on pointers.
- Assigning over a variable moved or set on one branch compiles and drops the old value where there is one.
- Codegen identity is a hard gate: 151 of the 152 units stay byte-identical on Backend A, SSE2, AVX2, AArch64 and Win64. `tests/pass/01_ownership_move.sc` changes, with a flag set at `p`'s declaration, a clear at the move `q = p` and its exit drop wrapped in the test, and the change is reported byte for byte. With `-g`, `.text` and `.eh_frame` stay identical to the build without it on the 151 unchanged units, and `llvm-dwarfdump --verify` is clean on the changed ones.
- Testing: runtime probes that count each destructor run, for a struct, a tagged union, an owned slice and an owned pointer moved on some paths, at a block end, `break`, `continue` and `return`, in loops, and over overwrites (including one whose right-hand side moves the target) on Backend A, Fil-C and native SSE2, AVX2, AArch64 and Win64. Fil-C traps any double free.

## Delivery

1. Landed: `2492f97`, `SC0240`: no program name in the compiler's `_sc_` prefix.
2. This ADR and the glossary term **drop flag**. No code changes.
3. Landed in `f6fe22c`: both backends use flags at scope exits. M5c covers conditional moves and initialization, sibling and nested locals, loop exits, `_Take` on an allocated handle, and both ownership paths of a nonempty slice supplied through the C ABI.
4. Implemented: both backends save the drop flag after evaluating the right-hand side and consult it after storing the replacement. `SC0308` is retired. The former rejection is now `tests/pass/19_overwrite_maybe_moved.sc`, and negative test 41 checks `SC0302` for a field write into a maybe-moved struct.

## Deferred, each its own follow-up

- **DWARF 5 for native debug information**, with `DW_AT_artificial` on compiler-generated locals (`_sc_old`, `_sc_new`, `_sc_live_<name>`), when native DWARF is next upgraded (https://dwarfstd.org/dwarf5std.html).
- **Per-field flags**, which would lift `SC0306` and the owned-field writes into a struct that is not live.
- **`stdlib/slice.h`**: `SC_SPLIT_AT_MUT` declares `_sc_s` and `_sc_m`, which `SC0240` now rejects. The macro did not compile as Safe C23 before (`SC0110`) and no test includes it.
