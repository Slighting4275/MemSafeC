# Drop on overwrite: an assignment releases the value it replaces

**Status: accepted (2026-12-10).**

ADR 0001 deferred **drop on overwrite**: `p = mk();` on a live owned `p` leaks the old value on every backend, and so does every other assignment over an owned place. We drop the old value at the assignment, after the new one is computed, through the **exit plan** machinery ADR 0001 built. The **move checker** decides at each write whether the target still owns a value; where it might or might not, the assignment is an error until **drop flags** exist. Inside `__unsafe`, a store through a pointer stays a **raw store**, because unsafe code writes into memory that holds no value yet.

Measured before this ADR, over all 113 corpus `.sc` files, the multi-file units and the programs the test runners generate:

- there is no owned overwrite in safe code: live, moved on some paths, re-initialized after a move, field or through a pointer;
- the only owned stores through a pointer are 3 inside `__unsafe` in `tests/pass/13_drop_glue_heap.sc`, each into memory `malloc` just returned (`n->next = head;`, `a.b->a = malloc(...)`, `a.b->a->b = nullptr;`).

The change that made drop dispatch on a tagged union's tag sound landed first, as a bug fix: `f4d654d` stops safe code from forging a tag.

## Decisions

1. **The write decides, after the right-hand side.** At each assignment of an owned value, the move checker takes the target's state after the right-hand side has run, from the same must and may analyses that scope exit uses:
   - **dead** (moved on every path, moved by the right-hand side itself, or declared and never initialized): the store re-initializes it and nothing is dropped. `p = p;`, `s = s;` and `p = transform(p);` are dead at the write, because their right-hand side moves the target out;
   - **live** on every path: the old value is dropped, on every loop iteration that overwrites one;
   - **moved on some paths only**: `error[SC0308]`, until drop flags record which paths still own it.
2. **Order: right-hand side first, then the place, once.** An overwrite runs `tmp = rhs; slot = &lhs; old = *slot; *slot = tmp; drop(old);`, and for a variable `tmp = rhs; old = p; p = tmp; drop(old);`. The place is evaluated after the right-hand side because that is where the move and borrow checkers already put it: the null check and the write through a pointer follow the right-hand side in MIR, which is why `p->next = consume(p);` is rejected (`SC0302`). Taking the address first would hold a pointer the checkers never saw, which a right-hand side that frees or moves its container would leave dangling. The drop runs last, so the place already holds the new, valid value while a `[[sc::drop]]` destructor runs on `old`. `p = _Take(p->next);` empties `p->next`, stores the successor in `p`, then drops the old node, whose `next` is now `nullptr`.
3. **Where the place lives decides the rule** (`has_deref` on the place, the signal `SC0307` uses):
   - **No dereference on the path** (a variable, a parameter, `s.a`, `s.inner.a`): the root variable's state under decision 1, and the old value at the full path is dropped. Writing an owned field needs the whole struct live: into an uninitialized struct it is `error[SC0301]`, into a moved or partly moved one `error[SC0302]`, each with a note that the value would leak because the struct is not dropped. Writing a scalar field piecewise stays as it is. These writes drop the same way inside `__unsafe`, because the move checker tracks variables exactly.
   - **A dereference anywhere on the path** (`*pp`, `p->a`, `(*p).inner.a`, `s.q->a`), and **an owned slice's element** (`xs[i]`, whose buffer is behind `xs.ptr`): in safe code the old value is always dropped, behind a null check when the type is `_Nullable`, after the bounds check for a slice. Since `SC0307`, safe code can empty such a place only with `_Take`, so it always holds a live value or `nullptr`. Inside `__unsafe` the store is raw and drops nothing: authors who overwrite live memory there `_Take` it first. `s.q->a` still needs `s` initialized, as any read of `s.q` does.
   - **A whole struct**, a tagged union included: the old value's drop, its glue or its `[[sc::drop]]` destructor; for a tagged union, the variant the old tag selects. Writing one variant field needs the tag test `SC0504` already requires, then drops that field's old value.
   - **A field of a struct with a custom destructor** behaves like any field. ADR 0001 decision 4 makes such fields `_Nullable`, so the drop is behind a null check, as `sink(_Take(s.a)); s.a = v;` would be.
