# MemSafeC Historical Verification Log (GD1–GD44)

Chronological record of the GD1–GD44 verification increments and earlier pre-refactor milestones, archived from `README.md`.

For the current post-refactor verification posture, `WF(PPState)` / `WF(ScInterner)` / MSC-024 closure status, and open obligations, see [VERIFICATION_STATUS.md](VERIFICATION_STATUS.md) and [README.md](../README.md).

---

## Unreleased

### What a waiting macro call keeps (GD44)

With `S(x)` defined as `#x`, the stringified token is built at pp.c 389 and can come back through rescanning into a later macro argument. The [GD44 proofs](verification/gd44/report.md) show that a suspended parent keeps its payloads and earlier slots while a child expands, and that every ordinary child return supplies exactly the emissions it performed, including on failure. Both are reviewed written proofs. The Fil-C checker establishes a narrower conditional result.

The general current-payload safety for every argument (original 03a) is still open. The next step is the decimal length at 301–302. See the [premise ledger](verification/gd44/ledger.md) and [replay](verification/gd44/reproduction.md) for `make -j6 verify-gd44`. The [local qualification](verification/gd44/qualification.md) passed all 27 mandatory runs, seven separate safety checks and nine release-local gates. Four physical platforms and independent external assessment remain outstanding.

Read the walkthrough on the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Forward-Backward-Ownership) or [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Forward-Backward-Ownership).

### Following a macro argument through rescanning (GD43)

A replacement can start a macro call that the remaining source finishes. If both parts supply the same identifier, the spelling alone cannot tell you which occurrence was collected. The [GD43 proof](verification/gd43/proof.md#a-mixed-family-with-two-provenances) follows any chosen occurrence in a restricted family from the pending stack into the raw argument, even when a vector grows.

The general proof still needs to show that every producer and intervening service keeps the required data readable. See the [assessment](verification/gd43/report.md) and [guarded replay](verification/gd43/preflight.md) for `make -j6 verify-gd43`. The [local qualification](verification/gd43/qualification/report.md) passed all 27 mandatory runs, seven separate safety checks and nine release-local gates. Four physical platforms and independent external assessment remain outstanding.

Read the walkthrough on the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Scheduled-Token-Ownership) or [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Scheduled-Token-Ownership).

### Generated macro spellings (GD42)

With `M(a)` defined as `a` and `K(x)` as `x ## z`, both `M(K(wid))` and `M(K)(wid)` produce `widz`. Only the first constructs the name while M is waiting for its argument. The [GD42 proof](verification/gd42/proof.md) follows that name from the temporary scanner to a live arena copy and through M's cache. The checker rejects a token that points back into the retired scanner, even when its symbol and bytes match.

Compare those two calls with the direct spelling `M(widz)` in the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Generated-Macro-Spelling) or [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Generated-Macro-Spelling). The [guarded replay](verification/gd42/preflight.md) shows how to run `make -j6 verify-gd42` and reproduce the [open obligation for arbitrary collected arguments](verification/gd42/acceptance.md#exact-remaining-inference).

### Nested macro argument caches (GD41)

In `M(J(K))(wid)` with two identity macros, each call lends its own embedded output descriptor. J's cache is freed before K reaches M's cache. The [GD41 derivation](verification/gd41/ownership.md) follows the surviving spelling and hide history to the first paste operands. It also explains why a failed expansion can leave initialized tokens that the caller must discard. See the [limits](verification/gd41/report.md) and [guarded replay](verification/gd41/preflight.md) for `make -j6 verify-gd41`.
[GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Recursive-Argument-Ownership) · [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Recursive-Argument-Ownership)

### Argument lifetime across macro expansion (GD40)

In `M(K)(wid)`, an identity macro can copy `K` from its argument cache, free that cache and still invoke `K` on `(wid)`. The [GD40 proof](verification/gd40/report.md) tracks the token's source spelling separately from its temporary slot. It also checks a [family of unused arguments](verification/gd40/ownership.md), including nested commas. General recursive calls remain open. See [replay](verification/gd40/acceptance.md) and the [storage policy](STORAGE.md) before running `make -j6 verify-gd40`.

The qualified GD40 revision passed all 27 required gate executions across three independent builds and the separate seven-check safety plan. The [GD40 report](verification/gd40/report.md) records zero original production premises discharged. Read the walkthrough on the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Bindgen-Argument-Retirement) or [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Bindgen-Argument-Retirement).

### Lexical suffixes through macro expansion (GD39)

When `M` expands to `K`, how does the preprocessor keep the `(wid)` in `M(wid)` available to `K`? The [GD39 proof](verification/gd39/suffix.md) follows the pending tokens on the rescan stack. One replacement fits the slot just vacated. A second token can force the stack to move while the spelling stays in the source file. The checker covers a [restricted family of forwarding chains](verification/gd39/report.md) through the first paste operands. See [guarded replay](verification/gd39/acceptance.md) for `make -j6 verify-gd39`.

### Lexical provenance in bindgen (GD38)

For a file that defines `K(x)` as `x ## z` and immediately calls it, the [GD38 derivation](verification/gd38/lexical.md) tracks a variable number of stars and a variable-width name from the source file into the raw argument and the first paste. It checks which allocation owns the bytes even if a token vector moves. See [guarded replay](verification/gd38/acceptance.md) for `make -j6 verify-gd38`.

