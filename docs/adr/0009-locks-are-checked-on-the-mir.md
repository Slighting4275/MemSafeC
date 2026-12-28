# Locks are checked on the MIR

**Status: accepted (2026-12-27).**

The lock check built its own control flow graph from the syntax tree, about 1,500 lines in `threadck.c` beside the MIR that the move, borrow, region and flow checks share. The two graphs disagreed. The lock graph visited an expression without the order in which its operands run, so `need(rel(k))`, where `rel` takes the guard, counted as a call with the lock held. It followed references by name only, so a reference that a program or a callee stored through a pointer was lost.

## Decisions

1. **`src/check/lockck.c` runs on the MIR**, as a forward dataflow over its blocks. The MIR already has the evaluation order, the drops, and the moves of guards and references. A mutex is held where every path to that point holds it.
2. **Lowering writes lock steps beside the statements.** What an expression does to a mutex is not in a statement: which global it reads, and which mutex that global names. A **lock step** says so, and has the index of the statement it comes before.
3. **A lock step is not a kind of statement.** No other check would read it, and each would have to skip it. The proofs in `verification/` name every kind of statement, so they would change for something that none of them is about. They check that a lock step changes no statement, terminator or edge.
4. **A guard that can be written to through a pointer has no authority.** `&k` ends what `k` allows, unless the pointer is to `const`, because whoever has the pointer can release the mutex.
5. **Static initializers stay in `threadck.c`.** They have no MIR, and run with no lock held.

## Considered options

- **Correct the order in the old graph:** rejected. Each of the errors would need its own fix, and the next change to lowering would divide the two again.
- **Use the MIR in the value range analysis as well:** not done. It runs before lowering and writes its results into the syntax tree, for lowering and both backends to read.

## Consequences

- Programs with these races are now `SC0703`. The CHANGELOG lists them.
- Code that cannot run, such as the body of `if (false)`, has no MIR that can be reached. Its locks are not checked.
- At the time of this decision a callee could unlock a mutex through a pointer while its caller still counted it as held. [ADR 0010](0010-mutexes-and-borrows.md) restricts manual lock operations and ties each guard to the mutex it borrows.
- Tests: group 9 of `tests/thread_wf_test.c`, with programs that must be refused and similar ones that must not.
