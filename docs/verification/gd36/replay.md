# GD36 independent derivation and replay

For the later checker, see the [verification follow-up](follow-up.md) for `--inputs`, `--explain` and the two staging layouts. The instructions below retain the original implementation and archive identities.

Use the [exact implementation](ancestry.txt), a new source root, the [17 pinned components](../gd35/runtime.sha256) and the default build directory. Inside a source distribution supply TRANSLATION_REV=a51c8e407a14f3d3b000a9a6ca01dc39bcf23b2f on each Make command. Build once before using the standalone commands. The build includes the existing GD35 corrective replay, the source grammar and resource prerequisites and the incremental dependency audit. The separate timestamp regression makes its own private copy.

~~~sh
sha256sum --quiet -c docs/verification/gd35/runtime.sha256
make verify-filc-policy
make -j6 verify-gd36
make -j6 verify-gd36-incremental
build/tests/gd36_derive > build/gd36/independent.cert
cmp build/gd36/independent.cert build/gd36/operand.cert
build/tests/gd36_check --conditional build/gd36/independent.cert
build/tests/gd36_check --instance build/gd36/independent.cert
build/tests/gd36_regress
~~~

Run these demands individually. The first evaluates the historical weak countermodels before opening any certificate and exits 75. The second first verifies the supplied derivation and prints unresolved premises. It exits 86 for a valid conditional proof. No current rule admits original-scope success. An invalid derivation must fail earlier.

~~~sh
build/tests/gd35_replay --demand
build/tests/gd36_check --production build/gd36/independent.cert
~~~

[Machine-readable output](status.tsv) is the exact conditional output. The [certificate](operand.cert) supplies proposed bounds, substitutions and derivation choices. The reader also runs gd32_check, gd35_descriptors and gd35_replay --resources against the prepared inputs. The instance mode additionally runs the independent GD35 pair reader, then reports both propositions. It does not instantiate GD36's symbolic environment with a reconstructed concrete heap. See [historical standalone instructions](../gd35/replay.md) and [original archive replay](../gd35/review.md).

## GD36/1 grammar

Use ASCII, one space between fields, canonical decimal unsigned integers, literal LF after each record and immediate EOF after end. The [reader](../../../verification/gd36/check.c) rejects missing, duplicate, out-of-order or excess data according to each block's grammar. Numeric limits on indices and coefficients govern proof syntax. Mathematical lengths and histories remain symbolic.

| Ordered block | Meaning and independent check |
|---|---|
| GD36/1 | Exact version |
| effects, support | One index and seven-bit bound in enumeration order for each nonzero carrier and value class. Close under every direct edge and constructor. Forbid escape and transient result supports |
| transport | Seven operation groups, four one-bit components each. Identity, inverse reconstruction or prefix preservation according to the affected stores |
| restrict | Four restrictions per transition in order. Three masks select frame, pre-edit capture and result projections. Cover all 22 columns, agree on overlaps, meet minimum domains and compare to the operation |
| family | Offsets 16 and 41 delimit the possible embedded update range on this ABI |
| origin | Thirteen distinct guard cases with path, origin, publication and fold. Optional-only results cannot feed the inner fold |
| merge | Three result cases with ordered left, operator and right parents, then selected payload term |
| nested | The tuple 5 4 3 identifies a survivor term, spelling event variable and reacquired backing term in the 508 rule. These integers have no physical significance |
| loan, partition | Require conserved shares and zero outside retention in the private graph. Check back, ahead and successful step coefficients over naturals |
| drops, end | Require cache, family, raw and body order, remaining continuation and exact termination |

The [24 negative controls](../../../verification/gd36/regress.c) require status 1, empty standard output, the intended assertion, correct file, admissible source-line syntax and exact stream termination. Ordinary modes and both refusals have separate status and stream checks. The generator and checker share vocabulary, types and reviewed source interpretation. Proof search and proposed masks have no acceptance authority. [Rule boundaries](architecture.md) apply even if two generated proofs are byte-identical.

## Review and probe archives

Extract either review into its own empty directory with tar -xzpf. From review36 run the following command once.

~~~sh
make -rR -j3 --output-sync=target -f replay.mk all
~~~

The parent must be writable. The replay creates separate run directories, checks the absence of shared writable fixtures, checks hashes and modes before and after and compares independently derived proof outputs. Use the source archive for recompilation. Hardware archives separately contain probes and expected results. From probes check payload.sha256, hardware.sha256 and runtime.sha256 with sha256sum -c and compare the sorted mode list with MODES. Prior generations in the kit retain their own identities. No external target observations are implied.