### Bindgen argument preservation (GD37)

Run `make -j6 verify-gd37-seed` to follow the spelling of `wid` from the lexer into a macro argument and through a token paste. The [four-case walkthrough](verification/gd37/retro.md) shows why a failed expansion can leave a populated cache. It also links the [qualification prerequisites](verification/gd37/qualification.md).

Run `make -j6 verify-gd37` to check raw argument positions, changes of backing and suspended read loans. The [report](verification/gd37/report.md) explains which lifetime and permission obligations remain open. [Replay instructions](verification/gd37/replay.md) include the production demand and its expected refusal.

Read the argument preservation walkthrough on the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Bindgen-Argument-Preservation) or [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Bindgen-Argument-Preservation).

### Bindgen paste operands (GD36)

Run `make -j6 verify-gd36` to check which private vector operations can update an operand, how copies retain spelling and hide history, and which assumptions must hold together at a paste. The [qualification report](verification/gd36/report.md) explains why the original caller theorem remains open. The [standalone commands](verification/gd36/replay.md) separate finite replay, conditional proofs and the production demand.

Run `make -j6 verify-gd36-stage` to compare primary and restored compact replay. The [GD36 follow-up](verification/gd36/follow-up.md) covers independent operand checks, the runtime input list, retirement across cleanup steps and named rejection diagnostics.

### Bindgen input descriptors (GD35)

Bindgen can expand a macro successfully even when the verification tool misses state that the caller will read again. In this two-line header the caller still needs the length of its input stack after the macro finishes.

```c
#define D ;
int x D
```

Run `make -j6 verify-gd35` with the pinned Fil-C installation. The regression checks both the input stack and the output destination separately from their token storage. It follows the next pop and append and covers all eight cleanup observations in the successful example and all seven on the failure path. Nested destinations keep the identity of their enclosing argument.

Run `make -j6 verify-gd35-replay` from a clean build to check that each raw vector retired during cleanup is the one retained earlier. The [finite replay contract](verification/gd35/replay.md) explains which facts come from the observer. The [corrective review](verification/gd35/replay-review.md) records the evidence and remaining obligations.

The [GD35 follow-up](verification/gd35/outputs.md) also replays the source of each optional copy, output growth, modeled paste permissions and cleanup graphs from separate fixture certificates. Deriving the ownership and spelling assumptions for every recursive caller remains open. See the [original qualification record](verification/gd35/report.md) and [historical replay instructions](verification/gd35/review.md).

### Bindgen token lifetime (GD34)

Run `make -j6 verify-gd34` to replay macro expansion with scan and schedule events in one order. The live observer checks which hide node the union constructed and follows retained references before each cleanup. The standalone certificate omits pointer identity, so both checks matter.

The [qualification report](verification/gd34/report.md) separates the two checked headers from the open general lifetime argument. See the [replay commands](verification/gd34/review.md) and [retirement rules](verification/gd34/rules.md).

### Bindgen expansion order (GD33)

The preprocessor can return a partial result when a nested macro fails. GD33 follows each token from the rescan stack to the argument cache and tracks when the caller uses or frees it. The independent replay distinguishes two copies of `widget` and checks a failed expansion that leaves `start` in the cache.

Run `make -j6 verify-gd33` with the pinned Fil-C installation. The [report](verification/gd33/report.md) explains which sequence properties hold under caller assumptions and why general heap preservation remains open. [Replay the examples](verification/gd33/review.md) or inspect the [remaining proof step](verification/gd33/handoff.md).

### Bindgen argument publication (GD32)

A macro argument can be marked as expanded even when expansion failed. GD32 checks the paths that prevent a failed child from supplying a later cache hit in the recursive control model. A focused bindgen run follows two raw operands through token pasting, then uses the cached result twice. A second run records cleanup after partial expansion.

Run `make -j6 verify-gd32` with the pinned Fil-C installation. The [qualification report](verification/gd32/report.md) separates the control proof from the live storage and spelling relationships still required for every caller. The private bindgen route remains open.

### Bindgen token pasting and memory ownership (GD31)

During a token paste, the preprocessor reads the left operand and writes the result back to the same slot. GD31 checks when that write is safe and which unread tokens must survive. Run `make -j6 verify-gd31` to replay the checks and a nested variadic example that emits declarations for `widget` and `get`.

The [qualification report](verification/gd31/report.md) explains which caller facts are still missing. In particular, every recursive call must establish that both spellings and their hide lists remain valid as the symbol table changes. The [architecture audit](verification/gd31/audit.md) and [rule matrix](verification/gd31/rules.md) describe how the checks work.

Follow the `widget` and `get` example in the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Private-Bindgen-Heap-Logic) or the [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Private-Bindgen-Heap-Logic).

### Bindgen scanner and recursive frames (GD30)

When token pasting creates a spelling, bindgen scans a temporary buffer with the parent's symbol table. GD30 checks which results can outlive that buffer and how the parent resumes after a macro returns. Run `make verify-gd30` for the conditional checks and instrumented examples. The [qualification report](verification/gd30/report.md) explains why the complete private bindgen proof and universal scope entry remain open.

### Bindgen argument expansion (GD29)

