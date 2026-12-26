# Temporaries end with their full expression

**Status: accepted (2026-12-26).**

ADR 0001 gives a temporary struct a cleanup only when one of its owned fields moves out. Every other owned temporary was forgotten. `make();`, `(void)make().size;` and `f(make().size)` never ran the destructor or freed the memory, on either backend. A discarded `sc_lock_acquire(&m);` left the mutex locked, so the next lock trapped, although the lock checker already treated it as released.

The checkers did not know about these values either, so once a temporary is dropped, a borrow of it could be used afterwards.

## Decisions

1. **An owned value that nothing takes over is dropped where its full expression ends**, in reverse order of creation. A call argument, initializer, assignment or `return` that takes ownership is unaffected. The full expressions are those of C: an expression statement, an initializer, a condition, each `for` clause and a `return` value. A `return` value's temporaries are dropped before any `defer` runs.
2. **A temporary created on some paths only has a live flag**, as named variables do in ADR 0004: `k && make().ok`, or `(k ? w : make()).size`, which copies the arm that names a variable and drops only the other.
3. **The plan is made once, in the type checker.** `sc_plan_owners` walks a full expression in evaluation order and marks each such value with a `ScTemporaryDrop`, the record ADR 0001 already used for partial moves. Both backends follow it. Native code runs destructors and frees nothing, as ADR 0001 decided.
4. **MIR drops the same temporaries**, so the move, borrow and region checks see them. A borrow of a temporary that outlives the full expression reports `SC0401`.
5. **What an owner points to lives as long as the place that holds the owner.** `&n->v->a`, where `v` is owned, borrows from `n`. It was tied to a copy of the pointer, which rejected valid functions and let the borrow outlive the owner.

## Considered options

- **Rejecting a discarded owner:** rejected. `f(make().size)` is ordinary code, and an error would force a variable for each temporary.
- **Extending the life of a borrowed temporary to its variable, as C++ and Rust do:** not done. It can be added later without breaking accepted programs.

## Consequences

- Programs that leaked now run destructors, so output from a destructor may appear where it did not before.
- Tests: `tests/types/temporaries.sc` on both backends, and `tests/types/owners.sc` with heap values from a C caller that shows each free.
