# Parser Structural Well-Formedness and Termination Proof (`WF(Parser)` / `P10`)

**Scope:** `src/front/parse.c` (`sc_parse` and all recursive-descent helpers) closing the acyclic frontend TCB obligation **`P10`** (`10a`). Bindgen's call to `sc_parse` remains separated out of the release-blocking MSC-024 generated-binary TCB ([ADR 0007](../adr/0007-pp-monotonic-state-and-bindgen-tcb.md)); `src/front/parse.c` itself stays in the compiler frontend TCB via `src/driver/frontend.c`.

> **Trust boundary:** This is a **written structural induction proof** backed by a fast Fil-C invariant and adversarial test harness ([tests/parse_wf_test.c](../../tests/parse_wf_test.c), `make parse-wf-test`). It is **not** a mechanized theorem-prover proof (Coq/Lean/Isabelle) and continues to trust C23 semantics, the pinned Fil-C compiler/runtime/allocator, `ScArena`, `ScInterner`, `ScDiagEngine`, and written-to-C correspondence.

## 1. Structural Hazards Closed in `src/front/parse.c`

Auditing every cursor access, recursive cycle, loop, scratch allocation, and error exit in `src/front/parse.c` closed six concrete failure modes:

1. **Missing EOF-sentinel & empty-stream OOB (`sc_peek`, `sc_peek_at`, `sc_advance`, `sc_parse`)**: Previously `sc_peek` indexed `p->toks[p->len - 1]` without verifying `p->len > 0` or `p->toks[p->len - 1].kind == SC_TOK_EOF`, and `sc_peek_at` added `p->pos + offset` without overflow protection. A missing `SC_TOK_EOF` sentinel could also stall `while (sc_peek(p).kind != SC_TOK_EOF)` forever once `p->pos == p->len - 1`. `sc_parse` now rejects empty or sentinel-less streams up front with `SC0110`, and `sc_peek`/`sc_peek_at`/`sc_advance` are total and wrap-safe.
2. **Silent EOF acceptance in `sc_parse_attributes` & `sc_parse_lifetime_params`**: Unterminated `[[ ...` or `[[sc::drop(foo` previously looped to `SC_TOK_EOF` without emitting a diagnostic, and lifetime lists silently ignored `sc_expect(GT)` failures or trailing commas. Both helpers now return `[[nodiscard]] bool`, reject unterminated delimiters and `> 16` lifetime parameters with `SC0110`, and propagate failure to all callers.
3. **Half-initialized AST nodes on error**: `sc_parse_base_type` (`typeof(...)`) and `sc_parse_primary` (`_Take(...)`, `sc_bit_cast(...)`, `(...)`) previously omitted `nullptr` checks on parsed sub-nodes before calling `sc_expect(SC_TOK_RPAREN)`. All four sites now fail fast and return `nullptr`.
4. **Unchecked `realloc` doubling in 12 parser scratch vectors**: Every parser-local growable buffer (`typedefs`, function-pointer `params`, `init_list` `items`, `_Generic` `items`, call `args`, block `stmts`, switch `stmts`/`cases`, record/typedef-struct `fields`, enum `vars`, function `params`, and top-level `decls`) now routes through `sc_parser_grow`, which checks both capacity doubling and byte-size multiplication with C23 `<stdckdint.h>` `ckd_mul`.
5. **Signed 64-bit UB in `sc_parse_enum_decl`**: Negating `INT64_MIN` (`-val`) and incrementing past `INT64_MAX` (`val + 1`) previously invoked signed overflow UB. `sc_parse_enum_decl` now validates magnitudes on `uint64_t` and tracks implicit increment overflow via `ckd_add`, reporting `SC0128` deterministically.
6. **Unrestored local tag scopes & partial `out_tu` publication**: `sc_parse_block` and `switch` now restore `p->local_tags` and `p->block_tags` on every error exit, and `sc_parse` publishes `out_tu->decls`/`out_tu->decl_count` transactionally only when `ok && !sc_diag_has_errors(diag)` (otherwise leaving `out_tu == {nullptr, 0}` and freeing all scratch buffers).

## 2. Global Invariant `WF(Parser)`

At every entry and return of a parser production `f(p, ...)`:

