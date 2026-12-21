# GD36 build and review record

## Table C · Rebuild scheduling

The reproduced state was a populated isolated build at 816f5e2ce0173539fd408f7c7c8276ead1ec77b3. First test a missing normal prerequisite, then a missing generated file, then overlapping edits. The two reported discrepancies reproduce with no edit in progress. A dry run with a hypothetical newer input kept the consumers up to date, while the pinned driver's fresh -MM output included the same input. The separate [earlier failure](../gd35/replay-validation.md) was a timing issue. At 21:58:58 the regression executable was installed. At 21:58:59 the matching live.c edit arrived after Make had evaluated the replay prerequisites. Both direct dependencies were already present. Neither of the newly corrected inputs changed in that invocation.

| Changed input | Required path | Before | At a51c8e4 | Permanent check |
|---|---|---|---|---|
| src/tools/bindgen.c | gd35/observe.c includes gd34/derive.c which includes tools/bindgen.c. Observe, control and orders share that unit | All three skipped | All three scheduled, including the direct header. The five related GD34 images also follow their included unit | Each populated target is queried with -q -W and must return 1 |
| src/front/token.h | gd35/descriptors.c includes bound.h which includes front/token.h | Descriptor skipped | Descriptor scheduled | Same positive scheduling requirement |
| Common headers, earlier grammar and test harness | Shared source chains into GD32, descriptors, replay and regression | [Initial audit](before.txt) found 22 unique missing GD35 target/input pairs in total | Normal prerequisites declared for the applicable consumers | [21 executable audits](dependencies.txt), including four GD36 executables |
| Generated subject and live headers | Copy and apply the GD35 edits to the extracted subject and event/physical inputs before consumer compilation | Separate from the two unscheduled source edits | Generated files remain explicit prerequisites | Clean, changed-time and absent-live-directory runs check the same decisions |

The [declarative repair](../../../verification/gd35.mk) leaves production compilation unchanged. The [C23 audit](../../../verification/gd36/dependencies.c) extracts the selected compile command, checks every translation unit with the pinned Fil-C preprocessing flags, normalizes project paths and compares to normal Make edges, excluding order-only prerequisites. For linked release objects it recomputes each source dependency and checks the intermediate preprocessing chain where applicable. A last-unit .d file naming a temporary output would miss earlier units. The [incremental target](../../../verification/gd36.mk) copies inputs, builds, hashes the GD35 and GD36 decisions, touches both inputs in that copy, rebuilds and checks the hashes, then removes the generated live directory from the build path and repeats. This checks decision equivalence rather than ELF identity. Keep source stable throughout a run.

The normal dependencies cover the inspected project inputs of the current pinned recipes. GNU Make timestamp semantics still apply. New command syntax, configurations, system headers and unrelated project targets are outside this audit. No wall-clock polling can make concurrent input edits safe.

## Table L · Retained regressions

| Family | Required distinction |
|---|---|
| Outer descriptor | Minimal 1/1, 41→42→43 edges. Input and output remain live at 584 even with no elements, before reads at 600 and 652. Success 8/8 and failure 7/7. Seven embedded observations revisit two destinations. J counts in GD34 are 62,61,60,59, original GD35 64,63,62,61 and follow-up 65,64,63,62 |
| Operand implication | Two successful and one failed guarded paste. Good31, Escape31, NoWrite31 and Stale31 denote mathematical judgments. Process exits are separate |
| Copy lifetime | Both [original reproductions](../gd35/spelling-trial.sha256) retained. Bind the actual source before capture and check its lifetime through use |
| Seven first-review items | Optional parent, unjustified generation, missing live format, substring diagnostics, pre-fix trial identity, observation terminology, repeated backing checks. Retain the [original findings and fixes](../gd35/replay-review.md) |
| Four second-review items | Prior retirement owner, reserved allocation identity, simultaneous generation and reached edge source at typed roles. Keep the three further probes separate, owner 1024, a retained byte of 8 and that byte with a substituted retirement |
| Identity and order | [Eight historical records](certificates.sha256), native and six forced initializer orders, 17 chronological refusals. Two legal relabelings of raw 8 to 777 and service 6 to 1023 remain positive |
| Controlled exits | 73 wrong hide union, 74 missing active input, 75 weaker implication, 76 missing outer destination, 77 duplicate embedded identity, 78 retained interior, 79 no write, 80 stale operand, 81 stale optional spelling, 82 incorrect occurrence or ancestry, 83 unsupported generation, 84 inconsistent finite history. GD36 uses 86 for an open production demand |