4. **The overwrite drop is an exit action.** The type checker attaches one `ScExitAction` of kind `SC_EXIT_DROP` to each assignment of an owned value. Its `glue`, `drop` and `drop_destructors` come from the builder scope exit uses, aimed at a synthetic `_sc_old` temporary rather than at the place (the right-hand side's temporary is `_sc_new`, since `_Take` already declares `_sc_tmp`), so `_sc_drop_struct_<Tag>(&_sc_old)` and a `[[sc::drop]]` call take its address on Backend A and in native code alike. MIR lowering emits `SC_MIR_DROP` naming that action after the right-hand side and before `WRITE_PLACE`. The move checker records `owns` on it as it does at scope exit; `MAYBE` there is `SC0308`. In safe code a store through a pointer forces `owns` to `YES`; inside `__unsafe` it gets no action. Backend A and native code emit the decision 2 sequence only when `owns` is `YES` (or `MAYBE`, which `SC0308` has already rejected); otherwise, `owns` included `UNKNOWN` when lowering runs before the move checker, the store is emitted as today.
5. **Native code calls destructors but frees nothing**, as ADR 0001 decision 7 settled: its overwrite drop runs the destructors the old value reaches and skips heap frees.
6. **Diagnostics.**
   - `SC0308` (new): *overwriting an owned variable that is moved on only some paths; assign it on every path, or empty it with `_Take` first*, with a secondary label at the move.
   - `SC0301` and `SC0302` gain the owned-field write into a struct that is not live.
   - `SC0309` (new, found while implementing): *an assignment that drops the value it overwrites must be a statement of its own*, for one used as a value (`eat(t = mk())`, a condition), whose drop would have no statement to run after the store in.

## Considered options

- **Drop flags now**, a runtime bit per variable that is moved on some paths: rejected for this change. Nothing in the corpus needs it, `SC0308` keeps the case sound in the meantime, and the flags also settle the leak ADR 0001 deferred at scope exit, so they belong in one change of their own.
- **Taking the place's address before the right-hand side:** rejected. It disagrees with the checkers about when the place is evaluated, and can leave the slot dangling (decision 2).
- **Dropping on stores through a pointer inside `__unsafe` too:** rejected. All 3 such stores in the corpus fill fresh `malloc` memory, where the drop would run glue on garbage.
- **A raw-store built-in** (`sc_ptr_write`) so unsafe code could opt out per store: rejected while the built-in freeze holds; the `__unsafe` rule gives the same control with no new built-in.
- **A separate mechanism for overwrite drops:** rejected. The exit action already carries both backends' drops, the native split and the `owns` analysis.

## Consequences

- The new errors break nothing: the corpus has no owned overwrite at all.
- Codegen identity is a hard gate. An overwrite whose target is dead or uninitialized compiles exactly as today, and the only overwrites in the corpus are the 3 raw stores in `__unsafe`, so every codegen-identity unit (134 at `f4d654d`) must stay byte-identical. With overwrite drops present, `.text` and `.eh_frame` stay identical with and without `-g`, and `llvm-dwarfdump --verify` reports nothing.
- Authors of `__unsafe` code own the old value of anything they overwrite through a pointer.
- Testing:
  - runtime probes on all four backends count each destructor run and its order, and section 7 of `tests/run_m5c_audit_tests.c` runs them in native code for SSE2, AVX2, AArch64 and Win64;
  - `p = p`, `s = s` and `p = transform(p)` drop nothing at the write and exactly once at scope exit;
  - Fil-C traps any double free;
  - a structural test checks the emitted order (`tmp`, `old`, store, drop) and that a dead target gets a plain store, not that sequence;
  - the built-in freeze stays in force.

## Delivery

1. Landed: `f4d654d`, safe code cannot forge a tagged union's tag.
2. Landed: `4710e3c`, this ADR, the glossary terms (**drop on overwrite**, **raw store**) and the new rejections (`SC0308`, the owned-field writes under `SC0301` and `SC0302`). No generated code changes, so codegen identity holds on every unit but the new `tests/fail` programs.
3. Landed: `1715266`, the overwrite drops on Backend A and in native code, built test-first.

## Deferred, each its own follow-up

- **Drop flags:** lift `SC0308`, and stop leaking a value moved on some paths at scope exit.
- **Arrays of owned elements** (ADR 0001 decision 9), whose element overwrites then follow decision 3.
- **Temporaries:** completed in [ADR 0008](0008-temporaries-end-with-their-full-expression.md).