A failed expansion can leave its cache marked and still own a partial token list. GD29 checks how the list grows, when a caller may read it, and which caller releases it. Run `make -j6 verify-gd29` to replay the proof and the instrumented header tests. See the [qualification report](verification/gd29/report.md) for the remaining gaps in recursive storage preservation and final use.

### Private bindgen spelling and type emission (GD28)

Preprocessing now preserves token offsets and lengths beyond 32 bits. Bindgen emits long pointer chains without a recursive call per star. Run `make -j6 verify-gd28` for the spelling, cache, scanner and consumer checks. The separate `make verify-gd28-wide` regression reads more than four GiB.

The [GD28 report](verification/gd28/report.md) explains the local proof for escaping spelling bytes and the remaining obligations for nested macro expansion, parsing and teardown. The complete private route and universal interner qualification remain open.

### Private bindgen macro expansion (GD27)

Read the GD27 macro expansion walkthrough in the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Private-Bindgen-Macro-Expansion) or [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Private-Bindgen-Macro-Expansion).

A failed macro argument expansion can set the same cache flag as a successful one. [GD27](verification/gd27/report.md) checks how both callers handle that result. They stop before reading a partial expansion. The [proof rules](verification/gd27/rules.md) also track which parent storage a recursive call can write through its arguments.

Run `make -j6 verify-bindgen-route` for the [focused replay](verification/gd27/review.md). The complete route remains open. It still needs a proof that every recursive call supplies valid storage and that every later consumer finishes before teardown. All nine local gates passed. Physical qualification and independent external assessment remain pending.

### Private bindgen lexer and storage (GD26)

Read the GD26 walkthrough in the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Private-Bindgen-Lexer) or [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Private-Bindgen-Lexer).

The [GD26 report](verification/gd26/report.md) follows all six evaluation orders of the private initializer through the root lexer. It checks token growth, both interner entry paths and lexical error cleanup under [explicit source and host assumptions](verification/gd26/rules.md). Raw and preprocessing token vectors and the file table now stop before a growth calculation can wrap. The parser counts repeated `long` specifiers with `size_t`.

Run `make -j6 verify-bindgen-route` for the [focused replay](verification/gd26/review.md). The checked result still lists open obligations for recursive preprocessing, later writers and final use. All nine local gates passed. Physical qualification and independent external assessment remain pending.

### Private bindgen initialization (GD25)

Read the walkthrough in the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Private-Bindgen-Initialization) or [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Private-Bindgen-Initialization).

The [GD25 qualification report](verification/gd25/report.md) covers the private interner from production initialization through all six orders of the first three literals and both builtin macros. A source file with too many lines now stops before the index count wraps. Arbitrary later token and macro histories, final symbol use and the full bindgen lifetime remain open.

Run `make verify-bindgen-orders` for the prefix or `make verify-bindgen-route` for the [full set of checks](verification/gd25/review.md). The lifetime checker reports unresolved conditions explicitly. All nine local gates passed. Physical qualification and independent external assessment remain pending.

### Interner callers and preprocessing spelling (GD24)