1. **Cursor & Sentinel Invariant (`WF_cursor`)**:
   `p->toks != nullptr`, `p->len > 0`, `p->toks[p->len - 1].kind == SC_TOK_EOF`, and `0 <= p->pos < p->len`.
   - Every `sc_advance(p)` while `sc_peek(p).kind != SC_TOK_EOF` strictly increases `p->pos` (strictly decreasing `p->len - 1 - p->pos`).
   - `sc_peek` and `sc_peek_at` never read outside `[0, p->len)` and saturate to `SC_TOK_EOF` without `size_t` overflow.
2. **Recursion Budget & Depth Balance (`WF_depth`)**:
   - `p->diag->recursion_depth <= p->diag->recursion_limit <= SC_MAX_RECURSION_LIMIT` (256).
   - Every function entering `sc_recursion_enter` pairs it unconditionally with `sc_recursion_leave` on every return path (success or failure), so `diag->recursion_depth` is identical before and after every call (`0` on exit from `sc_parse`).
3. **AST & Scratch Ownership (`WF_mem`)**:
   - Every published AST node and array resides in the monotonic `p->arena` and is fully initialized before return; any failure returns `nullptr` (or `false`) without exposing half-initialized nodes.
   - Every frame-local heap vector (`params`, `items`, `args`, `stmts`, `cases`, `fields`, `vars`, `decls`, `typedefs`) is grown solely via `ckd_mul`-guarded `sc_parser_grow` and freed on every exit path before return.
   - `sc_parse` publishes `out_tu` transactionally: if `sc_parse` returns `false`, then `out_tu->decls == nullptr && out_tu->decl_count == 0`.
4. **Scoped Tag Discipline (`WF_tags`)**:
   - `p->local_tags` and `p->block_tags` form an acyclic singly-linked chain in `p->arena`; `sc_parse_block` and `switch` save/restore `(p->local_tags, p->block_tags)` on every exit path.
   - `p->all_local_tags` has exact length `p->local_tag_count`, allowing exact prefix hoisting in `sc_parse`.

## 3. Well-Founded Termination Measure (`P10` Induction)

Termination of `sc_parse` follows by well-founded induction on the lexicographic measure:
$$\mu_{\text{P10}}(p) = \bigl(p.\text{len} - 1 - p.\text{pos},\; B(p),\; P_{\text{bin}}\bigr) \in \mathbb{N} \times \mathbb{N} \times \{0..11\}$$
where:
- `p.len - 1 - p.pos` is the remaining non-EOF token count (strictly decreases on every consumed token),
- `B(p) = diag->recursion_limit - diag->recursion_depth` is the remaining recursion depth budget (strictly decreases across every `sc_recursion_enter`), and
- `P_bin = 11 - min_prec` bounds self-recursion within `sc_parse_binary` (strictly decreases across `sc_parse_binary(p, prec + 1)` with `1 <= prec <= 10`).

### Exhaustive Recursion-Cycle Coverage

Every cycle in the call graph of `src/front/parse.c` passes through at least one `sc_recursion_enter` guard (decreasing `B(p)`) or strictly increases `min_prec`:

| Grammar Cycle | Entry / Back-edge | Guard / Bound |
| --- | --- | --- |
| Expression nesting `(e)`, `a = b`, `c ? t : e`, `f(args)`, `a[i]`, `a[lo..hi]`, `_Take(e)`, `sc_bit_cast(T, e)` | `sc_parse_assign` / `sc_parse_expr` | `sc_recursion_enter` in `sc_parse_assign` |
| Initializer lists `{{{...}}}` and compound literals `(T){...}` | `sc_parse_init_list` → `sc_parse_assign` | `sc_recursion_enter` in `sc_parse_assign` |
| `_Generic(ctrl, T: expr, ...)` | `sc_parse_generic` → `sc_parse_assign` & `sc_parse_type_with_declarator` | `sc_recursion_enter` in both |
| Prefix unary chains `!`, `-`, `~`, `&`, `*`, `++`, `--`, `sizeof expr`, `(T) unary` | `sc_parse_unary` → `sc_parse_nested_unary` | `sc_recursion_enter` in `sc_parse_nested_unary` |
| Primary cast chains `(T) primary` | `sc_parse_primary` → `sc_parse_nested_primary` | `sc_recursion_enter` in `sc_parse_nested_primary` |
| Binary precedence climbing | `sc_parse_binary(p, prec + 1)` | Strictly increasing `prec` in `[1..10]` (max depth 10); operators at the same precedence iterate left-associatively |
| Type & declarator nesting `typeof(...)`, function-pointer params, array bounds | `sc_parse_type_with_declarator` | `sc_recursion_enter` in `sc_parse_type_with_declarator` |
| Statement & block nesting `{...}`, `if`, `while`, `do`, `for`, `switch`, `arena`, `defer`, `label:` | `sc_parse_stmt` | `sc_recursion_enter` in `sc_parse_stmt` |

