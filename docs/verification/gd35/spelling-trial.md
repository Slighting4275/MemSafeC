# GD35 optional-copy trial

The failure was in an intermediate verification build based on merge `82ecc6573e7164ab8f294ea239770225cc3a59b1`. The merge by itself lacks the saved spelling field. The [trial manifest](spelling-trial.sha256) identifies the complete local change set (`pre.patch`), the one-line instrumentation (`old508.patch`), the original probe, the changed translation input and the captured streams. The local evidence bundle retains those inputs. The change set and raw logs remain outside the public tree.

The experiment used the pinned Fil-C 0.687 revision `36f07a2f8f8141b3488d7ca20a680fd629886eeb` on Linux 6.18.68-2-lts, x86_64, Intel Core Ultra 9 288V, with `-std=c23 -Wall -Wextra -Werror -O2 -g -fdebug-compilation-dir=.` and the normal verification include paths and objects. Immediately before the call at 508, the probe ran this observation-only statement.

~~~c
if(getenv("OLD508"))lookup35(&optional)->slots[j].spelling.line--;
~~~

| Invocation | Exit | Output | Diagnostic | Trap |
|---|---|---|---|---|
| Baseline, no injected fault | 0 | normal | native.err | None |
| OLD508=1, first | 0 | old508 | old508.err | None |
| OLD508=1, repeat | 0 | old508b | old508b.err | None |

The baseline and both altered executions produced identical streams. SC0029 belongs to the intentionally failed bindgen case in the paired observer. The unintended success was the observer accepting an earlier lifetime label. A separate rebuild reproduced both acceptances and both streams. Applying the fault before generating the historical subject caused Make to replace the edited file, so that attempt was discarded before execution. The subject comparison below guards this ordering.

For local reproduction use a fresh source extraction at the merge and set `TRIAL` to the retained trial bundle's absolute directory. Build the ordinary intermediate observer before changing its generated input.

~~~sh
(cd "$TRIAL" && sha256sum -c record.sha256)
git apply "$TRIAL/pre.patch"
make -j6 build/tests/gd35_observe
git apply "$TRIAL/old508.patch"
make -j6 build/tests/gd35_observe
cmp build/gd35/live/subject.inc "$TRIAL/subject.inc"
build/tests/gd35_observe >build/normal 2>build/native.err
OLD508=1 build/tests/gd35_observe >build/old508 2>build/old508.err
OLD508=1 build/tests/gd35_observe >build/old508b 2>build/old508b.err
cmp build/normal "$TRIAL/normal"
cmp build/native.err "$TRIAL/native.err"
cmp build/old508 "$TRIAL/old508"
cmp build/old508.err "$TRIAL/old508.err"
cmp build/old508b "$TRIAL/old508b"
cmp build/old508b.err "$TRIAL/old508b.err"
~~~

The [current regression](outputs.md) uses `--stale-copy` and expects exit 81 at 508. It does not require the historical bundle.
