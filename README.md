# MemSafeC (`safec23`)

A standalone compiler for **Safe C23**, a checked dialect of ISO C23. The compiler is written in strict C23 (`-std=c23`) and built with **Fil-C** (`/opt/fil/bin/filcc`).

MemSafeC checks ownership, borrowing, and bounds. Its native cross-compiler emits platform C ABI executables directly, and generated safe binaries use deterministic cleanup. The release safety requirement covers both backends and their library and FFI boundaries. [Compiler specification](docs/SPEC.md#hard-engineering-rules)

## Unreleased

### What a waiting macro call keeps (GD44)

With `S(x)` defined as `#x`, the stringified token is built at pp.c 389 and can come back through rescanning into a later macro argument. The [GD44 proofs](docs/verification/gd44/report.md) show that a suspended parent keeps its payloads and earlier slots while a child expands, and that every ordinary child return supplies exactly the emissions it performed, including on failure. Both are reviewed written proofs. The Fil-C checker establishes a narrower conditional result.

The general current-payload safety for every argument (original 03a) is still open. The next step is the decimal length at 301–302. See the [premise ledger](docs/verification/gd44/ledger.md) and [replay](docs/verification/gd44/reproduction.md) for `make -j6 verify-gd44`. The [local qualification](docs/verification/gd44/qualification.md) passed all 27 mandatory runs, seven separate safety checks and nine release-local gates. Four physical platforms and independent external assessment remain outstanding.

Read the walkthrough on the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Forward-Backward-Ownership) or [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Forward-Backward-Ownership).

### Following a macro argument through rescanning (GD43)

A replacement can start a macro call that the remaining source finishes. If both parts supply the same identifier, the spelling alone cannot tell you which occurrence was collected. The [GD43 proof](docs/verification/gd43/proof.md#a-mixed-family-with-two-provenances) follows any chosen occurrence in a restricted family from the pending stack into the raw argument, even when a vector grows.

The general proof still needs to show that every producer and intervening service keeps the required data readable. See the [assessment](docs/verification/gd43/report.md) and [guarded replay](docs/verification/gd43/preflight.md) for `make -j6 verify-gd43`. The [local qualification](docs/verification/gd43/qualification/report.md) passed all 27 mandatory runs, seven separate safety checks and nine release-local gates. Four physical platforms and independent external assessment remain outstanding.

Read the walkthrough on the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Scheduled-Token-Ownership) or [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Scheduled-Token-Ownership).

### Generated macro spellings (GD42)

With `M(a)` defined as `a` and `K(x)` as `x ## z`, both `M(K(wid))` and `M(K)(wid)` produce `widz`. Only the first constructs the name while M is waiting for its argument. The [GD42 proof](docs/verification/gd42/proof.md) follows that name from the temporary scanner to a live arena copy and through M's cache. The checker rejects a token that points back into the retired scanner, even when its symbol and bytes match.

Compare those two calls with the direct spelling `M(widz)` in the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Generated-Macro-Spelling) or [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Generated-Macro-Spelling). The [guarded replay](docs/verification/gd42/preflight.md) shows how to run `make -j6 verify-gd42` and reproduce the [open obligation for arbitrary collected arguments](docs/verification/gd42/acceptance.md#exact-remaining-inference).

### Nested macro argument caches (GD41)

In `M(J(K))(wid)` with two identity macros, each call lends its own embedded output descriptor. J's cache is freed before K reaches M's cache. The [GD41 derivation](docs/verification/gd41/ownership.md) follows the surviving spelling and hide history to the first paste operands. It also explains why a failed expansion can leave initialized tokens that the caller must discard. See the [limits](docs/verification/gd41/report.md) and [guarded replay](docs/verification/gd41/preflight.md) for `make -j6 verify-gd41`.
[GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Recursive-Argument-Ownership) · [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Recursive-Argument-Ownership)

### Argument lifetime across macro expansion (GD40)

In `M(K)(wid)`, an identity macro can copy `K` from its argument cache, free that cache and still invoke `K` on `(wid)`. The [GD40 proof](docs/verification/gd40/report.md) tracks the token's source spelling separately from its temporary slot. It also checks a [family of unused arguments](docs/verification/gd40/ownership.md), including nested commas. General recursive calls remain open. See [replay](docs/verification/gd40/acceptance.md) and the [storage policy](docs/STORAGE.md) before running `make -j6 verify-gd40`.

The qualified GD40 revision passed all 27 required gate executions across three independent builds and the separate seven-check safety plan. The [GD40 report](docs/verification/gd40/report.md) records zero original production premises discharged. Read the walkthrough on the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Bindgen-Argument-Retirement) or [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Bindgen-Argument-Retirement).

### Lexical suffixes through macro expansion (GD39)

When `M` expands to `K`, how does the preprocessor keep the `(wid)` in `M(wid)` available to `K`? The [GD39 proof](docs/verification/gd39/suffix.md) follows the pending tokens on the rescan stack. One replacement fits the slot just vacated. A second token can force the stack to move while the spelling stays in the source file. The checker covers a [restricted family of forwarding chains](docs/verification/gd39/report.md) through the first paste operands. See [guarded replay](docs/verification/gd39/acceptance.md) for `make -j6 verify-gd39`.

### Lexical provenance in bindgen (GD38)

For a file that defines `K(x)` as `x ## z` and immediately calls it, the [GD38 derivation](docs/verification/gd38/lexical.md) tracks a variable number of stars and a variable-width name from the source file into the raw argument and the first paste. It checks which allocation owns the bytes even if a token vector moves. See [guarded replay](docs/verification/gd38/acceptance.md) for `make -j6 verify-gd38`.

### Bindgen argument preservation (GD37)

Run `make -j6 verify-gd37-seed` to follow the spelling of `wid` from the lexer into a macro argument and through a token paste. The [four-case walkthrough](docs/verification/gd37/retro.md) shows why a failed expansion can leave a populated cache. It also links the [qualification prerequisites](docs/verification/gd37/qualification.md).

Run `make -j6 verify-gd37` to check raw argument positions, changes of backing and suspended read loans. The [report](docs/verification/gd37/report.md) explains which lifetime and permission obligations remain open. [Replay instructions](docs/verification/gd37/replay.md) include the production demand and its expected refusal.

Read the argument preservation walkthrough on the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Bindgen-Argument-Preservation) or [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Bindgen-Argument-Preservation).

### Bindgen paste operands (GD36)

Run `make -j6 verify-gd36` to check which private vector operations can update an operand, how copies retain spelling and hide history, and which assumptions must hold together at a paste. The [qualification report](docs/verification/gd36/report.md) explains why the original caller theorem remains open. The [standalone commands](docs/verification/gd36/replay.md) separate finite replay, conditional proofs and the production demand.

Run `make -j6 verify-gd36-stage` to compare primary and restored compact replay. The [GD36 follow-up](docs/verification/gd36/follow-up.md) covers independent operand checks, the runtime input list, retirement across cleanup steps and named rejection diagnostics.

### Bindgen input descriptors (GD35)

Bindgen can expand a macro successfully even when the verification tool misses state that the caller will read again. In this two-line header the caller still needs the length of its input stack after the macro finishes.

```c
#define D ;
int x D
```

Run `make -j6 verify-gd35` with the pinned Fil-C installation. The regression checks both the input stack and the output destination separately from their token storage. It follows the next pop and append and covers all eight cleanup observations in the successful example and all seven on the failure path. Nested destinations keep the identity of their enclosing argument.

Run `make -j6 verify-gd35-replay` from a clean build to check that each raw vector retired during cleanup is the one retained earlier. The [finite replay contract](docs/verification/gd35/replay.md) explains which facts come from the observer. The [corrective review](docs/verification/gd35/replay-review.md) records the evidence and remaining obligations.

The [GD35 follow-up](docs/verification/gd35/outputs.md) also replays the source of each optional copy, output growth, modeled paste permissions and cleanup graphs from separate fixture certificates. Deriving the ownership and spelling assumptions for every recursive caller remains open. See the [original qualification record](docs/verification/gd35/report.md) and [historical replay instructions](docs/verification/gd35/review.md).

### Bindgen token lifetime (GD34)

Run `make -j6 verify-gd34` to replay macro expansion with scan and schedule events in one order. The live observer checks which hide node the union constructed and follows retained references before each cleanup. The standalone certificate omits pointer identity, so both checks matter.

The [qualification report](docs/verification/gd34/report.md) separates the two checked headers from the open general lifetime argument. See the [replay commands](docs/verification/gd34/review.md) and [retirement rules](docs/verification/gd34/rules.md).

### Bindgen expansion order (GD33)

The preprocessor can return a partial result when a nested macro fails. GD33 follows each token from the rescan stack to the argument cache and tracks when the caller uses or frees it. The independent replay distinguishes two copies of `widget` and checks a failed expansion that leaves `start` in the cache.

Run `make -j6 verify-gd33` with the pinned Fil-C installation. The [report](docs/verification/gd33/report.md) explains which sequence properties hold under caller assumptions and why general heap preservation remains open. [Replay the examples](docs/verification/gd33/review.md) or inspect the [remaining proof step](docs/verification/gd33/handoff.md).

### Bindgen argument publication (GD32)

A macro argument can be marked as expanded even when expansion failed. GD32 checks the paths that prevent a failed child from supplying a later cache hit in the recursive control model. A focused bindgen run follows two raw operands through token pasting, then uses the cached result twice. A second run records cleanup after partial expansion.

Run `make -j6 verify-gd32` with the pinned Fil-C installation. The [qualification report](docs/verification/gd32/report.md) separates the control proof from the live storage and spelling relationships still required for every caller. The private bindgen route remains open.

### Bindgen token pasting and memory ownership (GD31)

During a token paste, the preprocessor reads the left operand and writes the result back to the same slot. GD31 checks when that write is safe and which unread tokens must survive. Run `make -j6 verify-gd31` to replay the checks and a nested variadic example that emits declarations for `widget` and `get`.

