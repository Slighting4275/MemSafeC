# Keep mutexes in place and follow borrows through calls

**Status** Proposed on 2026-12-28.

## Why the lock check needs the borrow check

Suppose a caller holds `m`, passes `&m` to a helper and then writes a global
guarded by `m`. If the helper can call `sc_mutex_unlock(p)`, the caller's
lock state no longer describes the running program. Copying a locked mutex
or overwriting it with a fresh one also breaks that relationship.

## Decisions

1. Initialize a mutex in place. A record containing one inherits the
   restriction, including through arrays. A pointer to a mutex is shareable.
   Manual lock and unlock calls require the address of a named mutex or
   member. A helper receiving only a pointer can acquire its own guard.
   A pointer alone gives no right to release the caller's lock.
2. The checker models the mutex reference in a guard and the references
   retained by a thread scope. These fields have no source names. Moving
   a guard carries its borrow with it. A worker's mutable access lasts
   through the end of the scope, even if the caller kept a copy of the
   pointer or a record containing it.
3. Check call arguments together, including references the callee may use
   through a record. For instance, passing a writable image tile and a
   slice of that tile to the same call gives two ways to change the same
   storage. The image tool now keeps the byte buffers outside the tile.
4. Follow references through the memory reachable from arguments. Group
   deeper locations by the member used to reach them and merge possible
   sources when precision runs out. Include writes, takes and destructor
   accesses. A visible body can rule out fields it never uses. An unknown
   call needs a conservative summary. A movable owner has no stable slots
   for tracking references stored behind it, so those stores require
   static referents.

## Why compare each possible loan

A helper may return its input pointer or a pointer reached through it.
Two results can have the same source without being interchangeable. At
a control-flow join, one incoming path can use a result directly while
another reaches the same storage through a different result.

For each possible loan of the access, `sc_loans_apart` follows the sources
that may have been copied. When a competing loan appears on that path,
the checker repeats the search with that loan excluded. If a path still
reaches one of its parents, the competing loan can be a separate result.
The checker includes conflicts from every possible loan. Adding a path
at a join cannot erase a conflict found on another path. Loop iterations
also distinguish the current loan from earlier uses of its site.

## Evidence and limits

The [reference cases](../../tests/reference_cases.inc) run in
`make thread-wf-test`. They cover loan conflicts, last use and evaluation
order (MSC-004, MSC-005, MSC-016, MSC-028), lifetime and arena invalidation
(MSC-002, MSC-008, MSC-012), and sharing and lock authority (MSC-019
through MSC-021). The [call cases](../../verification/call_cases.h) and
[overwrite cases](../../verification/surviving_cases.h) run in
`make verify-proofs`. They exercise both alias rejection at a call and
reference replacement within a single argument.

These are regression cases. They do not establish soundness for all
programs. Conservative merging can reject a safe update through a linked
structure. The checker also cannot guarantee freedom from deadlock.