### Exhaustive Loop-Progress Audit

Every loop in `src/front/parse.c` either terminates immediately on error/sentinel or strictly advances `p->pos`:
- **Token-consuming linear loops**: `sc_parse_attributes` (outer matches `[[`, inner consumes `]]`/`sc::attr`/an attribute with a message/1 token, and an attribute that takes no arguments fails at its `(`), `sc_parse_message` (each round consumes a string, after an optional encoding prefix), `sc_parse_lifetime_params` (consumes lifetime + optional `,`, bounded `<= 16`), `sc_parse_base_type` (specifiers & post-qualifiers), `sc_parse_type_with_declarator_impl` (slice qualifiers, pointer `*` & qualifiers, trailing `[...]`), `sc_parse_postfix` (`(`, `[`, `.`, `->`, `++`, `--`), `sc_parse_binary` (consumes binary op), `sc_parse_enum_decl` (consumes enumerator ident), `sc_parse_top_decl` (storage specifiers).
- **Sub-production list loops**: `sc_parse` top-level declarations, `sc_parse_block` items, `sc_parse_stmt_impl` `switch` cases and case statements, `sc_parse_record_decl` fields and anonymous-union variants, `sc_parse_top_decl` `typedef struct` fields and function parameters, `sc_parse_type_with_declarator_impl` function-pointer parameters, `sc_parse_init_list` items, and `sc_parse_generic` associations. Every successful sub-production consumes at least one token; `sc_parse`, `sc_parse_block`, and `switch` additionally assert `p->pos > before` defensively before continuing.
- **Backtracking**: `sc_parse_unary` saves/restores `p->pos` for `sizeof(T)` vs `sizeof expr` and `(T) unary` vs `(expr)` only when the read-only lookahead `sc_starts_type(p)` is `false`, after which `sizeof` was already consumed or `sc_parse_primary` immediately consumes `(` — zero backtracking loops are possible.

## 4. Verification Coverage (`make parse-wf-test`)

[tests/parse_wf_test.c](../../tests/parse_wf_test.c) is wired into `make parse-wf-test`, `make verify-proofs`, `make safety-test`, `make pre-tag`, `make test`, `verification/filc_policy.c`, and `verification/report.c`:
- Empty and missing-EOF token streams rejected with `SC0110`; wrap-safe `sc_peek`/`sc_peek_at`/`sc_advance`; `sc_parser_grow`.
- All 18 recursive grammar cycles tested both above budget (`SC0011`, `recursion_depth == 0`, empty transactional `out_tu`) and within budget (clean success).
- Adversarial malformed inputs (unterminated `[[`, lifetime overflow `> 16`, half-initialized `typeof`/`_Take`/`sc_bit_cast`/`()`, enum `INT64_MIN`/`INT64_MAX` and `INT64_MAX + 1` overflow, malformed `switch`/`struct`/`typedef`/`_Generic`/`_sc_`/`__unsafe`).
- A comma before `)` in calls, parameter lists and `static_assert`, and the messages of `deprecated`, `nodiscard` and `static_assert` with every encoding prefix. The halves of a joined `]]` in each spelling, and from a macro.
- Arguments on the standard attributes that take none, in each spelling, and the same names in vendor attributes and in the arguments of others.
- Exhaustive prefix-truncation sweep over every prefix `[0..k)` + `EOF` of a multi-feature Safe C23 translation unit, verifying zero hangs, zero OOB, `recursion_depth == 0`, transactional failure `out_tu`, and full round-trip parsing.