The [qualification report](docs/verification/gd31/report.md) explains which caller facts are still missing. In particular, every recursive call must establish that both spellings and their hide lists remain valid as the symbol table changes. The [architecture audit](docs/verification/gd31/audit.md) and [rule matrix](docs/verification/gd31/rules.md) describe how the checks work.

Follow the `widget` and `get` example in the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Private-Bindgen-Heap-Logic) or the [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Private-Bindgen-Heap-Logic).

### Bindgen scanner and recursive frames (GD30)

When token pasting creates a spelling, bindgen scans a temporary buffer with the parent's symbol table. GD30 checks which results can outlive that buffer and how the parent resumes after a macro returns. Run `make verify-gd30` for the conditional checks and instrumented examples. The [qualification report](docs/verification/gd30/report.md) explains why the complete private bindgen proof and universal scope entry remain open.

### Bindgen argument expansion (GD29)

A failed expansion can leave its cache marked and still own a partial token list. GD29 checks how the list grows, when a caller may read it, and which caller releases it. Run `make -j6 verify-gd29` to replay the proof and the instrumented header tests. See the [qualification report](docs/verification/gd29/report.md) for the remaining gaps in recursive storage preservation and final use.

### Private bindgen spelling and type emission (GD28)

Preprocessing now preserves token offsets and lengths beyond 32 bits. Bindgen emits long pointer chains without a recursive call per star. Run `make -j6 verify-gd28` for the spelling, cache, scanner and consumer checks. The separate `make verify-gd28-wide` regression reads more than four GiB.

The [GD28 report](docs/verification/gd28/report.md) explains the local proof for escaping spelling bytes and the remaining obligations for nested macro expansion, parsing and teardown. The complete private route and universal interner qualification remain open.

### Private bindgen macro expansion (GD27)

Read the GD27 macro expansion walkthrough in the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Private-Bindgen-Macro-Expansion) or [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Private-Bindgen-Macro-Expansion).

A failed macro argument expansion can set the same cache flag as a successful one. [GD27](docs/verification/gd27/report.md) checks how both callers handle that result. They stop before reading a partial expansion. The [proof rules](docs/verification/gd27/rules.md) also track which parent storage a recursive call can write through its arguments.

Run `make -j6 verify-bindgen-route` for the [focused replay](docs/verification/gd27/review.md). The complete route remains open. It still needs a proof that every recursive call supplies valid storage and that every later consumer finishes before teardown. All nine local gates passed. Physical qualification and independent external assessment remain pending.

### Private bindgen lexer and storage (GD26)

Read the GD26 walkthrough in the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Private-Bindgen-Lexer) or [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Private-Bindgen-Lexer).

The [GD26 report](docs/verification/gd26/report.md) follows all six evaluation orders of the private initializer through the root lexer. It checks token growth, both interner entry paths and lexical error cleanup under [explicit source and host assumptions](docs/verification/gd26/rules.md). Raw and preprocessing token vectors and the file table now stop before a growth calculation can wrap. The parser counts repeated `long` specifiers with `size_t`.

Run `make -j6 verify-bindgen-route` for the [focused replay](docs/verification/gd26/review.md). The checked result still lists open obligations for recursive preprocessing, later writers and final use. All nine local gates passed. Physical qualification and independent external assessment remain pending.

### Private bindgen initialization (GD25)

Read the walkthrough in the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Private-Bindgen-Initialization) or [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Private-Bindgen-Initialization).

The [GD25 qualification report](docs/verification/gd25/report.md) covers the private interner from production initialization through all six orders of the first three literals and both builtin macros. A source file with too many lines now stops before the index count wraps. Arbitrary later token and macro histories, final symbol use and the full bindgen lifetime remain open.

Run `make verify-bindgen-orders` for the prefix or `make verify-bindgen-route` for the [full set of checks](docs/verification/gd25/review.md). The lifetime checker reports unresolved conditions explicitly. All nine local gates passed. Physical qualification and independent external assessment remain pending.

### Interner callers and preprocessing spelling (GD24)

