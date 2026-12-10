# Recursive drop glue: custom destructors own everything, partial moves go through `_Take`

**Status: accepted (2026-12-09).**

Item 2 of SPEC Q5 promises **drop glue** for structs without a **custom destructor**, but no backend generated it: a struct's owned fields leaked on every backend, and `T *_Owned` freed its pointee without dropping that pointee's fields. We generate the glue as one function per struct type behind the existing **exit plan**. For it to be sound, we forbid **partial moves** out of structs that have glue and restrict **`_Take`** to `_Nullable` places. That restriction also closes a soundness hole that exists today: `_Take(s.a)` on a non-nullable field followed by `*s.a` type-checks and reads null.

## Decisions

1. **A custom destructor owns everything.** When a struct has `[[sc::drop(fn)]]`, only `fn` runs. The compiler drops none of its fields, whether before or after `fn`. A struct embedded by value that has its own value destructor `g` is dropped by its parent's glue as `g(&outer->inner)`, without going into `inner`'s fields.
2. **No partial moves out of a struct with drop glue.** A plain move of an owned field out of such a struct is an error. A `_Nullable` pointer field is emptied with `_Take`, and the glue's null check then skips it. Any other owned field moves only when the whole struct moves. Moveck stays per variable. For the same reason, an owned value can't be moved out from behind a pointer (`p->a`, `(*p).a`, `*pp`) in safe mode: the variable that owns the place is out of the function's sight, and its drop would release the value again. `_Take` empties such a place.
3. **`_Take` accepts only `_Nullable` places in safe mode.** A slot `_Take` empties is then always allowed by its type to hold null.
4. **Owned fields of a custom-destructor struct must be `_Nullable` pointers or slices.** This holds for both kinds of custom destructor, value (`[[sc::drop]]`) and handle (`[[sc::drop_ptr]]`). The destructor gets a borrow, `struct S *p`, and `_Take(p->f)` is its only way to release `f`. This also applies to a field held by value whose type needs dropping: no `_Nullable` can be written on it, so the field is rejected with the same diagnostic. The fix is a `_Nullable` owned pointer to that type, or dropping the custom destructor so the glue handles the field. Calling the inner type's own destructor by hand was considered and rejected: the compiler could not check it, and types whose cleanup is only drop glue have no name to call.
5. **The glue goes all the way down.** Dropping a `T *_Owned` drops `*p` first and then frees `p`:
   - a value destructor runs `fn(p)` and then the compiler frees `p`;
   - a handle destructor runs `fn(p)` and the compiler frees nothing;
   - a struct with drop glue gets its glue run, then the compiler frees `p`.

   An owned slice drops elements `len - 1` down to `0`, guarded by `ptr != nullptr`, and then frees `ptr`. Fields drop last declared first.
6. **One glue function per struct type, with internal linkage.** It is named `_sc_drop_struct_<Tag>`: `static` in Backend A, and `STB_LOCAL` (or the Mach-O/COFF equivalent) in native code. A translation unit gets one only for types it actually drops, emitted in type declaration order, with or without `-g`. A function rather than inline code is needed because recursive types (`struct node { struct node *_Owned _Nullable next; }`) can't be expanded inline. The cost is stack depth that grows with a chain's length, as in Rust. Only struct tags can need dropping, because tagged unions are structs in Safe C23 and untagged unions are rejected outright (SC0201). C struct and union tags also share one namespace, so no `_sc_drop_union_` form exists.
7. **Native code calls destructors but frees nothing.** Native code has no `free` unless an object that supplies it is linked (SC0805). Its glue calls every value and handle destructor it reaches and skips heap frees. One existing behaviour changes: a `T *_Owned` whose `T` has a value destructor now calls it on native, where it was skipped before. Nothing in the corpus has that shape.
8. **Tagged unions drop their active variant**, chosen by one test of the tag per variant that needs dropping. Untagged unions can't hold owned fields, because SC0201 already rejects every untagged union in every mode.
9. **Arrays of owned elements are rejected for now.** This covers arrays of owned pointers or slices, and arrays of structs that need dropping, checked transitively. A struct whose only cleanup is a handle destructor needs no drop when held by value, so an array of it is accepted. Such arrays compile today and leak every element. The error stands until owned arrays are supported.

## Considered options

- **Rust's rule** (run `drop`, then drop the fields anyway): rejected. A C destructor that frees its own fields would free them twice, and SPEC Q5 says glue is only for structs without a destructor.
- **Per-field move tracking in moveck:** rejected. It means splitting move state per place in moveck and in all three lowerings, while `_Take` plus a runtime null check gives the same safety. Nothing in the corpus moves a field out of a struct that owns things.
- **Calling `free` on native code whenever one is linked:** rejected, because what a program drops would then depend on the link line.
- **Exported or COMDAT glue:** rejected. ELF, Mach-O and COFF each handle these differently, and it would threaten deterministic output (the dSYM `LC_UUID` among them).

## Consequences

- The new errors (partial move, `_Take` on a non-nullable place, a non-nullable owned field in a custom-destructor struct, an owned array) break nothing in the current corpus. All four were counted at zero.
- A program with no droppable structs emits no glue, so all 119 codegen-identity units must stay byte-identical. With glue present, `.text` and `.eh_frame` stay identical with and without `-g`, and `readelf` and `llvm-dwarfdump --verify` report nothing.
- Testing:
  - Runtime probes on all four backends check how many times each destructor runs and in what order.
  - Fil-C traps any double free.
  - A structural test of the emitted glue covers direct owned fields, a pointee dropped before its pointer is freed, slice elements dropped in reverse before the buffer is freed, and the null check that makes `_Take` safe. This test is the only check against leaks, because neither Fil-C nor native code reports one.

## Implementation notes

- **Native glue is private by construction.** Native output is a whole-program executable with no object-level symbol table, so there is no `STB_LOCAL` (or Mach-O/COFF) symbol to set: nothing outside the image can name a glue function. Decision 6's linkage requirement binds the day native code emits relocatable objects.
- **Owned slices can't yet be built from Safe C23 source.** The reverse element drop of decision 5 is therefore checked structurally, by `tests/drop_glue_test.c`; at run time only the `ptr != nullptr` skip runs.
- **Runtime probes.** The trap matrix runs the drop glue probes on Backend A, native x86-64, native AArch64 and the Fil-C oracle. Section 7 of `tests/run_m5c_audit_tests.c` runs them again in native code for SSE2, AVX2, AArch64 and Win64, together with a value destructor reached through an owned pointer (decision 7), which only native code can run because the others would free its stack pointee.

## Delivery

1. A bug fix commit, landing first: `_Take` accepts only `_Nullable` places in safe mode, with the null-read program as its regression probe.
2. The glue work, built test-first, keeping codegen identity on every unit that has no droppable struct.

## Deferred, each its own follow-up

- **Drop on overwrite** (next): `p = mk();` leaks the old value today.
- **Arrays of owned elements:** lifts decision 9.
- **Drop flags:** a struct value that is moved on only some paths is skipped at scope exit, so it leaks rather than being freed twice.
- **Temporaries:** moving a field out of a call result (`sink(mk().a)`) is accepted, and nothing drops the temporary's other fields, so they leak.