Wiki walkthroughs are available on [GitHub](https://github.com/Slighting4275/MemSafeC/wiki/Interner-Caller-Composition) and [GitLab](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Interner-Caller-Composition).

Run `make -j6 verify-component-composition` to replay both entrances to the interner probe loop and follow its result through return or insertion. A separate check in the same run covers all branches of `sc_pp_text`, including the decimal fallback that calls the interner. Use `make verify-t2-caller-applicability` to inspect the 40 insertion-capable sites.

The [GD24 report](verification/gd24/report.md) records two components proved under explicit contracts. Both incoming edges have proofs for represented inputs. Whether every reachable caller supplies those inputs remains open. See the [conditions](verification/gd24/rules.md) and [independent replay instructions](verification/gd24/review.md).

### Interner probe loop (GD23)

Run `make -j6 verify-production-component` to replay the contract for the lookup loop in `sc_intern_n`. For a live represented table with a vacancy, the loop returns the first matching ID or stops at an empty slot. The checker follows both bucket reads, entry selection, short-circuit comparisons and wraparound. Interned lengths now retain the full `size_t` value.

The [GD23 report](verification/gd23/report.md) separates this component proof from the open task of establishing its contract at every call. See the [entry conditions](verification/gd23/rules.md), [30 criteria](verification/gd23/criteria.tsv) and [replay instructions](verification/gd23/review.md).
All nine local gates passed. Both incoming caller contracts and full release qualification remain open. [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Interner-Probe-Loop) · [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Interner-Probe-Loop)

### Indexed interner storage (GD22)

Run `make -j6 verify-interner-invariant` to replay both certificates and regenerate `build/gd22/history.tsv`. The checker follows one arbitrary symbol ID through probing, rehash, entry replacement and publication. The [GD22 report](verification/gd22/report.md) explains why the production theorem still requires caller, writer and lifetime proofs. See the [26 criteria](verification/gd22/matrix.tsv) and [independent replay instructions](verification/gd22/review.md).

### Parser storage and declaration growth (GD21)

The frontend checks for overflow before growing the interner, advancing the local tag count, resizing the declaration array and adding unit lengths. Run `make -j6 verify-gd21` to replay the typed storage, tag insertion and write checks. The [GD21 report](verification/gd21/report.md) explains which caller and lifetime conditions remain open for scope entry.
All nine local gates passed on the GD21 implementation. Primitive h still has five open production obligations, and full release qualification requires matching physical evidence.

### Frontend scope entry (GD20)

GD20 checks MIR function-table allocation before publishing the table and count. Run `make verify-universal-scope-entry` to replay the conditional arena and scope checks. All nine local qualification gates passed. Universal scope-entry qualification still requires a proof that production writes preserve the shared frontend arena. [Qualification report](verification/gd20/report.md)


### Nested destructor transfers (GD19)

A destructor can follow several pointers to update a field that survives cleanup. In the [nested example](../verification/gd19_outer.sc), both compiler versions print `199299399`. GD18 missed the reference copy. GD19 records it, so the borrow checker can follow the reference after cleanup.

Run `make -j6 verify-filc-policy verify-gd19` with Fil-C 0.687. The [GitHub walkthrough](https://github.com/Slighting4275/MemSafeC/wiki/Nested-Destructor-Transfers) and [GitLab walkthrough](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Nested-Destructor-Transfers) explain how to check the copy directly.

All nine local gates passed on `18f023e`. The [GD19 report](verification/gd19/report.md) explains why scope entry and two cleanup helper proofs still depend on caller behavior. Physical qualification and independent assessment remain open.

### Following destructor helper calls (GD18)

A destructor can call a helper that copies a reference into an object that survives cleanup. In [one example](../verification/gd18_return.sc), the program printed the expected digits even when the borrow checker missed the copy. GD18 follows the returned reference into its destination and checks that the transfer is still readable after region analysis frees its temporary storage.

Run `make -j6 verify-filc-policy verify-gd18` with Fil-C 0.687. The [GitHub walkthrough](https://github.com/Slighting4275/MemSafeC/wiki/Destructor-Helper-Calls) and [GitLab walkthrough](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Destructor-Helper-Calls) explain how to inspect the intermediate result.

All nine local gates passed on `a7824e8`. The [GD18 dashboard](verification/gd18/report.md) tracks the remaining proof obligations for deeper projections, aliases and complete cleanup coverage.

### How the borrow checker follows destructor writes (GD17)

A destructor can copy a reference into an object that outlives it. If the copy is conditional, the borrow checker must keep track of both the old reference and the possible new one. GD17 checks that these transfers stay within the function’s storage and preserve the first recorded reason a borrow became invalid.

Run `make -j6 verify-filc-policy verify-gd17` with Fil-C 0.687. Follow a two-step copy in the [GitHub walkthrough](https://github.com/Slighting4275/MemSafeC/wiki/Destructor-Transfer-Checks) or [GitLab walkthrough](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Destructor-Transfer-Checks).

All nine local gates passed on `b254bea`. The [GD17 dashboard](verification/gd17/report.md) explains which cleanup effects the compiler still needs to prove it captures before it can establish general release authority.

### Keeping references across repeated arena allocations (GD16)

A loop can allocate three objects at the same line and still read the first one afterward. In the [GD16 example](../verification/gd16.sc), that read must return `7`. MemSafeC now carries the previous object’s reference information into the group of older objects before tracking the newest one. Updating the newest object can then leave the older references intact.

Run `make -j6 verify-filc-policy verify-gd16` with Fil-C 0.687. The [GitHub walkthrough](https://github.com/Slighting4275/MemSafeC/wiki/Repeated-Arena-Allocations) and [GitLab walkthrough](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Repeated-Arena-Allocations) explain why the program could return the right answer even when the analysis lost a reference.

All nine local gates passed on `773f444` with zero omissions. **MSC-024 remains partial.** The proof covers repeated allocations at a modeled site. General release authority across calls and cleanup is still open. [Proof scope and results](verification/gd16/report.md)

### When can cleanup discard a reference? (GD15)

Two live references can share one entry in the compiler’s analysis. If an assignment replaces only one of them, the other may still need the old storage. GD15 checks how a weak update keeps that possibility visible and how a later read affects cleanup. It also checks that reusing a descriptor number cannot revive a closed stream in the generated-C runtime model.

From the repository root with Fil-C 0.687 installed, run `make -j6 verify-filc-policy verify-gd15`. The [GitHub walkthrough](https://github.com/Slighting4275/MemSafeC/wiki/Storage-and-Stream-Proofs) and [GitLab walkthrough](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Storage-and-Stream-Proofs) explain how to replay the proof certificate.

All nine local gates passed on `8c61e71` with zero omissions. **MSC-024 remains partial.** Proving that every surviving reference and cleanup read reaches the analysis is still open. See the [GD15 dashboard](verification/gd15/report.md) for the remaining runtime and platform requirements.

### Cleanup after replacing an owned field (GD14)

When an assignment replaces an owned field such as `dest->watch`, the compiler checks whether the old value needs cleanup before the write. It saves the old references, stores the replacement, then accounts for the old destructor’s reads and writes. This order matters when the destructor updates another object that the program reads next. [Example program](../verification/gd14.sc)

Run `make -j6 verify-filc-policy verify-gd14` with Fil-C 0.687. The example prints `199299399`. Each group of three digits shows the old value, the result of the destructor’s update, and the replacement’s value at scope exit. [GitHub walkthrough](https://github.com/Slighting4275/MemSafeC/wiki/Projected-Overwrite-Cleanup) · [GitLab walkthrough](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Projected-Overwrite-Cleanup)

All nine local gates passed on `24d21b4` with zero omissions. MSC-024 remains partial. General release and failure proofs, four physical target runs and independent assessment remain open. [Verification report](verification/gd14/report.md)

### Short writes and cleanup before release (GD13)

Generated C now opens output streams without buffering so a short write can report how many bytes it wrote. A Linux probe requests seven bytes under a three-byte file limit. Both backends return `3` and leave `ABC`. If configuring the stream fails, the runtime closes it before returning an error and leaves the descriptor slot empty. Opening the file may already have created or truncated it.

The GD13 arena replay follows the actual `Watch` destructor in native LIR and checks its inlined loads after optimization. Run `make -j6 verify-filc-policy verify-gd13` with Fil-C 0.687 to check the stream results, projected ranges and cleanup paths. All nine local gates passed on implementation `81eda1e`. General release authority, remaining runtime contracts, physical qualification and independent review are still open. [GD13 scope and replay](GD13_RELEASE.md) · [Validation report](verification/gd13/report.md)

Follow the short-write probe and cleanup sequence in the wiki. [GitHub](https://github.com/Slighting4275/MemSafeC/wiki/Partial-Writes-and-Cleanup) · [GitLab](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Partial-Writes-and-Cleanup)

### References across arena reset and free (GD12)

In the GD12 cleanup loop, a deferred read and a destructor use an arena-backed reference before reset. The program then replaces that reference with one to a local outside the arena, so the post-reset read is valid. Reading a reference into retired arena storage triggers `SC0406`. [Cleanup loop](../verification/gd12.sc)

Run `make -j6 verify-filc-policy verify-gd12` with Fil-C 0.687. Independent replay matched all 512 reset and free decisions. The GD12 stream probe showed why a failed write can leave visible bytes. Under a three-byte Linux file limit, native code returned 3 and generated C reported a flush failure. Both left `ABC` in the file. GD13 corrected that discrepancy. [GD12 verification scope and replay](GD12_AUTHORITY.md)

Implementation `d0323a4` passed all nine local gates with zero omissions. MSC-024 remains partial pending broader runtime and caller verification, physical target runs, and independent review. [Validation report](verification/gd12/report.md)

Follow the example on the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Arena-Release-Authority) or the [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Arena-Release-Authority).

### References copied during destruction (GD10)

In the [guarded copy](../verification/gd10_case.sc), either cell can retain its original reference or acquire its sibling's reference during cleanup. The borrow checker now derives both possible origins and reports `SC0401` if a conflicting write occurs before the subsequent read. Both execution backends print `35753537`.

The GD9 solver recorded only origin masks 1 and 4 for the two surviving references. GD10 derives the required masks 3 and 12, preserving the sibling fields' origins. In the [loop regression](../verification/gd10_loop.sc), cleanup can also install a reference that survives an arena release. Both backends print `337` for the tested loop lengths.

Run `make -j6 verify-gd10 verify-filc-policy` for the guarded copy, loop-carried references, allocation failure probes and independent certificate replay. Implementation `25a7274` passed all nine local qualification gates with zero omissions, and 2,928 historical code-generation comparisons matched GD9.

The standalone 330-byte certificate rejected 661 malformed inputs. Runtime probes exercise header and backing allocation failure, alignment, overflow and successful zero-initialized arena claims. [Verification results](verification/gd10/results.json)

Skipping unchanged predecessor joins reduced the 1,024-holder benchmark from 5,803.860 to 5,506.514 ms on CPU 3 and from 8,478.314 to 8,098.785 ms on CPU 7 in the paired confirmation measurements. MSC-024 remains partial. General destructor effects, runtime service correspondence, physical qualification and external review retain open requirements. [Mathematical scope and replay](GD10_REFERENCE.md) · [Validation and measurements](verification/gd10/report.md)

Read the walkthrough on the [GitHub wiki](https://github.com/Slighting4275/MemSafeC/wiki/Destructor-Reference-Substitution) or [GitLab wiki](https://gitlab.com/Slighting4275/MemSafeC/-/wikis/Destructor-Reference-Substitution).

### How GD9 tracks destructor reads and writes

In the GD9 example, a guard decides whether cleanup copies an integer between two cells reached through nested reference fields. The independent checker derives both holder identities from the source and compares them with the production borrowing observations. [Example](../verification/gd9.sc) · [Verification and replay](GD9_STORAGE.md)

The borrow checker skips transfers whose inputs and loan ancestry are unchanged and rules out impossible conflicts by loan root. At 128 projected holders, median CPU time fell from 2,268 to 108 ms on CPU 3 and from 2,249 to 127 ms on CPU 7 over nine alternating GD8/GD9 pairs. [CPU 3 measurements](verification/gd9/scale3.tsv) · [CPU 7 measurements](verification/gd9/scale7.tsv)

Implementation `756decb` passed all nine local gates. A separate case exposed missing origin propagation when a destructor copies a sibling reference into surviving storage. GD10 corrects that recorded discrepancy in the guarded copy. Run `make -j6 verify-gd9 verify-gd9-solver verify-filc-policy` to replay the GD9 checks. [Historical scope and open requirements](GD9_STORAGE.md)

### Why a deferred read keeps a borrow live

In the [GD8 example](../verification/gd8_defer.sc), the compiler reports `SC0401` even though the print appears before the write.

```c
const int *q = &*p;
defer { sc_print_i64(*q); }
*p = 9;
```

The print runs at scope exit, after the write has invalidated `q`. If the print should see the old value, put the declaration of `q` and the `defer` in an inner block that ends before the write. A [destructor](../verification/gd8_conflict.sc) can also keep a borrow live.

Run `make -j6 verify-gd8` with Fil-C 0.687 to check both diagnostics and the [accepted loop](../verification/gd8.sc). The [replay guide](ALIAS_SENSITIVE_DEMAND.md) explains when a write can replace an old reference and when the compiler must keep both possibilities.

In the [128-holder loop benchmark](verification/d307b29.md#performance), median checking time fell from 116.52 to 1.61 seconds on CPU 3 and from 118.38 to 1.70 seconds on CPU 7. Peak process memory increased. All nine local gates passed. MSC-024 remains partial.

### When can a parent write again?

The [GD7 loop](../verification/gd7.sc) saves the latest reference in `h.older` and creates a new one in `h.latest`. Both point to the same field. After two iterations, both references came from the same line of code.

```c
int a = *h.older;
int b = *h.latest;
*p = a;
```

The write is allowed after both reads. In the [conflicting example](../verification/gd7_conflict.sc), a write through `p` comes before the last read through `h.latest`. The compiler reports `SC0401` at that read.

Run `make -j6 verify-gd7` with Fil-C 0.687 to check both cases. The [replay guide](LOAN_MULTIPLICITY.md) explains how the checker finds future uses and compares them with the compiler’s borrowing decisions. [All nine local gates passed](verification/cfbea8e.md). MSC-024 remains partial.

### Ownership across loop iterations

In the [GD6 example](../verification/gd6.sc), a child reference to `r.cell.n` stays live across an arena reset because the field belongs to the outer record. The scratch pointer `q` expires at reset. After the last read through the child, the parent can write again.

Run `make -j6 verify-gd6 verify-evidence-preservation` with Fil-C 0.687. Both backends print `912891285512895` and exit with status `3`, the final field value. The [replay rules](GENERALIZED_OWNERSHIP.md) explain how the checker covers repeated iterations of this loop.

[All nine local gates passed](verification/30021c9.md) with zero omissions. MSC-024 remains partial. Same-source physical runs on four targets and independent external review are still pending.

### Assignment order

When an assignment uses a compound literal to compute an index, calls in the initializer run before the right-hand side. In the [regression](../verification/gd3_order.sc), `mark(1,0)` computes index 0, `mark(2,3)` supplies the value 3, and the final read prints 3. Both backends now print **123** instead of **213**.

A call inside a bit-cast index now runs before the right-hand side. The [GD2 regression](../verification/gd2_order.sc) prints `123` on both backends.

For an assignment such as `a[index()] = value()`, both backends now call `index()` before `value()`. The [validation report](verification/32d71fd.md) covers the fix and the limits of the source-to-MIR checks.
The [general derivation update](verification/0b9c208.md) extends this ordering to calls inside arithmetic and conditional indices and field projections. Both backends print `123456789` for the [extended example](../verification/general_order.sc).


### Deferred reads and cleanup

A deferred expression keeps the declaration visible when you register it and reads its current value at scope exit. In the [constant-return example](../verification/deferred_return.sc), the inner `x` is unused. Both backends now build the program and print **3** with strict warnings enabled. The compiler still runs initializers and cleanup for the inner declaration.

[Implementation 1e39f51](verification/1e39f51.md) passed all nine local gates with zero omissions. All 269 historical decisions matched. Full release qualification still requires physical target evidence for the same revision.

### Runtime release checks

[MSC-024 status and replay](GD11_RUNTIME.md) tracks which runtime obligations remain open. GD11 tests nested arena release and reset, including a failed release after earlier chunks have already been freed. Run `make verify-gd11` for the local checks and `make verify-lowered-callers` for AArch64 under QEMU. Physical target qualification remains incomplete.

### Frontend verification

In the [GD5 loop](../verification/gd5.sc), one branch moves a pair and sometimes installs a new pair in the same slot. [GD5 replay](DYNAMIC_OWNERSHIP.md) checks which version needs cleanup on continue, break, return and ordinary completion. Run `make -j6 verify-gd5` to check the source rule, safety MIR, both native LIR phases and generated C observations. The symbolic result applies to this loop under the documented assumptions. [All nine local gates passed](verification/a417dff.md). Physical target evidence and external review remain open.

In the [GD4 example](../verification/gd4.sc), `climb(1, 4)` evaluates `x < y` four times. The first three evaluations enter the body. The fourth exits and returns `17`. Safety MIR keeps the reads and branch destinations but drops the comparison operator. A [condition witness](CONDITION_WITNESSES.md) ties each visit to its operands, initialization state and destination.

The checker verifies the loop for arbitrary unsigned 64-bit inputs, including zero iterations, before and after native optimization. It also checks the generated C23 loop. The recursive and short-circuit examples cover selected executions. General loops carrying loans or conditional moves remain open.

[Implementation adac849](verification/adac849.md) passed all nine local gates with zero omissions. Physical qualification and independent external review remain open. [Validation report](verification/adac849.json)

[GD3](CROSS_PROJECTION.md) checks six comparisons on pairs of `int64_t` or `uint64_t` arguments. For the [12 comparison functions](../verification/gd3.sc), five order classes cover every input pair. The checker follows both original and optimized native LIR and checks the generated C condition. Safety MIR records reads and labeled edges, so interpreting those edges still depends on the checked AST.

[Implementation 3a43d8e](verification/3a43d8e.md) passed all nine local gates with zero omissions. All 269 borrowing decisions and 2,928 code-generation comparisons matched GD2. Physical qualification for the same revision and independent external review remain open. [Machine-readable results](verification/gd3-results.json)

[GD2](INDEPENDENT_SEMANTICS.md) reads source bytes independently and checks scalar bindings, ordered operands, branch paths and deferred cleanup against production safety MIR. See the [measured scope and remaining qualification work](verification/308bd26.md).

[GD1](GENERAL_DERIVATION.md) checks active scalar locals against both production move analyses at branch joins and loop back edges. [Implementation 0b9c208](verification/0b9c208.md) passed all nine local gates. Physical target qualification remains open.

The checker verifies how selected expression, statement and cleanup steps fit together across any finite number of steps. The result depends on each primitive operation preserving the required safety observations. [Open assumptions](verification/simulation-assumptions.tsv)

| What to check | Command | Details |
|---|---|---|
| Check ownership across a loop back edge and replay the pinned certificate | `make verify-gd5` | [State and proof rules](DYNAMIC_OWNERSHIP.md) |
| Replay branch witnesses and check 384 typed comparisons, loop induction and cleanup guards | `make verify-gd4` | [Scope and offline replay](CONDITION_WITNESSES.md#run-the-standalone-checker) |
| Check comparison continuations and ownership joins | `make verify-gd3` | [Independent replay](CROSS_PROJECTION.md) |
| Replay independent scalar derivations | `make verify-gd2` | [Certificate format](INDEPENDENT_SEMANTICS.md) |
| Check active locals and cleanup stacks | `make verify-general-derivation` | [Scope and assumptions](GENERAL_DERIVATION.md) |
| Replay primitive rules and source-to-MIR witnesses | `make verify-primitive-refinement` | [Primitive refinement](PRIMITIVE_REFINEMENT.md) |
| Replay the induction certificate | `make verify-frontend-certificates` | [Rules and scope](FRONTEND_SIMULATION.md) |
| Compare source execution, safety MIR and both backends | `make verify-frontend-simulation` | [Measured results](verification/1e39f51.md) |
| Loops, jumps, switch fallthrough and cleanup | `make verify-statement-semantics` | [Statement semantics](STATEMENT_SEMANTICS.md) |
| Nested slices, scalar calls and replacement order | `make verify-expression-semantics` | [Expression semantics](EXPRESSION_SEMANTICS.md) |
| Compound assignments and index updates | `make verify-frontend-preservation` | [Frontend checks](verification/9ce402e.md) |

### Recursive borrow analysis

When several arguments can refer to the same storage, a write through one can affect a read through another. MemSafeC now identifies those relationships once per call snapshot and reuses them as it checks each possible reference origin.

On the **16-leaf recursive benchmark**, median analysis time fell from **102.646 ms to 4.549 ms** (22.56× faster). The separate benchmark of 50,000 function analyses took 0.46% longer. All 189 historical borrowing cases produced identical decisions and diagnostics.

The [original report](verification/8bfda55.md) covers the optimization. The [primitive refinement run](verification/primitive-scaling.tsv) measured 4.706 ms on the parent and 4.663 ms on the primitive refinement update.

| Task | Command | Evidence |
|---|---|---|
| Compare the original and optimized analyses | `make verify-summary-equivalence` | [Equivalence argument and limits](VERIFIED_SCALING.md) |
| Measure the current compiler | `make benchmark-summary-scaling` | [Paired timings and memory use](verification/scaling-performance.md) |

<details>
<summary>Earlier verification milestones and checks</summary>

See [surviving storage](SURVIVING_EFFECTS.md) for destructor mutations and when a returned reference can shed an earlier origin. Run `make verify-surviving-effects`. [Validation and remaining limits](verification/833a041.md).

See [destructor effects](DESTRUCTOR_EFFECTS.md) for how implicit cleanup keeps borrows live. Run `make verify-destructor-effects` for the dedicated check and see the [qualification report](verification/92aab3d.md) for its limits.

`make safety-validation` runs the Fil-C-only validation plan. `make verify-validator-acceptance` checks the acceptance-relevant behavior of all 23 project functions on the direct guarded LIR path, using the same preprocessed C23 source Fil-C compiles. The parser, evaluator and decision source rules compose with the universal Word64 model theorem. Production IR export, machine-code decoding and whole compiler translation boundaries retain separate obligations. [Source acceptance proof](VALIDATOR_ACCEPTANCE.md) · [Verification dashboard](VERIFICATION_STATUS.md) · [Contributing](../CONTRIBUTING.md)

Both backends preserve the supported packed integer layout. The byte-plus-64-bit pair occupies 9 bytes with alignment 1 and a 9-byte array stride. The frontend rejects unsupported packed fields and borrows that would require stronger alignment. [Packed layout contract](PACKED_LAYOUT.md)

The native alignment probe decodes generated stack frames and observes actual local, ABI argument, return and arena addresses. The Fil-C proof checker separately checks the alignment arithmetic model. [Evidence and remaining qualification requirements](NATIVE_ALIGNMENT.md)

The native ABI probe decodes spills and reloads, checks selected aggregate carriers, and exercises failed arena release. The source checker uses the actual preprocessed release input for both storage-planning helpers. [Production correspondence and OS contracts](NATIVE_ABI_CORRESPONDENCE.md)

The arena lifecycle checks cover ownership transitions, interval arithmetic and selected production C23 and LIR source. An independent register allocation validator checks production liveness, live storage, coalescing and call preservation for three scalar x86-64 subjects. One also has linked-machine evidence. [Arena and register allocation correspondence](ARENA_REGALLOC_CORRESPONDENCE.md)

The native arena refinement checks nine dedicated arena helpers, an abstract conditional lifecycle induction, and the linked Linux x86-64 arena fixture. The independent decoder checks selected map and release guards over all Word64 results and separately replays successful and failing concrete service traces. [MSC-024 qualification](NATIVE_ARENA_REFINEMENT.md)

The compositional MSC-024 checker validates actual arena LIR through seven observed optimizer instances, including independently checked private-slot promotion and loop-test rotation. It composes the conditional lifecycle rules with construction and optimization evidence, and checks scoped frontend epoch transfers. Native instruction selection, complete executable refinement and physical qualification remain open. [Semantic preservation and replay](ARENA_COMPOSITION.md)

The frontend cleanup checker adds conditional ordered plan selection, ownership and initialization dataflow, drop guard and arena destruction correspondence. It checks 26 production source bodies and eight additional dispatch sites under the documented premises, with eleven rejected source mutations. [Frontend lifetime and cleanup proof scope](FRONTEND_CLEANUP.md)

The ownership-dataflow increment checks conditional runtime flag correspondence, the complete original 7/7 exit and 12/12 move-analysis source inventories, and scoped temporary and borrow projection. Eight additional independent destructor traces matched across four local backend configurations. [Drop-flag proof scope](FRONTEND_DROP_FLAGS.md)

[Interprocedural borrowing](INTERPROCEDURAL.md) covers shared argument storage, simultaneous reference results and recursive effects. Run `make verify-interprocedural` for the focused checks. [Validation and remaining contracts](verification/e374243.md).

[Canonical roots and borrowing](CANONICAL_ROOTS.md) covers imported reference leaves, overlapping indirect loads and sibling conflicts through copied parents. Run `make verify-canonical-roots`. The [validation record](verification/3350c99.md) separates local checks from pending physical qualification.

[Shared storage at 8b7656d](verification/8b7656d.md) covers aggregate-held references, indirect stores and slice uses. Run `make verify-origin-completeness` for the [conditional proof and regressions](ORIGIN_COMPLETENESS.md). MSC-024 remains partial.

[Storage correspondence at e804788](verification/e804788.md) covers projected member reads, conditional storage simulation and independent path observations. Run `make verify-alias-correspondence` for the focused checks. MSC-024 remains partial.

Clean implementation `ace8984` makes all 25 MIR borrow cases explicit and adds [conditional block and caller refinement](BLOCK_TRANSFER.md). All nine local gates passed without omissions. [Validation and remaining dependencies](verification/ace8984.md)

Clean implementation `ebe86f1` extends [production borrow refinement](BORROW_REFINEMENT.md) and corrects stale diagnostic provenance. All nine local gates passed. [Measured results and remaining qualification requirements](verification/ebe86f1.md)

Clean implementation `adf8580` adds derived loan ancestry, returned origin tracking and [conditional borrow-state refinements](LOAN_AUTHORITY.md). All nine local gates passed without omissions. [Validation and open requirements](verification/adf8580.md) include host binary differences and missing physical evidence.

Clean implementation `847db35` passed all nine local gates without omissions. It adds a backward lifetime demand check, multiword borrow-state checks and symbolic Word64 validation for the control and destructor fixtures. MSC-024 remains partial. [Measured report](verification/847db35.md) · [Proof scope](SEMANTIC_PRESERVATION.md) · [Compiler independence assessment](SELF_HOSTING_ASSESSMENT.md)

Clean implementation `8927295` passed all nine local gates with zero omissions. New production tests cover 256 recursive region graphs, 512 return relations, 2,048 indirect loads, 8,192 shared call-effect cases and 4,096 concrete lifetime CFGs. The checked AST, safety MIR and original and optimized LIR agree on the admitted 32-input control subject. A restricted destructor-body write matches its scalar effect model. All baseline verification denominators were preserved, and source and supplemental executable reproduction passed. General host-tool reproducibility remains open. Full qualification still requires general mathematical correspondence, independent review and same-commit physical execution on the remaining targets. [Qualification record](verification/8927295.md) · [Lifetime and control specification](GENERAL_LIFETIMES.md) · [Previous deterministic evidence](verification/2d7a0b3.md)

</details>