Wiki walkthroughs are available on [GitHub](https://github.com/Slighting4275/MemSafeC/wiki/Interner-Caller-Composition) and [GitLab](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Interner-Caller-Composition).

Run `make -j6 verify-component-composition` to replay both entrances to the interner probe loop and follow its result through return or insertion. A separate check in the same run covers all branches of `sc_pp_text`, including the decimal fallback that calls the interner. Use `make verify-t2-caller-applicability` to inspect the 40 insertion-capable sites.

The [GD24 report](docs/verification/gd24/report.md) records two components proved under explicit contracts. Both incoming edges have proofs for represented inputs. Whether every reachable caller supplies those inputs remains open. See the [conditions](docs/verification/gd24/rules.md) and [independent replay instructions](docs/verification/gd24/review.md).

### Interner probe loop (GD23)

Run `make -j6 verify-production-component` to replay the contract for the lookup loop in `sc_intern_n`. For a live represented table with a vacancy, the loop returns the first matching ID or stops at an empty slot. The checker follows both bucket reads, entry selection, short-circuit comparisons and wraparound. Interned lengths now retain the full `size_t` value.

The [GD23 report](docs/verification/gd23/report.md) separates this component proof from the open task of establishing its contract at every call. See the [entry conditions](docs/verification/gd23/rules.md), [30 criteria](docs/verification/gd23/criteria.tsv) and [replay instructions](docs/verification/gd23/review.md).
All nine local gates passed. Both incoming caller contracts and full release qualification remain open. [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Interner-Probe-Loop) · [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Interner-Probe-Loop)

### Indexed interner storage (GD22)

Run `make -j6 verify-interner-invariant` to replay both certificates and regenerate `build/gd22/history.tsv`. The checker follows one arbitrary symbol ID through probing, rehash, entry replacement and publication. The [GD22 report](docs/verification/gd22/report.md) explains why the production theorem still requires caller, writer and lifetime proofs. See the [26 criteria](docs/verification/gd22/matrix.tsv) and [independent replay instructions](docs/verification/gd22/review.md).

### Parser storage and declaration growth (GD21)

The frontend checks for overflow before growing the interner, advancing the local tag count, resizing the declaration array and adding unit lengths. Run `make -j6 verify-gd21` to replay the typed storage, tag insertion and write checks. The [GD21 report](docs/verification/gd21/report.md) explains which caller and lifetime conditions remain open for scope entry.
All nine local gates passed on the GD21 implementation. Primitive h still has five open production obligations, and full release qualification requires matching physical evidence.

### Frontend scope entry (GD20)

GD20 checks MIR function-table allocation before publishing the table and count. Run `make verify-universal-scope-entry` to replay the conditional arena and scope checks. All nine local qualification gates passed. Universal scope-entry qualification still requires a proof that production writes preserve the shared frontend arena. [Qualification report](docs/verification/gd20/report.md)


### Nested destructor transfers (GD19)

A destructor can follow several pointers to update a field that survives cleanup. In the [nested example](verification/gd19_outer.sc), both compiler versions print `199299399`. GD18 missed the reference copy. GD19 records it, so the borrow checker can follow the reference after cleanup.

Run `make -j6 verify-filc-policy verify-gd19` with Fil-C 0.687. The [GitHub walkthrough](https://github.com/Slighting4275/MemSafeC/wiki/Nested-Destructor-Transfers) and [GitLab walkthrough](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Nested-Destructor-Transfers) explain how to check the copy directly.

All nine local gates passed on `18f023e`. The [GD19 report](docs/verification/gd19/report.md) explains why scope entry and two cleanup helper proofs still depend on caller behavior. Physical qualification and independent assessment remain open.

### Following destructor helper calls (GD18)

A destructor can call a helper that copies a reference into an object that survives cleanup. In [one example](verification/gd18_return.sc), the program printed the expected digits even when the borrow checker missed the copy. GD18 follows the returned reference into its destination and checks that the transfer is still readable after region analysis frees its temporary storage.

Run `make -j6 verify-filc-policy verify-gd18` with Fil-C 0.687. The [GitHub walkthrough](https://github.com/Slighting4275/MemSafeC/wiki/Destructor-Helper-Calls) and [GitLab walkthrough](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Destructor-Helper-Calls) explain how to inspect the intermediate result.

All nine local gates passed on `a7824e8`. The [GD18 dashboard](docs/verification/gd18/report.md) tracks the remaining proof obligations for deeper projections, aliases and complete cleanup coverage.

### How the borrow checker follows destructor writes (GD17)

A destructor can copy a reference into an object that outlives it. If the copy is conditional, the borrow checker must keep track of both the old reference and the possible new one. GD17 checks that these transfers stay within the function’s storage and preserve the first recorded reason a borrow became invalid.

Run `make -j6 verify-filc-policy verify-gd17` with Fil-C 0.687. Follow a two-step copy in the [GitHub walkthrough](https://github.com/Slighting4275/MemSafeC/wiki/Destructor-Transfer-Checks) or [GitLab walkthrough](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Destructor-Transfer-Checks).

All nine local gates passed on `b254bea`. The [GD17 dashboard](docs/verification/gd17/report.md) explains which cleanup effects the compiler still needs to prove it captures before it can establish general release authority.

### Keeping references across repeated arena allocations (GD16)

A loop can allocate three objects at the same line and still read the first one afterward. In the [GD16 example](verification/gd16.sc), that read must return `7`. MemSafeC now carries the previous object’s reference information into the group of older objects before tracking the newest one. Updating the newest object can then leave the older references intact.

Run `make -j6 verify-filc-policy verify-gd16` with Fil-C 0.687. The [GitHub walkthrough](https://github.com/Slighting4275/MemSafeC/wiki/Repeated-Arena-Allocations) and [GitLab walkthrough](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Repeated-Arena-Allocations) explain why the program could return the right answer even when the analysis lost a reference.

All nine local gates passed on `773f444` with zero omissions. **MSC-024 remains partial.** The proof covers repeated allocations at a modeled site. General release authority across calls and cleanup is still open. [Proof scope and results](docs/verification/gd16/report.md)

### When can cleanup discard a reference? (GD15)

Two live references can share one entry in the compiler’s analysis. If an assignment replaces only one of them, the other may still need the old storage. GD15 checks how a weak update keeps that possibility visible and how a later read affects cleanup. It also checks that reusing a descriptor number cannot revive a closed stream in the generated-C runtime model.

From the repository root with Fil-C 0.687 installed, run `make -j6 verify-filc-policy verify-gd15`. The [GitHub walkthrough](https://github.com/Slighting4275/MemSafeC/wiki/Storage-and-Stream-Proofs) and [GitLab walkthrough](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Storage-and-Stream-Proofs) explain how to replay the proof certificate.

All nine local gates passed on `8c61e71` with zero omissions. **MSC-024 remains partial.** Proving that every surviving reference and cleanup read reaches the analysis is still open. See the [GD15 dashboard](docs/verification/gd15/report.md) for the remaining runtime and platform requirements.

### Cleanup after replacing an owned field (GD14)

When an assignment replaces an owned field such as `dest->watch`, the compiler checks whether the old value needs cleanup before the write. It saves the old references, stores the replacement, then accounts for the old destructor’s reads and writes. This order matters when the destructor updates another object that the program reads next. [Example program](verification/gd14.sc)

Run `make -j6 verify-filc-policy verify-gd14` with Fil-C 0.687. The example prints `199299399`. Each group of three digits shows the old value, the result of the destructor’s update, and the replacement’s value at scope exit. [GitHub walkthrough](https://github.com/Slighting4275/MemSafeC/wiki/Projected-Overwrite-Cleanup) · [GitLab walkthrough](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Projected-Overwrite-Cleanup)

All nine local gates passed on `24d21b4` with zero omissions. MSC-024 remains partial. General release and failure proofs, four physical target runs and independent assessment remain open. [Verification report](docs/verification/gd14/report.md)

### Short writes and cleanup before release (GD13)

Generated C now opens output streams without buffering so a short write can report how many bytes it wrote. A Linux probe requests seven bytes under a three-byte file limit. Both backends return `3` and leave `ABC`. If configuring the stream fails, the runtime closes it before returning an error and leaves the descriptor slot empty. Opening the file may already have created or truncated it.

The GD13 arena replay follows the actual `Watch` destructor in native LIR and checks its inlined loads after optimization. Run `make -j6 verify-filc-policy verify-gd13` with Fil-C 0.687 to check the stream results, projected ranges and cleanup paths. All nine local gates passed on implementation `81eda1e`. General release authority, remaining runtime contracts, physical qualification and independent review are still open. [GD13 scope and replay](docs/GD13_RELEASE.md) · [Validation report](docs/verification/gd13/report.md)

Follow the short-write probe and cleanup sequence in the wiki. [GitHub](https://github.com/Slighting4275/MemSafeC/wiki/Partial-Writes-and-Cleanup) · [GitLab](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Partial-Writes-and-Cleanup)

### References across arena reset and free (GD12)

In the GD12 cleanup loop, a deferred read and a destructor use an arena-backed reference before reset. The program then replaces that reference with one to a local outside the arena, so the post-reset read is valid. Reading a reference into retired arena storage triggers `SC0406`. [Cleanup loop](verification/gd12.sc)

Run `make -j6 verify-filc-policy verify-gd12` with Fil-C 0.687. Independent replay matched all 512 reset and free decisions. The GD12 stream probe showed why a failed write can leave visible bytes. Under a three-byte Linux file limit, native code returned 3 and generated C reported a flush failure. Both left `ABC` in the file. GD13 corrected that discrepancy. [GD12 verification scope and replay](docs/GD12_AUTHORITY.md)

Implementation `d0323a4` passed all nine local gates with zero omissions. MSC-024 remains partial pending broader runtime and caller verification, physical target runs, and independent review. [Validation report](docs/verification/gd12/report.md)

Follow the example on the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Arena-Release-Authority) or the [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Arena-Release-Authority).

### References copied during destruction (GD10)

In the [guarded copy](verification/gd10_case.sc), either cell can retain its original reference or acquire its sibling's reference during cleanup. The borrow checker now derives both possible origins and reports `SC0401` if a conflicting write occurs before the subsequent read. Both execution backends print `35753537`.

The GD9 solver recorded only origin masks 1 and 4 for the two surviving references. GD10 derives the required masks 3 and 12, preserving the sibling fields' origins. In the [loop regression](verification/gd10_loop.sc), cleanup can also install a reference that survives an arena release. Both backends print `337` for the tested loop lengths.

Run `make -j6 verify-gd10 verify-filc-policy` for the guarded copy, loop-carried references, allocation failure probes and independent certificate replay. Implementation `25a7274` passed all nine local qualification gates with zero omissions, and 2,928 historical code-generation comparisons matched GD9.

The standalone 330-byte certificate rejected 661 malformed inputs. Runtime probes exercise header and backing allocation failure, alignment, overflow and successful zero-initialized arena claims. [Verification results](docs/verification/gd10/results.json)

Skipping unchanged predecessor joins reduced the 1,024-holder benchmark from 5,803.860 to 5,506.514 ms on CPU 3 and from 8,478.314 to 8,098.785 ms on CPU 7 in the paired confirmation measurements. MSC-024 remains partial. General destructor effects, runtime service correspondence, physical qualification and external review retain open requirements. [Mathematical scope and replay](docs/GD10_REFERENCE.md) · [Validation and measurements](docs/verification/gd10/report.md)

Read the walkthrough on the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Destructor-Reference-Substitution) or [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Destructor-Reference-Substitution).

### How GD9 tracks destructor reads and writes

In the GD9 example, a guard decides whether cleanup copies an integer between two cells reached through nested reference fields. The independent checker derives both holder identities from the source and compares them with the production borrowing observations. [Example](verification/gd9.sc) · [Verification and replay](docs/GD9_STORAGE.md)

The borrow checker skips transfers whose inputs and loan ancestry are unchanged and rules out impossible conflicts by loan root. At 128 projected holders, median CPU time fell from 2,268 to 108 ms on CPU 3 and from 2,249 to 127 ms on CPU 7 over nine alternating GD8/GD9 pairs. [CPU 3 measurements](docs/verification/gd9/scale3.tsv) · [CPU 7 measurements](docs/verification/gd9/scale7.tsv)

Implementation `756decb` passed all nine local gates. A separate case exposed missing origin propagation when a destructor copies a sibling reference into surviving storage. GD10 corrects that recorded discrepancy in the guarded copy. Run `make -j6 verify-gd9 verify-gd9-solver verify-filc-policy` to replay the GD9 checks. [Historical scope and open requirements](docs/GD9_STORAGE.md)

### Why a deferred read keeps a borrow live

In the [GD8 example](verification/gd8_defer.sc), the compiler reports `SC0401` even though the print appears before the write.

```c
const int *q = &*p;
defer { sc_print_i64(*q); }
*p = 9;
```

The print runs at scope exit, after the write has invalidated `q`. If the print should see the old value, put the declaration of `q` and the `defer` in an inner block that ends before the write. A [destructor](verification/gd8_conflict.sc) can also keep a borrow live.

Run `make -j6 verify-gd8` with Fil-C 0.687 to check both diagnostics and the [accepted loop](verification/gd8.sc). The [replay guide](docs/ALIAS_SENSITIVE_DEMAND.md) explains when a write can replace an old reference and when the compiler must keep both possibilities.

In the [128-holder loop benchmark](docs/verification/d307b29.md#performance), median checking time fell from 116.52 to 1.61 seconds on CPU 3 and from 118.38 to 1.70 seconds on CPU 7. Peak process memory increased. All nine local gates passed. MSC-024 remains partial.

### When can a parent write again?

The [GD7 loop](verification/gd7.sc) saves the latest reference in `h.older` and creates a new one in `h.latest`. Both point to the same field. After two iterations, both references came from the same line of code.

```c
int a = *h.older;
int b = *h.latest;
*p = a;
```

The write is allowed after both reads. In the [conflicting example](verification/gd7_conflict.sc), a write through `p` comes before the last read through `h.latest`. The compiler reports `SC0401` at that read.

Run `make -j6 verify-gd7` with Fil-C 0.687 to check both cases. The [replay guide](docs/LOAN_MULTIPLICITY.md) explains how the checker finds future uses and compares them with the compiler’s borrowing decisions. [All nine local gates passed](docs/verification/cfbea8e.md). MSC-024 remains partial.

### Ownership across loop iterations

In the [GD6 example](verification/gd6.sc), a child reference to `r.cell.n` stays live across an arena reset because the field belongs to the outer record. The scratch pointer `q` expires at reset. After the last read through the child, the parent can write again.

Run `make -j6 verify-gd6 verify-evidence-preservation` with Fil-C 0.687. Both backends print `912891285512895` and exit with status `3`, the final field value. The [replay rules](docs/GENERALIZED_OWNERSHIP.md) explain how the checker covers repeated iterations of this loop.

[All nine local gates passed](docs/verification/30021c9.md) with zero omissions. MSC-024 remains partial. Same-source physical runs on four targets and independent external review are still pending.

### Assignment order

When an assignment uses a compound literal to compute an index, calls in the initializer run before the right-hand side. In the [regression](verification/gd3_order.sc), `mark(1,0)` computes index 0, `mark(2,3)` supplies the value 3, and the final read prints 3. Both backends now print **123** instead of **213**.

A call inside a bit-cast index now runs before the right-hand side. The [GD2 regression](verification/gd2_order.sc) prints `123` on both backends.

For an assignment such as `a[index()] = value()`, both backends now call `index()` before `value()`. The [validation report](docs/verification/32d71fd.md) covers the fix and the limits of the source-to-MIR checks.
The [general derivation update](docs/verification/0b9c208.md) extends this ordering to calls inside arithmetic and conditional indices and field projections. Both backends print `123456789` for the [extended example](verification/general_order.sc).


### Deferred reads and cleanup

A deferred expression keeps the declaration visible when you register it and reads its current value at scope exit. In the [constant-return example](verification/deferred_return.sc), the inner `x` is unused. Both backends now build the program and print **3** with strict warnings enabled. The compiler still runs initializers and cleanup for the inner declaration.

[Implementation 1e39f51](docs/verification/1e39f51.md) passed all nine local gates with zero omissions. All 269 historical decisions matched. Full release qualification still requires physical target evidence for the same revision.

### Runtime release checks

[MSC-024 status and replay](docs/GD11_RUNTIME.md) tracks which runtime obligations remain open. GD11 tests nested arena release and reset, including a failed release after earlier chunks have already been freed. Run `make verify-gd11` for the local checks and `make verify-lowered-callers` for AArch64 under QEMU. Physical target qualification remains incomplete.

### Frontend verification

In the [GD5 loop](verification/gd5.sc), one branch moves a pair and sometimes installs a new pair in the same slot. [GD5 replay](docs/DYNAMIC_OWNERSHIP.md) checks which version needs cleanup on continue, break, return and ordinary completion. Run `make -j6 verify-gd5` to check the source rule, safety MIR, both native LIR phases and generated C observations. The symbolic result applies to this loop under the documented assumptions. [All nine local gates passed](docs/verification/a417dff.md). Physical target evidence and external review remain open.

In the [GD4 example](verification/gd4.sc), `climb(1, 4)` evaluates `x < y` four times. The first three evaluations enter the body. The fourth exits and returns `17`. Safety MIR keeps the reads and branch destinations but drops the comparison operator. A [condition witness](docs/CONDITION_WITNESSES.md) ties each visit to its operands, initialization state and destination.

The checker verifies the loop for arbitrary unsigned 64-bit inputs, including zero iterations, before and after native optimization. It also checks the generated C23 loop. The recursive and short-circuit examples cover selected executions. General loops carrying loans or conditional moves remain open.

[Implementation adac849](docs/verification/adac849.md) passed all nine local gates with zero omissions. Physical qualification and independent external review remain open. [Validation report](docs/verification/adac849.json)

[GD3](docs/CROSS_PROJECTION.md) checks six comparisons on pairs of `int64_t` or `uint64_t` arguments. For the [12 comparison functions](verification/gd3.sc), five order classes cover every input pair. The checker follows both original and optimized native LIR and checks the generated C condition. Safety MIR records reads and labeled edges, so interpreting those edges still depends on the checked AST.

[Implementation 3a43d8e](docs/verification/3a43d8e.md) passed all nine local gates with zero omissions. All 269 borrowing decisions and 2,928 code-generation comparisons matched GD2. Physical qualification for the same revision and independent external review remain open. [Machine-readable results](docs/verification/gd3-results.json)

[GD2](docs/INDEPENDENT_SEMANTICS.md) reads source bytes independently and checks scalar bindings, ordered operands, branch paths and deferred cleanup against production safety MIR. See the [measured scope and remaining qualification work](docs/verification/308bd26.md).

[GD1](docs/GENERAL_DERIVATION.md) checks active scalar locals against both production move analyses at branch joins and loop back edges. [Implementation 0b9c208](docs/verification/0b9c208.md) passed all nine local gates. Physical target qualification remains open.

The checker verifies how selected expression, statement and cleanup steps fit together across any finite number of steps. The result depends on each primitive operation preserving the required safety observations. [Open assumptions](docs/verification/simulation-assumptions.tsv)

| What to check | Command | Details |
|---|---|---|
| Check ownership across a loop back edge and replay the pinned certificate | `make verify-gd5` | [State and proof rules](docs/DYNAMIC_OWNERSHIP.md) |
| Replay branch witnesses and check 384 typed comparisons, loop induction and cleanup guards | `make verify-gd4` | [Scope and offline replay](docs/CONDITION_WITNESSES.md#run-the-standalone-checker) |
| Check comparison continuations and ownership joins | `make verify-gd3` | [Independent replay](docs/CROSS_PROJECTION.md) |
| Replay independent scalar derivations | `make verify-gd2` | [Certificate format](docs/INDEPENDENT_SEMANTICS.md) |
| Check active locals and cleanup stacks | `make verify-general-derivation` | [Scope and assumptions](docs/GENERAL_DERIVATION.md) |
| Replay primitive rules and source-to-MIR witnesses | `make verify-primitive-refinement` | [Primitive refinement](docs/PRIMITIVE_REFINEMENT.md) |
| Replay the induction certificate | `make verify-frontend-certificates` | [Rules and scope](docs/FRONTEND_SIMULATION.md) |
| Compare source execution, safety MIR and both backends | `make verify-frontend-simulation` | [Measured results](docs/verification/1e39f51.md) |
| Loops, jumps, switch fallthrough and cleanup | `make verify-statement-semantics` | [Statement semantics](docs/STATEMENT_SEMANTICS.md) |
| Nested slices, scalar calls and replacement order | `make verify-expression-semantics` | [Expression semantics](docs/EXPRESSION_SEMANTICS.md) |
| Compound assignments and index updates | `make verify-frontend-preservation` | [Frontend checks](docs/verification/9ce402e.md) |

### Recursive borrow analysis

When several arguments can refer to the same storage, a write through one can affect a read through another. MemSafeC now identifies those relationships once per call snapshot and reuses them as it checks each possible reference origin.

On the **16-leaf recursive benchmark**, median analysis time fell from **102.646 ms to 4.549 ms** (22.56× faster). The separate benchmark of 50,000 function analyses took 0.46% longer. All 189 historical borrowing cases produced identical decisions and diagnostics.

The [original report](docs/verification/8bfda55.md) covers the optimization. The [primitive refinement run](docs/verification/primitive-scaling.tsv) measured 4.706 ms on the parent and 4.663 ms on the primitive refinement update.

| Task | Command | Evidence |
|---|---|---|
| Compare the original and optimized analyses | `make verify-summary-equivalence` | [Equivalence argument and limits](docs/VERIFIED_SCALING.md) |
| Measure the current compiler | `make benchmark-summary-scaling` | [Paired timings and memory use](docs/verification/scaling-performance.md) |

<details>
<summary>Earlier verification milestones and checks</summary>

See [surviving storage](docs/SURVIVING_EFFECTS.md) for destructor mutations and when a returned reference can shed an earlier origin. Run `make verify-surviving-effects`. [Validation and remaining limits](docs/verification/833a041.md).

See [destructor effects](docs/DESTRUCTOR_EFFECTS.md) for how implicit cleanup keeps borrows live. Run `make verify-destructor-effects` for the dedicated check and see the [qualification report](docs/verification/92aab3d.md) for its limits.

`make safety-validation` runs the Fil-C-only validation plan. `make verify-validator-acceptance` checks the acceptance-relevant behavior of all 23 project functions on the direct guarded LIR path, using the same preprocessed C23 source Fil-C compiles. The parser, evaluator and decision source rules compose with the universal Word64 model theorem. Production IR export, machine-code decoding and whole compiler translation boundaries retain separate obligations. [Source acceptance proof](docs/VALIDATOR_ACCEPTANCE.md) · [Verification dashboard](docs/VERIFICATION_STATUS.md) · [Contributing](CONTRIBUTING.md)

Both backends preserve the supported packed integer layout. The byte-plus-64-bit pair occupies 9 bytes with alignment 1 and a 9-byte array stride. The frontend rejects unsupported packed fields and borrows that would require stronger alignment. [Packed layout contract](docs/PACKED_LAYOUT.md)

The native alignment probe decodes generated stack frames and observes actual local, ABI argument, return and arena addresses. The Fil-C proof checker separately checks the alignment arithmetic model. [Evidence and remaining qualification requirements](docs/NATIVE_ALIGNMENT.md)

The native ABI probe decodes spills and reloads, checks selected aggregate carriers, and exercises failed arena release. The source checker uses the actual preprocessed release input for both storage-planning helpers. [Production correspondence and OS contracts](docs/NATIVE_ABI_CORRESPONDENCE.md)

The arena lifecycle checks cover ownership transitions, interval arithmetic and selected production C23 and LIR source. An independent register allocation validator checks production liveness, live storage, coalescing and call preservation for three scalar x86-64 subjects. One also has linked-machine evidence. [Arena and register allocation correspondence](docs/ARENA_REGALLOC_CORRESPONDENCE.md)

The native arena refinement checks nine dedicated arena helpers, an abstract conditional lifecycle induction, and the linked Linux x86-64 arena fixture. The independent decoder checks selected map and release guards over all Word64 results and separately replays successful and failing concrete service traces. [MSC-024 qualification](docs/NATIVE_ARENA_REFINEMENT.md)

The compositional MSC-024 checker validates actual arena LIR through seven observed optimizer instances, including independently checked private-slot promotion and loop-test rotation. It composes the conditional lifecycle rules with construction and optimization evidence, and checks scoped frontend epoch transfers. Native instruction selection, complete executable refinement and physical qualification remain open. [Semantic preservation and replay](docs/ARENA_COMPOSITION.md)

The frontend cleanup checker adds conditional ordered plan selection, ownership and initialization dataflow, drop guard and arena destruction correspondence. It checks 26 production source bodies and eight additional dispatch sites under the documented premises, with eleven rejected source mutations. [Frontend lifetime and cleanup proof scope](docs/FRONTEND_CLEANUP.md)

The ownership-dataflow increment checks conditional runtime flag correspondence, the complete original 7/7 exit and 12/12 move-analysis source inventories, and scoped temporary and borrow projection. Eight additional independent destructor traces matched across four local backend configurations. [Drop-flag proof scope](docs/FRONTEND_DROP_FLAGS.md)

[Interprocedural borrowing](docs/INTERPROCEDURAL.md) covers shared argument storage, simultaneous reference results and recursive effects. Run `make verify-interprocedural` for the focused checks. [Validation and remaining contracts](docs/verification/e374243.md).

[Canonical roots and borrowing](docs/CANONICAL_ROOTS.md) covers imported reference leaves, overlapping indirect loads and sibling conflicts through copied parents. Run `make verify-canonical-roots`. The [validation record](docs/verification/3350c99.md) separates local checks from pending physical qualification.

[Shared storage at 8b7656d](docs/verification/8b7656d.md) covers aggregate-held references, indirect stores and slice uses. Run `make verify-origin-completeness` for the [conditional proof and regressions](docs/ORIGIN_COMPLETENESS.md). MSC-024 remains partial.

[Storage correspondence at e804788](docs/verification/e804788.md) covers projected member reads, conditional storage simulation and independent path observations. Run `make verify-alias-correspondence` for the focused checks. MSC-024 remains partial.

Clean implementation `ace8984` makes all 25 MIR borrow cases explicit and adds [conditional block and caller refinement](docs/BLOCK_TRANSFER.md). All nine local gates passed without omissions. [Validation and remaining dependencies](docs/verification/ace8984.md)

Clean implementation `ebe86f1` extends [production borrow refinement](docs/BORROW_REFINEMENT.md) and corrects stale diagnostic provenance. All nine local gates passed. [Measured results and remaining qualification requirements](docs/verification/ebe86f1.md)

Clean implementation `adf8580` adds derived loan ancestry, returned origin tracking and [conditional borrow-state refinements](docs/LOAN_AUTHORITY.md). All nine local gates passed without omissions. [Validation and open requirements](docs/verification/adf8580.md) include host binary differences and missing physical evidence.

Clean implementation `847db35` passed all nine local gates without omissions. It adds a backward lifetime demand check, multiword borrow-state checks and symbolic Word64 validation for the control and destructor fixtures. MSC-024 remains partial. [Measured report](docs/verification/847db35.md) · [Proof scope](docs/SEMANTIC_PRESERVATION.md) · [Compiler independence assessment](docs/SELF_HOSTING_ASSESSMENT.md)

Clean implementation `8927295` passed all nine local gates with zero omissions. New production tests cover 256 recursive region graphs, 512 return relations, 2,048 indirect loads, 8,192 shared call-effect cases and 4,096 concrete lifetime CFGs. The checked AST, safety MIR and original and optimized LIR agree on the admitted 32-input control subject. A restricted destructor-body write matches its scalar effect model. All baseline verification denominators were preserved, and source and supplemental executable reproduction passed. General host-tool reproducibility remains open. Full qualification still requires general mathematical correspondence, independent review and same-commit physical execution on the remaining targets. [Qualification record](docs/verification/8927295.md) · [Lifetime and control specification](docs/GENERAL_LIFETIMES.md) · [Previous deterministic evidence](docs/verification/2d7a0b3.md)

</details>

## Repositories and releases

- **GitHub** [Repository](https://github.com/Slighting4275/MemSafeC) · [Wiki](https://github.com/Slighting4275/MemSafeC/wiki)
- **GitLab** [Repository](https://gitlab.com/Slighting4275/MemSafeC) · [Wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/home)
- **Specification:** [docs/SPEC.md](docs/SPEC.md) | **Diagnostics:** [docs/DIAGNOSTICS.md](docs/DIAGNOSTICS.md) | **Changelog:** [CHANGELOG.md](CHANGELOG.md)

**v20.0.2** provides a source archive that builds a compiler reporting `20.0.2` through `--version`, `-V`, and `--help`. [GitHub release](https://github.com/Slighting4275/MemSafeC/releases/tag/v20.0.2) · [GitLab release](https://gitlab.com/Slighting4275/MemSafeC/-/releases/v20.0.2)

**v20.0.1** fixes cleanup when an owned field moves out of a temporary struct. Both backends drop the remaining fields once at the end of the full expression. [Changelog](CHANGELOG.md)

**v20.0.0** requires checked source. Code that used `__unsafe` or linked unchecked objects with `--link-obj` can migrate to checked source files and lexical arenas. Interactive builds offer verified edits for supported safety errors. The freeze on new built-ins and intrinsics continues. [Migration guide and runnable example](docs/MIGRATE-v20.0.0.md) · [GitHub release](https://github.com/Slighting4275/MemSafeC/releases/tag/v20.0.0) · [GitLab release](https://gitlab.com/Slighting4275/MemSafeC/-/releases/v20.0.0)

The safety tests cover control flow and arena lifetimes across source files. They compare Fil-C, optimized native, and a scalar native build that retains bounds checks at each access. [Testing and replay](#building--testing)

Both backends use shared decisions for guarded byte-slice calls, checked subscripts, brace-initializer destinations, and drop actions. C arithmetic uses one conversion rule for nominal and machine types. A conditional with two `float` arms stays binary32, and native mixed integer–`float` expressions round integer operands to binary32 when the common type is `float`. [v20.0.0 changes](CHANGELOG.md)

`_Generic` selects an expression at compile time and can supply a `case` label when the selected expression is an integer constant. Both backends support target-specific alignment queries and checked fixed array bounds such as `2 * alignof(uint64_t)`. Standalone `struct` and `union` declarations introduce incomplete tags that can be used through borrowed pointers. Function-like macros support variadic arguments, `__VA_OPT__`, stringification, and token pasting. They also expand in `#if`, `#elif`, and `#include`. [C23 coverage](docs/SPEC.md#q2--dialect-surface--safec23h)

[`sc_pack`](tools/sc_pack/) compresses and decompresses independent 16 KiB blocks using a byte-oriented LZ77-style codec and IEEE CRC32. The CLI streams binary stdout and reports deterministic metrics on stderr. `make bench-sc-pack` compares native SSE2, AVX2, and QEMU AArch64 against an independent Plain C `-O3` implementation. The verification matrix covers stored and compressed blocks, nine overlap distances, malformed frames, and deliberate bounds traps across six backends. [CLI and frame format](tools/sc_pack/README.md)

---

## Core Safety Guarantees

- **Ownership & Deterministic Destruction:** `T *_Owned` destructive moves, `_Take(place)`, `[[sc::drop(fn)]]`, `[[sc::drop_ptr(fn)]]`, LIFO `defer`, and automatic scope-exit drop glue (`SC0301`–`SC0305`).
- **Rule-Based Forward Polonius Borrow Checker:** Aliasing XOR Mutability (AXM) with full Non-Lexical Lifetimes (NLL), field-level path splitting (`&pt.x` disjoint from `&pt.y`), implicit reborrowing, strict left-to-right call argument evaluation, two-phase borrows, dangling-return rejection, and explicit lifetime return verification (`SC0401`–`SC0404`).
- **Lexical Arena Regions & Interior Mutability:** Scoped `arena A { ... }` with `arena_alloc(A, T)` provides bulk cleanup at scope exit and compile-time escape checking (`SC0403`). `[[sc::cell]]` interior mutability prevents codegen from emitting `restrict` or `noalias`.
- **Spatial & Arithmetic Safety:** First-class slices (`T[_Slice]`, `const T[_Slice]`, `s[lo..hi]`), symmetric `[[sc::counted_by(n)]]`/`[[sc::sized_by(n)]]` locks (`SC0503`), VRP interval/symbolic bounds-check elimination (`SC0601`), C23 integer semantics identical in every backend (promotions, usual arithmetic conversions, literal typing; signed overflow wraps, or traps everywhere under `--trap-overflow`), traps on division by zero, `MIN / -1` and out-of-range shift counts, and target-aware scalar `sc_bit_cast` (`SC0209`).
- **Nullability & C-ABI Tagged Unions:** Non-null pointers by default with flow-sensitive `_Nullable` narrowing (`SC0501`), plus C-ABI transparent `[[sc::tagged_by(tag)]]` and `[[sc::when(ENUM_VAL)]]` tagged unions verified across `switch`/`if` branches (`SC0502`, `SC0504`).
- **Concurrency Safety:** Structural `Send`/`Sync` checking (`SC0702` rejects non-`Sync` `const` globals such as `[[sc::cell]]`), and `[[sc::guarded_by(mtx)]]` / `[[sc::requires_lock(mtx)]]` (`SC0703`).
- **Checked source only.** The compiler rejects `__unsafe`, unchecked foreign calls, and the `--link-obj` option. Build all source modules together so MemSafeC can check their calls and ownership. FFI annotations from `safec23 bindgen` document the interface.
- **Audited built-ins.** Buffer operations such as `sc_memcpy` and `sc_write_stdout` require a proven byte extent. For `sc_memcpy`, `sc_memset`, `sc_memcmp`, `sc_write_stdout`, and `sc_read_fd`, both backends also check the remaining extent of each byte-slice argument passed as `&view[i]`. String operations require NUL-terminated string provenance. Use `arena_alloc` in an `arena` block for checked dynamic allocation.

---

## Dual Backends & Native Cross-Compilation

1. **Backend A: Optimizing C23 Emitter (`--backend=cc` / `--backend=filcc` / `emit-c` / `verify-filc`):**
   Emits C23 for GCC and Fil-C, using statement expressions and compiler intrinsics where needed. It adds `restrict` to exclusive mutable borrows of types without interior mutability, elides proven bounds checks, and generates deterministic drop glue.
2. **Backend B: Native From-Scratch Cross-Compiler (`--backend=native`):**
   Compact SSA LIR with constant folding, constant-branch folding, CFG unreachable-block pruning, algebraic peepholes, shift-scaled power-of-two indexing, copy propagation, DCE, loop-weighted register allocation with CFG liveness and copy coalescing (`x86_64` uses `rbx`, `r12`–`r15`, plus `r8`–`r11` in eligible leaf functions, and AArch64 uses `x19`–`x28` plus `x12`–`x15` for values that do not live across calls), safe function pointers & indirect calls (`call r11` / `blr x11`), ABI stack-passed function arguments (>6 x86-64 / >4 Win64 / >8 AArch64), first-class `T[_Slice]` (locals, sub-slices, parameters, 2-register return values, and re-assignment), multi-byte `struct` copy/assignment, C23 bitfields with target-exact SysV, AAPCS64 and MSVC layout (M5b), full C-ABI by-value `struct` parameters/returns of any size (SysV AMD64 eightbyte classification, Win64, AAPCS64 HFA; M5a), C-ABI tagged-union overlay layout, C23 `{}` zero-initialization, `mmap`-backed lexical `arena A` + `arena_alloc(A, T)`, `sizeof`, IEEE-754 double floating-point (SSE2 & ARMv8-A FP/SIMD, including `sc_sqrt`/`sc_fabs`), unsigned arithmetic & zero-extending loads, `<stdckdint.h>` (`ckd_add`/`ckd_sub`/`ckd_mul`), hardware bit intrinsics (`sc_clz64`/`sc_ctz64`/`sc_popcount64`/`sc_bswap64`/`sc_rotl64`/`sc_rotr64`), branchless `sc_min_i64`/`sc_max_i64`/`sc_clamp_i64`/`sc_abs_i64` (`cmov` / `csel`), `sc_fnv1a64` hashing, `--trap-overflow`, `do-while`, ternary `?:`, short-circuit `&&`/`||`, LIFO `defer`, `goto`/`label`, `enum` / `constexpr` globals, `.data` globals and `static` locals, `.rodata` string literals, built-in `sc_print` / `sc_print_i64` / `sc_print_u64` / `sc_print_hex64` / `sc_print_f64` / `sc_strlen` / `sc_str_eq` / `sc_parse_i64` / `sc_memcpy` / `sc_memset` / `sc_memcmp` / `sc_write_stdout` / `sc_write_stderr` / `sc_read_stdin` / `sc_open_read` / `sc_open_write` / `sc_read_fd` / `sc_write_fd` / `sc_close_fd` / `sc_rename` / `sc_unlink` / `sc_clock_ns` / `sc_getpid` / `sc_getrandom` / `sc_sleep_ms` / `sc_exit`, direct machine-code encoders (`x86_64`, `aarch64`), and three built-in cross-linkers:
   - **`x86_64-linux-gnu` / `aarch64-linux-gnu`:** ELF64 executable linker (`.text` + `.rodata` + W^X RW `.data` globals, read-only `.eh_frame` unwind tables, optional DWARF 5, `--static-syscall` Linux CRT with `main(argc, argv)` and direct Linux syscalls)
   - **`x86_64-windows-msvc`:** PE32+ `.exe` linker with `.idata` (`kernel32.dll` + `ucrtbase.dll`), `.rdata` string literals, `.data` globals, `.pdata`/`.xdata` unwind info, and inline 4 KB `__chkstk` stack probes
   - **`aarch64-macos` / `x86_64-macos`:** Mach-O 64-bit PIE linker (`__TEXT,__text` + `__TEXT,__cstring` + `__DATA,__data`) with `LC_DYLD_CHAINED_FIXUPS`, `LC_DYLD_EXPORTS_TRIE`, and a built-in FIPS 180-4 SHA-256 ad-hoc `LC_CODE_SIGNATURE` signer

v11.0.0 completed M11 with native Linux unwind tables and opt-in DWARF 4. Source locations survive nested inlining, SIMD bodies, scalar tails, and traps. GDB can show inline and ordinary frames and inspect typed parameters, locals, and slices. The freeze on new built-ins and intrinsics stayed active throughout M11. [M11 specification](docs/SPEC.md#49-m11--native-dwarf--g-debuginfo--eh_frame-unwind)

M10 introduced cost-bounded small-function inlining, SIMD for VRP-proven unit-stride elementwise operations and widening dot products, and opt-in AVX2. Multi-slice writes use byte-range guards when read and write slices may overlap. Bounds and overflow traps keep their scalar behavior. [M10 specification](docs/SPEC.md#48-m10--general-purpose-native-optimization-inlining-multi-slice-simd--feature-gated-avx2)

---

## M12 lifetime and escape checks

`safec23 check` tracks backing storage through sub-slices, nested struct fields, and calls across supplied source files. Stack-backed returns report `SC0402`, lexical arena escapes report `SC0403`, and stores into longer-lived storage report `SC0405`. A struct can contain references with different lifetimes, and you can extract a longer-lived field on its own.

Inside an arena block, `arena reset A;` invalidates existing references and keeps `A` open for fresh allocations. `arena free A;` also closes the binding until the next time execution enters its arena block. Using a stale reference reports `SC0406`. Allocating, resetting, or freeing an already closed binding reports `SC0407`. The built-in freeze stayed active throughout M12. [M12 specification](docs/SPEC.md#410-m12--compile-time-lifetime--escape-hardening)

`make test` passed through M12c at the M12d checkpoint, including 135/135 `sc_inspect` runs in each of the baseline and `-g` matrices. [M12d verification and benchmarks](CHANGELOG.md#m12d-verification)

---

## M13 floating-point SIMD

Native builds auto-vectorize elementwise `+`, `-`, `*`, and `/` over one or more `float` or `double` slices when the loop has unit stride and proven bounds. SSE2 and NEON use 128-bit vectors. `--cpu-features=avx2` enables 256-bit vectors on x86-64 with verified `vzeroupper` transitions. M10b's full byte-range guard sends overlap or address wrap through the original scalar loop. Scalar and packed `float` both round to binary32. At the M13a checkpoint, 33 inspected bodies had zero inner-loop spills, reloads, or bounds-trap branches and 11/11 Linux/macOS NEON pairs matched byte-for-byte.

Sums and dot products keep scalar source order by default. Native `build --fp-reassociate` enables deterministic lane-order SIMD sums and dot products on SSE2, AVX2, and NEON. Extra accumulator lanes start with `-0.0`. Dot products use separate rounded multiplies and adds, without FMA contraction. Invalid or duplicate flag uses report `SC0014`. [M13 specification](docs/SPEC.md#411-m13--floating-point-floatdouble-simd-auto-vectorization)

One Fil-C-compiled C23 runner in `make test` covers lengths 0–33 across eight element offsets, with `-0.0`, `±Inf`, quiet and signaling NaNs, subnormals, and cancellation. Each of six configurations passed 3,264 bit-exact elementwise and 8,840 strict sum/dot comparisons, along with 32 overlap cases, two adjacent-range controls, and bounds-trap checks. SSE2, AVX2, and NEON each passed another 8,840 opt-in comparisons. The runner passed 66 range-guard probes overall and verified exact DWARF spans and `-g` byte-identity on all three ISAs.

At M13d (`2bcd440`), full `make -j4 test` passed through M13c, including 135/135 `sc_inspect` runs each with and without `-g`. All 18 integer image pairs matched v12.0.0 in `.text` and `.eh_frame`. The seed-0 Fil-C run completed 10,020 mutations plus 20 corpus seeds per target, and replay resolved all 321 external-dependency cases. [M13d verification](CHANGELOG.md#m13d-verification) · [M13 paired FP benchmarks](CHANGELOG.md#m13d-paired-fp-benchmarks)

## Streaming WAV tool

[`sc_wav`](tools/sc_wav/) is a portable Safe C23 CLI for Linux x86-64, Linux AArch64, and Win64. Its three translation units (`main.sc`, `riff.sc`, and `dsp.sc`) stream mono or stereo PCM16 in 1,024-frame blocks. The tool uses M12 arenas and cross-TU slice returns, M10a helper inlining, M13 binary32 gain SIMD, and M9/M10 widening integer SIMD for per-channel sum of squares. [Build and usage guide](tools/sc_wav/README.md)

`make test` checks WAV SHA-256, stderr, stdout, and exit status in 174/174 parity executions across Backend A with `-O3 -Wall -Wextra -Werror`, native SSE2 and AVX2, QEMU AArch64, Wine Win64, and `--verify-filc`. DWARF 4 and GDB check `riff.sc` and the inlined `pcm16_sample` helper. `.text` and `.eh_frame` match with and without `-g` across SSE2, AVX2, and NEON. Dogfooding led to three compiler fixes with targeted regressions for shared record and enum declarations and DWARF file indices (`SC0227`), proven byte extents on audited I/O (`SC0225`), and disjoint array fields through arena pointers. [Compiler fixes](tools/sc_wav/FRICTION.md)

M16 vectorizes little-endian stereo PCM16 interleaving on SSE2, AVX2 and NEON. Full-range guards preserve scalar execution for output overlap and address wrap. `make bench-sc-wav` checks WAV SHA-256 and stderr in 66 alternating pairs against Plain C `-O3` on approximately 16 MiB PCM16 workloads. [M16 benchmarks and verification](docs/RELEASE-v16.0.0.md)

M14d (`d357b7e`) passed full `make -j4 test` through M14c, including both 135/135 `sc_inspect` matrices and Mach-O SHA-256 verification. All 18 integer and six FP benchmark image pairs matched v13.0.0 (`4d68d11`) in `.text` and `.eh_frame` with and without `-g`. The Fil-C seed-0 suite ran 10,020 mutations and 20 corpus seeds per target with zero traps, crashes, or panics. All 303 checked cases per target reached machine encoding and call resolution, and replay resolved 321/321 external-dependency cases. M14b's duplicate `IntView` rejection accounts for the one-case drop per target. [M14d verification and per-target counts](CHANGELOG.md#m14d-verification)

## M16 streaming image tool

[`sc_img`](tools/sc_img/) reads binary P6 PPM and uncompressed 24/32-bit TGA. It processes bounded scanline tiles and writes image bytes to stdout and pixel count, peak luma, and luma sum to stderr. The three Safe C23 translation units cover format handling, the CLI, and the pixel pipeline. [Build and usage guide](tools/sc_img/README.md)

Native SSE2, AVX2 and NEON builds vectorize RGB/BGRA unpacking, planar color transforms, guarded byte packing, and luma metrics. An exceptional conversion returns control to the scalar loop at the first pixel of its packet, after merging the completed vector prefix into the scalar metrics. `make bench-sc-img` pairs image runs against a Plain C `-O3` reference and verifies output SHA-256 and stderr on each pair. [Benchmarks and verification](docs/RELEASE-v16.0.0.md)

## Building & Testing

Requires [the pinned Fil-C 0.687 driver](docs/FILC_POLICY.md) on Linux x86-64. [Legacy matrix](docs/verification/gd3-legacy.tsv) records the remaining external comparisons and their nonzero outcomes. Historical results below retain their original scope.

The compiler, validation tools, and archive packager build with Fil-C C23. The `.sc` fixtures are inputs to MemSafeC. Use `make safety-validation` for the local gates. The [legacy suites](docs/verification/gd3-legacy.tsv) still return nonzero. Foreign ABI checks remain unsupported in `make test` and `make pre-tag`, and 60 of 321 saved replay cases failed. [Fil-C-only validation guide](docs/SAFETY_VALIDATION.md)

```sh
make          # Build release compiler (filcc -std=c23 -O2 -g -Wall -Wextra -Werror)
make debug    # Build debug compiler   (filcc -std=c23 -O0 -g -fno-inline)
make safety-validation  # Run the Fil-C-only gates and save verification reports
VERIFY_CROSS=1 make safety-validation  # Include the existing QEMU and Wine runners
make safety-test  # Verify rejected programs, runtime bounds traps, and sc_pack round trips
make verify-filc-policy  # Check the driver, required flags and implicit rule guards
make verify-gd2         # Reconstruct source obligations and replay the certificate
make verify-gd3         # Compare predicate decisions and validate correlated joins
make verify-gd4         # Check condition witnesses, integer conversions and loop back edges
make bench    # Compare plain and generated C through Fil-C
make fuzz     # Run compiler mutation fuzzing and generated runtime cases
make fuzz-runtime  # Compare generated runtime cases on Fil-C and native
make codegen-identity   # Compare every test program's output with a saved baseline compiler, byte for byte
SC_M5C_SEED=7 ./build/tests/run_m5c_audit_tests   # re-run the M5c integer differential with another program set
```

`tests/test_plan.c` lists the steps for `make safety-test`, `make test`, `make pre-tag`, and `make fuzz`, plus every `filcc_workflows` mode. After building the test runner, use `build/tests/filcc_workflows suite list safety` to inspect the safety gate or `build/tests/filcc_workflows suite check` to validate the plan.

GitHub Actions runs `make safety-validation` on Linux for pull requests and pushes to `main`. It saves the source manifest, environment, gate logs, and Markdown and JSON reports as a workflow artifact. Tag packaging depends on the Linux gate and the Intel and Apple Silicon macOS smoke jobs. [Linux safety workflow](.github/workflows/safety.yml) · [Package verification](.github/workflows/release-package.yml)

The release checks exercise Fil-C and native builds. The Linux-hosted Mach-O tests verify both macOS architectures. The checked-build update also passed live smoke tests on Apple Silicon and Intel with signature verification, DWARF verification, checked `argv` traps, and CLI output comparisons. [Safety release requirements](docs/SPEC.md#1-mission--non-negotiable-principles) · [macOS workflow run](https://github.com/Slighting4275/MemSafeC/actions/runs/48950942087)

`make fuzz-runtime` defaults to 132 cases starting at case 0 with seed 0. The baseline suite checks slice reads and writes, fixed arrays with computed bounds, arena lifetimes, and owned-value cleanup. Select `SC_RUNTIME_FUZZ_SUITE=control-flow` to check tagged-union dispatch and fallthrough, arena resets on one branch, conditional moves and drops, and slice loops whose guards can become stale. Select `SC_RUNTIME_FUZZ_SUITE=lifetime` to check arena-backed borrows passed across source files through returns and conditional out-parameter writes. `make fuzz` runs all three suites.

The control-flow and lifetime suites compare Fil-C, optimized native, and a native reference build. Build that reference with `safec23 build --backend=native --retain-bounds-checks`. The option uses scalar loop lowering and keeps per-access bounds checks even when range analysis proves the access safe. [Safety verification rules](docs/SPEC.md#hard-engineering-rules)

The lifetime model tracks which arena generation each borrow came from. Each generated pair has a refreshed case that must match the expected output and a stale case that must report `SC0406` before execution. `make safety-test` runs 16 pairs.

Replay a case by passing its suite, seed, and case number. In the lifetime suite, start at an even case number and set the count to two to replay both members of a pair. A failure saves the source files, results, and replay details under `build/runtime-fuzz.*`.

```sh
make fuzz-runtime SC_RUNTIME_FUZZ_SUITE=control-flow SC_RUNTIME_FUZZ_SEED=42 SC_RUNTIME_FUZZ_COUNT=1 SC_RUNTIME_FUZZ_START=17
make fuzz-runtime SC_RUNTIME_FUZZ_SUITE=lifetime SC_RUNTIME_FUZZ_SEED=42 SC_RUNTIME_FUZZ_COUNT=2 SC_RUNTIME_FUZZ_START=18
```

`make codegen-identity` compiles every `.sc` test program and multi-file tool with a baseline compiler and with `build/safec23` in 16 configurations. It compares status, stdout, stderr, and every output byte. Run `make codegen-identity IDENTITY_BASELINE_REV=1e45e6c` to build a baseline from that Git revision in an isolated directory. The baseline build accepts `FILCC` overrides such as `FILCC='env /opt/fil/bin/filcc'`. The log records the baseline commit and candidate HEAD and indicates whether the candidate uses working-tree changes. A failed comparison retains its files in the directory printed by the target.

For a saved baseline compiler, use `IDENTITY_BASELINE=/path/to/safec23` or the default `build/arch/safec23-baseline`. Keep the compiler's matching `include/` and `stdlib/` available beside its build directory. When generated output changes intentionally, record the baseline revision in the changelog.

`make bench-sc-wav`, `make bench-sc-img`, and `make bench-sc-pack` run each pair as three verified runs in rotating order: the reference, the Safe C23 build, and the reference again. The `median_control` column reports the reference against itself, measured under the same conditions as the paired ratio. Treat a ratio change within that band as measurement noise.

### Install and package

`make install` defaults to `PREFIX=/usr/local`. It installs `bin/safec23` and the runtime headers in `share/safec23/include/` and `share/safec23/stdlib/` under that prefix. The compiler locates these headers relative to the installed binary, so you can build from another directory. `verify-filc` uses `/opt/fil/bin/filcc`.

```sh
make install PREFIX="$HOME/.local"
make install PREFIX=/usr/local DESTDIR="$PWD/build/stage"
```

`make dist` packages the committed source tree into `build/safec23-<commit>.tar.gz`. It uses Git, GNU tar, and gzip. The archive uses sorted paths, numeric UID and GID `0:0`, one timestamp, and `gzip -n`. `DIST_REV` defaults to `HEAD`. The timestamp defaults to the selected commit's committer time. Set `SOURCE_DATE_EPOCH` to override it in seconds since the Unix epoch.

```sh
make dist
make dist DIST_REV=HEAD SOURCE_DATE_EPOCH=1700000000
```

Alongside the archive, `make dist` writes `safec23-<commit>.tar.gz.sha256` and the release record `safec23-<commit>.release`. The record holds the commit, archive name, byte count, and SHA-256 digest.

Before publishing, take the archive and checksum from the `memsafec-release-package` artifact in the [Verify release package workflow](.github/workflows/release-package.yml) for the tag. The workflow makes the artifact available only after building the compiler from that archive and checking that `--version`, `-V`, and `--help` all report the tagged version. When packaging locally, run the same check before uploading either asset.

```sh
make dist DIST_REV=v20.0.2
make check-release DIST_REV=v20.0.2
```

Use the release record for the release notes, both wikis, and the download check after publication.

```sh
make release-facts DIST_REV=v20.0.2      # Markdown commit, archive, and digest lines
make verify-release DIST_REV=v20.0.2 RELEASE_URLS="\
  https://github.com/Slighting4275/MemSafeC/releases/download/v20.0.2 \
  <gitlab-archive-url>,<gitlab-checksum-url>"
```

`verify-release` downloads both assets from each host. It accepts a base URL that serves both files, or an `ARCHIVE_URL,CHECKSUM_URL` pair when GitLab stores each upload under its own path. The check passes only if each download matches the recorded digest and both files match the local originals byte-for-byte.

Use the canonical `make dist` archive and matching `.sha256` checksum from either release page. GitHub and GitLab distribute the same bytes. These assets are authoritative and supersede the hosts' auto-generated source tarballs. [GitHub releases](https://github.com/Slighting4275/MemSafeC/releases) · [GitLab releases](https://gitlab.com/Slighting4275/MemSafeC/-/releases)

### v14.0.0 integer benchmarks

On an AVX2 Linux x86-64 host, `SC_BENCH_AVX2=1 make bench` compares both native SIMD modes against the same Plain C build. At M14d (`d357b7e`), two sequential seven-run blocks pinned to logical CPU 1 verified checksum exit `76` every time. Ratios are medians of the paired comparisons against Plain C `-O3`.

| Configuration | First block wall time | First block ns/op | First block paired ratio | Repeat wall time | Repeat ns/op | Repeat paired ratio |
|---|---:|---:|---:|---:|---:|---:|
| Plain C `-O3` | 6.39 ms | 0.1248 | 1.0000× | 6.30 ms | 0.1230 | 1.0000× |
| Backend A `-O3` | 6.49 ms | 0.1267 | 1.0226× | 6.37 ms | 0.1245 | 1.0040× |
| `--verify-filc` | 47.22 ms | 0.9222 | 7.3866× | 47.40 ms | 0.9258 | 7.4694× |
| Native x86-64 SSE2 | 8.47 ms | 0.1654 | 1.3601× | 8.36 ms | 0.1633 | 1.3439× |
| Native x86-64 AVX2 | 3.91 ms | 0.0763 | 0.6142× | 3.90 ms | 0.0763 | 0.6244× |

Both blocks met the native limits of 1.50× for SSE2 and 1.00× for AVX2. Backend A exceeded its 1.00× limit in both blocks. Release review granted a host timer jitter waiver based on byte-identical emitted benchmark C and compiled `.text` against v13.0.0.

### CLI Usage

`build` and `verify-filc` compile generated C23 with `/opt/fil/bin/filcc -std=c23 -Wall -Wextra -Werror` by default. Select `--backend=cc` for the external C compiler or `--backend=native` for direct native code generation.

When either command finds a memory safety error in an interactive terminal, use **Up** and **Down** to move through the suggestions and **Enter** to choose one. Selecting a verified edit saves the source and continues the same build after checking the updated files. **Reject suggestions** leaves the source untouched and ends the build. Edit the code and start a fresh build to try again. Noninteractive builds and builds using `--no-review` report diagnostics without opening the menu. [Safety suggestions](docs/DIAGNOSTICS.md#reviewing-memory-safety-suggestions)

Native x86-64 builds accept `--cpu-features=sse2` and `--cpu-features=avx2`. SSE2 is the default. Use AVX2 when the deployment CPU supports it and the OS supports AVX register state.

`build --backend=native --fp-reassociate` opts in to a different floating-point accumulation order for eligible sums and dot products. The flag takes no value and may appear once.

`build -g` emits DWARF 5 on native Linux and macOS, on both x86-64 and AArch64. Linux executables contain the debug sections. Native macOS builds write a matching `<output>.dSYM` bundle alongside the signed executable. Backend A forwards `-g` to the C compiler. Native Win64 builds and commands other than `build` report `SC0013` when given `-g`.

Use GDB's `info args` and `info locals` to inspect values in a frame, or `frame 1` to select its caller. A Safe C23 slice appears as a 16-byte record with `ptr` and `len`. Use `p view.len` for its extent and `p view.ptr[0]@view.len` to inspect its elements while both fields are available. A value or slice field with no valid location at the current PC reports `<optimized out>`. Native Linux `.text` and `.eh_frame` are byte-identical with and without `-g`.

GDB can inspect parameters and locals with stack homes or live register locations, including array elements, struct fields, and slice descriptors. For a slice `s`, use `p s.len` and `p s.ptr[0]@s.len`. A split slice can show one field as `<optimized out>` while the other remains available.

```sh
# Static safety verification (typeck, VRP, threadck, moveck, Polonius borrowck, flowck)
./build/safec23 check program.sc

# Emit lowered optimizing C23
./build/safec23 emit-c -o program.c program.sc

# Compile and verify through Fil-C InvisiCaps
./build/safec23 verify-filc -o build/program_filc program.sc

# Native from-scratch cross-compilation (no LLVM / zig cc / MinGW / osxcross)
./build/safec23 build --backend=native --target=x86_64-linux-gnu --static-syscall -o build/app_x64 program.sc
./build/safec23 build --backend=native --target=x86_64-linux-gnu --cpu-features=avx2 -o build/app_x64_avx2 program.sc
./build/safec23 build --backend=native --target=aarch64-linux-gnu --static-syscall -o build/app_arm64 program.sc
./build/safec23 build --backend=native --target=x86_64-windows-msvc -o build/app_win64.exe program.sc
./build/safec23 build --backend=native --target=aarch64-macos -o build/app_macos_arm64 program.sc

# Native Linux ELF64 with source-level debugging
./build/safec23 build -g --backend=native --target=x86_64-linux-gnu -o build/app_debug program.sc
gdb ./build/app_debug

# Multi-file whole-program compilation
./build/safec23 build --backend=native -o build/app lib.sc main.sc

# Generate draft FFI contracts from a C23 header
./build/safec23 bindgen path/to/header.h
```

## `sc_inspect` binary inspector

`sc_inspect` is a multi-file Safe C23 CLI that reads ELF64, PE32+, and Mach-O headers and computes a streaming FNV-1a checksum. Its report includes the format, selected header fields, file size, and checksum. To verify an expected checksum, pass 16 hexadecimal digits as the second argument, optionally prefixed with `0x`. [Inspector source](tools/sc_inspect/)

```sh
make
./build/safec23 build --backend=native --target=x86_64-linux-gnu --static-syscall \
  -o build/sc_inspect tools/sc_inspect/report.sc tools/sc_inspect/elf64.sc \
  tools/sc_inspect/pe32plus.sc tools/sc_inspect/macho64.sc tools/sc_inspect/main.sc
./build/sc_inspect ./build/sc_inspect
```

### Verified target matrix

`make test` combines native format and ABI checks with two `sc_inspect` parity matrices that each pass 135/135 runs. The Fil-C runner compares stdout, stderr, and exit status against golden results for 27 cases in each of five execution configurations, including malformed files and checksum mismatches. After `make release build/tests/filcc_workflows`, run `build/tests/filcc_workflows inspect ./build/safec23` for baseline or use `inspect-debug` to enable `-g` for native ELF64 and Backend A. Results go to `build/sc-inspect-parity/results.tsv` and `build/sc-inspect-parity-debug/results.tsv` respectively.

| Target or backend | Execution or structural verification |
|---|---|
| `x86_64-linux-gnu` | Direct native execution and inspector parity. `readelf -h -l -S` checks ELF headers, segments, and sections. |
| `aarch64-linux-gnu` | `qemu-aarch64` runs the native binaries and inspector parity. `llvm-readobj -h -l` checks the ELF headers and segments. |
| `x86_64-windows-msvc` | `timeout -k 5 90 env WINEDEBUG=-all firejail --quiet --deterministic-exit-code /usr/bin/wine` runs the inspector parity cases. `llvm-readobj --coff-imports --unwind` checks DLL imports and PE32+ unwind records. |
| `aarch64-macos` | Structural checks on Linux. `llvm-readobj -h --macho-segment` checks `__PAGEZERO`, `__TEXT`, and `__LINKEDIT`. `llvm-objdump --macho --private-headers` checks `LC_DYLD_CHAINED_FIXUPS` and `LC_CODE_SIGNATURE`. The signature verifier recomputes SHA-256 code hashes over 16 KiB pages. |
| `x86_64-macos` | The same Mach-O structural checks, with SHA-256 code hashes recomputed over 4 KiB pages. |
| Backend A `-Werror` | `safec23 emit-c` generates C23. The parity runner compiles it with `gcc -std=c23 -O3 -fwrapv -Wall -Wextra -Werror -Iinclude -Istdlib` and executes the result directly. |
| `verify-filc` | `SC_BACKEND_WERROR=1 safec23 verify-filc` compiles through `/opt/fil/bin/filcc`. The parity runner executes the Fil-C binary directly. |

The two Mach-O binaries are inputs to the inspector parity runs. The separate macOS smoke runs the full `sc_inspect`, `sc_wav`, `sc_img`, and `sc_pack` CLIs on arm64 and x86-64 with checked CRT arguments. It verifies signatures and dSYMs on macOS and checks I/O results and expected traps. [Inspector parity runner](tests/filcc_inspector.c) · [Native format checks](tests/run_m4_tests.c) · [Stress and signature checks](tests/run_m5d_stress_tests.c) · [macOS smoke run #1](https://github.com/Slighting4275/MemSafeC/actions/runs/48919087247)

The M11 verification suite checks DWARF and `.eh_frame` with `readelf` and `llvm-dwarfdump`. The GDB tests check source breakpoints, backtraces, trap locations, and scalar and slice inspection on both Linux architectures. All 18 release-gate pairs had identical `.text` and `.eh_frame` with and without `-g`. [Debugger suite](tests/filcc_debug.c) · [Release changelog](CHANGELOG.md)

The M10 gate also checks SIMD at every slice length from 0 to 33 across Backend A, Linux x86-64 SSE2 and AVX2, QEMU AArch64, Wine Win64, and `verify-filc`. It compares wraparound and overlapping-slice results against a scalar reference and verifies the expected `--trap-overflow` and unproven-bounds traps.

---

## Repository Layout

```text
├── Makefile
├── include/safec23.h          # Macro-degradable safety header & portability shims
├── stdlib/                    # Zero-cost Safe C23 stdlib headers (arena.h, slice.h, vec.h, str.h, sync.h)
├── src/
│   ├── main.c                 # CLI entry: parse options, run the front end, dispatch to a backend
│   ├── driver/                # Options, front-end pass pipeline, Backend A compiler command
│   ├── common/                # Arena, interner, spans, diagnostics, bitsets, union-find, TargetInfo
│   ├── front/                 # C23 lexer, standalone preprocessor, recursive-descent parser, AST
│   ├── sema/                  # Layout engine, type/safe-mode checker, shared C integer rules, built-in table, runtime-check rules
│   ├── mir/                   # CFG MIR & AST->MIR lowering
│   ├── check/                 # moveck, Polonius borrowck, flowck, VRP, threadck
│   ├── codegen/               # Backend A: Optimizing C23 emitter
│   ├── backend/               # Backend B: SSA LIR, opt, regalloc, x86_64/aarch64 encoders, ELF/PE/Mach-O linkers, SHA-256
│   └── tools/                 # sc-bindgen header contract generator
├── tests/                     # Unit, integration, parity, fuzz, and benchmark suites
├── tools/sc_inspect/          # Multi-file binary inspector and checksum verifier
└── docs/                      # SPEC.md & DIAGNOSTICS.md
```

---

## License

Licensed under the [MIT License](LICENSE).