[All 29 negative certificate cases](../../../verification/gd35/regression.c#L120) retain exit 84 with the following first rejected rows. These numbers are record positions in the relevant fixture, independent of process exit codes.

| Set | Mutation and rejected operation |
|---|---|
| Original 1–5 | Wrong activation 4 enter, altered authority 14 store, conflicting loan 14 store, omitted partition 15 residual, wrong spelling event 17 query |
| Original 6–10 | Wrong source 21 source, absent source 21 source, wrong 508 parent 22 slot, wrong later parent 28 store, shortened descriptor edge 224 out |
| Original 11–15 | Truncated keep 225 closure, moved embedded field 222 out, spurious append event 1678 append, wrong backing event 1858 out, trailing record 2710 end |
| Lifecycle 1–6 | Substituted retirement 415 cut, retained interior 594 closure, combined edit 415 cut, three more substituted retirements 1262, 2029 and 2470 cut |
| Lifecycle 7–9 | Lost family source and two incorrect service sources, all 225 lifetime |
| Lifecycle 10–14 | Two prior-owner collisions 83 append, unreachable 999 source 81 lifetime, simultaneous events 40 edge, out-of-range owner 6 edge |

## Table M · Independent reviews

The 1.3.2 diagnosing-bugs investigation used preserved failing schedules, reduced mathematical countermodels, targeted dependency inspection, rechecks and permanent controls. The 1.3.2 code-review passes used separate read-only standards and specification reviewers at build, proof and final review. The following consolidates findings by consequence. Severity describes the risk to the claim reviewed.

| Perspective | Severity | Finding and correction | Recheck |
|---|---|---|---|
| Build standards | High | Direct checks alone could miss linked object inputs and GD32/GD34 chains. Recomputed the linked-unit inputs, added missing edges and stopped at order-only separators | Final audit passes |
| Build standards | Medium | Preserve selected build directory and policy, remove non-ISO helper assumptions and include four new policy commands | Strict build and policy pass |
| Build specification | High | Hypothetical edits alone could miss a generated-prerequisite or stale-decision regression. Added a physical clean and incremental experiment in a separate copy | See [validation](validation.md) |
| Initial specification | High | Equal positions cannot supply exclusive authority or live spellings. Added direct use closure and symbolic support, left production scope open | No unconditional inference admitted |
| Mathematical specification | High | Disconnected projections and unbound parent choices could lose the actual source. Require common terms, ordered merge parents, nested copy linkage, residual carrier closure and all j,k family cases | Rechecked within schema scope |
| Mathematical specification | Medium | Differentiate optional 504 from 523, inner from outer folds and failed scan from successful back edges. Require all thirteen guard pairs | Covered by independent replay and mutations |
| Mathematical standards | Medium | A rejection for the wrong reason could pass. Match file, line syntax, assertion, streams and status, including all positive modes | 24 controls and both demand contracts |
| Final standards | Low | Removed repeated masks, named branch indices and clarified the write-only loan comment | Reviewed again with the final dependency changes |
| Final specification | Scope | Service transport, production witness existence and indirect retirement remain prerequisites | No material issue left in the stated local result |
| Corrective standards | Low | Four adjacent cleanup calls repeat arguments. The existing values are consistent. Keep the deferred advisory to avoid cosmetic changes to qualified code | Unchanged |

Development failures, including the strict missing-field-initializer rejection in a draft use table and the incomplete dependency prototypes, remain in the private evidence. Explicit destinations and full input checks supersede them. They carry no qualification credit.
