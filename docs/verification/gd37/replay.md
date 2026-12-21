# GD37 · Reproduction and acceptance

For the later finite production check use [the lexical seed instructions](retro.md). The commands below describe the historical implementation.

Use a fresh checkout of 5b1e11724e1588bbeb0b3fb1925237d18f605645 on the qualified local host. In an unpacked source archive add TRANSLATION_REV=5b1e11724e1588bbeb0b3fb1925237d18f605645 to Make commands. Keep the default build directory and pinned [Fil-C runtime](../gd35/runtime.sha256).

~~~sh
sha256sum --quiet -c docs/verification/gd35/runtime.sha256
make verify-filc-policy
make -j6 verify-gd35
make -j6 verify-gd35-replay
make -j6 verify-gd36
make -j6 verify-gd36-stage
make -j6 verify-gd37
make -j6 verify-gd37-dependencies
make -j6 verify-gd37-incremental
~~~

The aggregate includes corrective GD35 and GD36 checks. Run the physical timestamp trial in its own clean checkout. Never edit source under an active invocation. A clean independent proof and replay after building use the following commands.

~~~sh
sha256sum --quiet -c verification/gd37/source.sha256
build/tests/gd37_derive > build/gd37/independent.cert
cmp build/gd37/argument.cert build/gd37/independent.cert
build/tests/gd37_check --check build/gd37/independent.cert
build/tests/gd37_check --services build/gd37/independent.cert > build/gd37/independent.tsv
cmp build/gd37/services.tsv build/gd37/independent.tsv
build/tests/gd37_check --suspended build/gd37/independent.cert
build/tests/gd37_check --witness build/gd37/independent.cert
build/tests/gd37_check --remaining build/gd37/independent.cert
build/tests/gd37_regress
build/tests/gd35_replay build/gd35/fold.cert
build/tests/gd35_replay --live min build/gd35/min.live
build/tests/gd35_replay --live pair build/gd35/pair.live
build/tests/gd36_check --inputs
build/tests/gd36_check --conditional build/gd36/operand.cert
build/tests/gd36_check --instance build/gd36/operand.cert
build/tests/gd36_regress --stage build/gd36/fresh
~~~

Use a new name for every standalone stage. The following three independent commands must refuse the requested conclusion, respectively with status 75, 86 and 86.

~~~sh
build/tests/gd35_replay --demand
build/tests/gd36_check --production build/gd36/operand.cert
build/tests/gd37_check --production build/gd37/argument.cert
~~~

The [generator](../../../verification/gd37/derive.c) proposes phase closure sets, word lengths and a local proof. It cannot approve a derivation. The [reader](../../../verification/gd37/check.c) checks the pinned source, calls the independent GD36 conditional checker, reads those accepted transition restrictions, validates call sites and private loans and checks the proposal. All status projections execute the same checks. They select different parts of the output. The source call list is a separate view. Only the finite history command uses the paired GD36 instance as its conclusion.

The proof grammar is ordered. GD37/1 precedes ascending nonempty role sets for building and sealed phases, separated by the family metadata loan. Six natural coefficients encode X,Y,Z,T,spare and the constant. The reader checks split shares, event changes, append parents, retention on both growth arms, resumption, four consumer lines, both child exits, retirement roles, the restricted capture and final-use test. It requires the terminal end record and exact exhaustion. Proof syntax limits apply only to the proposal. A logical rejection reports a tab-separated record and rule on stderr with exit 1. I/O errors reading the supplied GD37 certificate report a distinct diagnostic and exit 2. Keep verifier assertions and failed prerequisites separate from a mathematical refusal. [Regression cases](../../../verification/gd37/regress.c) exercise invalid substitutions, phase role admissibility, relocation, restoration, failure and the stronger demand. See also [historical replay](../gd36/replay.md) and [independent architecture](../gd36/follow-up.md).
