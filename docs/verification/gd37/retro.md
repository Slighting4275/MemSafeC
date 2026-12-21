# GD37 follow-up · Check a live lexical occurrence

The [original statement](freeze.md) asks whether every accepted nonempty argument slice denotes the same ordered raw occurrences up to last read. The [historical implementation](report.md) checks the collected slot and a conditional read loan. The follow-up at `99bb118b5e37460722dbcef67d9a3cd38f825957` also checks the file reference behind a particular token. It covers four executions of the real bindgen caller, with a verification-only copy of the preprocessor.

**03a, 03b, 03c, P03 and 12b remain open.** Gross and net original premise elimination are both zero. The historical refusals, nine open rows, five open cycle members, three scoped or conditional subdivisions and continuous general prefix through pp.c:1076 are unchanged. The replay adds a finite test of the missing relationship. No compiler source or production behavior changed.

## Run the check

Use the default build directory and the [pinned Fil-C installation](../../FILC_POLICY.md). From the source root run these commands.

~~~sh
make -j6 verify-gd37-seed
build/tests/gd37_seed_replay build/gd37/seed.cert
make -j6 verify-gd37
~~~

The first command checks the GD37 source hashes, invokes [the observer](../../../verification/gd37/seed/observe.c), compares both expected SC0029 diagnostics byte for byte, runs [the independent reader](../../../verification/gd37/seed/replay.c) and checks ten invalid changes. The second command consumes the saved certificate alone. The third also runs the [historical acceptance checks](replay.md), including the original production refusal at exit 86. The seed reader uses 0 for a matching finite replay, 1 for an invalid derivation and 2 for an unavailable or unreadable input. Its tab-separated output is saved separately as `build/gd37/seed.tsv`.

### What the four cases establish

| Source | Watched position | Paste and continuation |
| --- | --- | --- |
| [Direct](../../../verification/gd37/seed/direct.h) | `wid` at byte 28, after the raw star | `widz` succeeds |
| [Direct failure](../../../verification/gd37/seed/failure.h) | Same file ID, offset and spelling in a later registration | `wid+` fails after both reads |
| [Nested](../../../verification/gd37/seed/nested.h) | Byte 45, outer raw index 4, inner index 1 | F retains its raw slice while K runs. Cache spellings are `int * widz ( void )` |
| [Nested failure](../../../verification/gd37/seed/failed_child.h) | Same coordinates in a later registration | The failed child leaves `int` in the cache with expanded set. Cleanup follows without successful consumption |

The reader reconstructs lexical positions, the watched symbol and the reverse stack index from the four exact source strings. It allows all three startup symbols to precede the two predefined macros in any initializer order. On the direct path the ordinary prefix consumes `int`, so the wrapper starts at K. In the nested cases F includes that token in its argument, and the child emits it before K. The trace binds line wrapping at 610, entry at 612, reverse seeding at 590, the earlier pops, collection at 425 and 445, selection and publication at 534 and 536, and the file reads at 313 and 314. K uses an adjacent paste with a nonempty argument. Its raw star precedes the watched identifier. The final observation checks the two copied operand strings after production memcpy, before temporary scanning.

The observer registers the one successful root load in each invocation. The source manager copies the file and initializes its bytes and terminator. The observer tracks that manager, file and content pointer through the selected reads. The reader treats the registration ordinal as the lifetime event of the one file in that run. For the watched left operand it parses both words of each coordinate and checks them against the initialized extent using [GD31](../../../verification/gd31/resource.h). Two matching read shares recombine to the original share, and a single share cannot write. Copies reuse the active read. The reader recomputes the watched identifier's hash and checks the reported first bucket and entry. Both operand spellings have the file guard. The observer checks the right operand’s zero high words. Replay checks its one-byte interval against the source and the reported right view. The test changes just the event on the second raw append to the first registration and requires the stale judgment. It separately changes both high words, slot, hide, inverse, right interval, copied text, and the length or spelling of the failed prefix.

### Trust and next inference

The reader links no production code. A standalone replay establishes consistency with supplied observations. The aggregate also regenerates them from the pinned source. It relies on correct execution of the observation insertions, complete reporting at the selected sites, the host allocation and source-manager contracts, and attribution of retained descriptors and physical addresses. Spacing, backing identity during the parent loan and pointer comparisons are observer checks. Cache comparisons cover length and rendered spellings. They establish neither a complete cache representation nor disposal authority. These small files have zero high words and no watched hash collision. Historical wide and interner evidence retains its own scope.

Before claiming progress on an original premise, identify its producer, consumer and a mutation distinguishing the two states. Require an independent check that succeeds from the producer and rejects that mutation. Record the domain and any remaining caller hypothesis. A green historical refusal alone carries no progress credit.

The next missing inference is still [the live referent at every applicable pop](handoff.md). Extend the source-to-pop argument to arbitrary admitted lexical returns, rewritten tokens and scheduled survivors, and preserve one compatible caller heap through all intervening services. The four runs supply no induction over those executions and no universal production instantiation of the GD36 restrictions.

[Follow-up validation](retro-validation.md) · [Qualification tools and reconstruction](qualification.md) · [Development base and publication checks](publication.md)
