# MemSafeC development storage policy

Applies to every milestone, correction, retrospective, independent review and qualification run, including work on older revisions. Keep local paths, logs and restricted evidence in a private directory outside Git.

## Before development

1. Start a dated storage report. Record the candidate revision, existing worktrees and storage roots, including scratch, caches and staging directories. Check each filesystem with `df -B1` and `findmnt`. On Btrfs also inspect `btrfs filesystem usage -b` for data and metadata pressure.
2. Inventory disjoint roots in a single `du -x -B1 --max-depth=2 -c` pass. Count hard links once. Separate Git, source, object and executable output, extracted builds, verification logs, diagnostics, replay and failed staging, distributions, review and hardware archives, caches and retained evidence. Report overlaps, unreadable paths and the largest directories. Distinguish reported file allocations from compressed physical bytes and shared extents. Use `btrfs filesystem du --raw -s` on specific candidates. Hash equality establishes identical content only.
3. Forecast the maximum **simultaneous** extra allocation, including compiler temporaries, independent builds, evidence, archive reconstruction, failed attempts and a retry allowance. Use the largest comparable observed peak. Document any footprint used as a proxy until measured. Do not count proposed cleanup as free space.
4. Keep the greater of **64 GiB**, **5% of filesystem capacity rounded up to GiB**, and **twice the largest comparable sampled phase increase rounded up to GiB** free. The 64 GiB starting floor allows roughly twice the recent 30 GiB campaign footprint. Raise it for other writers, metadata pressure, fast bursts or expensive failure recovery. Set `MEMSAFEC_RESERVE_GIB` to the higher whole-GiB value when needed. The guard enforces the first two minima even if the environment requests less.
5. Require the reserve plus the full phase budget plus at least **1 GiB** of reaction margin before launch. Recheck at every phase boundary and after failures. Defer work if storage cannot be measured reliably or the forecast does not fit. Seek more space or explicit cleanup approval. Never reduce tests, denominators, target coverage, evidence, isolation or timeouts to fit.

## Supervise long commands

Build from the policy checkout. The separate Make entry inherits the pinned Fil-C driver, strict C23 checks and project flags. Use the resulting absolute executable path from historical checkouts to leave their inputs untouched.

```sh
make -f verification/storage.mk storage-guard
make -f verification/storage.mk verify-storage-guard
mkdir -p -m 700 "$HOME/.local/state/memsafec-storage"
build/tests/storage_guard 1 "$HOME/.local/state/memsafec-storage/policy-001.log" make verify-filc-policy
```

Pass the additional budget in positive whole GiB, a **new absolute** log path in a private directory, then the foreground command and its arguments. Use a unique log per invocation. The example budgets one GiB for a policy check only. Standard output and error go to the private phase log. Preserve separate required streams through the existing evidence workflow. Supply the original command, inputs, statuses and timestamps in the run record.

The guard samples available space on the working filesystem every 250 ms and at command completion. Keep scratch, output and log on that filesystem. Check separately mounted temporary space independently. Allow extra headroom for writes between samples. The guard cannot enforce a quota, account for detached writers or distinguish unrelated changes in free space. Use foreground processes in the supervised group, no daemonization or mounts. Continue monitoring metadata and other filesystems during long campaigns.

A budget overrun, interrupted monitor or failed measurement stops the process group. Exit 125 indicates a guard refusal or error, or a command that itself returned 125. Inspect the log and require an intact completion record. The guard propagates ordinary command failures. A stopped or incomplete phase earns no qualification credit. Keep its diagnostics and resume from a stable revision after addressing the cause.

## Btrfs allocation and pressure

Keep the guard's `.pressure` sidecar with its log. On the local single-device Btrfs profile it measures filesystem and device capacity, single data, DUP metadata, physical system allocation, global reserve, writeability, replacement and missing state, five device error counters, the block group tree flag and current exclusive operation. The guard reads sysfs and Linux I/O PSI at the start, roughly every five seconds and at completion. The separate statvfs supervision continues at 250 ms. A non-Btrfs classification provides no Btrfs assurance.

Physical unallocated space is device capacity less allocated data, twice logical metadata and physical system allocation. **50 GiB unallocated** is a machine health target separate from the **64 GiB minimum available**. Used bytes and additional charges are reported separately. Charged space includes may-use, pinned, reserved, read-only and unusable bytes. A delayed allocation can reserve space before any lasting growth. The log reports wall-independent uptime, cumulative PSI microseconds, recent 10/60/300 second percentages and interval changes. Compare counters only on the same boot. PSI does not measure storage capacity.

These local admission limits protect a burst comparable to an allocation phase on this host. They are operational choices, with [measured cases](verification/gd40/storage.md), not universal filesystem limits.

* Require consistent accounting, supported profile and required telemetry, no device errors or competing exclusive operation, a fully held global reserve and at least 2 GiB logical metadata headroom after charges. Stop on counter regression, 2 GiB growth in occupied metadata between samples, or 2 GiB growth in charges with at most 4 GiB headroom. The larger threshold leaves a second burst of margin when capacity is tightening. Unknown required readings fail closed.
* Below target require at least 4 GiB charged metadata headroom, the remaining forecast plus 1 GiB in existing charged data headroom, no further loss of unallocated space and recent some PSI below 10%. This keeps the projected data load within existing allocation while reserving a second metadata burst and rejects sustained recent stalls. Review trends, contemporaneous writers and measurement quality before proceeding.
* Detailed balance progress and per-group utilization can be unavailable. Keep those unknown. An exclusive-operation check is narrower than balance telemetry. Never use all-zero group totals contradicting aggregate usage. The affected list-chunks version is unsuitable for this machine. No routine privilege elevation, balance, metadata parsing or historical cleanup is required.

On a stop retain the failed status, pressure sidecar and child diagnostics. Wait for charges to drain and investigate the workload before restarting incomplete checks. Record any scheduling change and preserve the original deadlines. A stopped command earns no pass.

## Evidence and automatic scratch cleanup

- Use the minimum necessary worktrees. Run independent extractions sequentially where comparisons permit. Each must start in a fresh root with checked file modes, independent writable fixtures, and no shared mutable objects, caches or outputs. Never reuse a completed build as another subject. Keep all required raw inputs until every comparison, independent reconstruction, replay and post-replay integrity check has finished.
- Place **only newly generated, disposable** files under the fresh private directory provided in `MEMSAFEC_SCRATCH`. The guard does not redirect ordinary build paths or TMPDIR. Explicitly direct disposable steps there. Never move existing material into it. Keep Git trees, retained artifacts, reports, diagnostic history and required original bytes outside scratch. Use only trusted workflows with no other writers.
- After all required comparisons pass, retain and verify evidence outside scratch. The final successful recipe may then create an empty regular file named `.evidence-retained` in that scratch root. For a Make recipe use `touch "$${MEMSAFEC_SCRATCH:?}/.evidence-retained"` as its last step. The marker is an explicit attestation by the workflow. The guard cannot judge the mathematical evidence. For standalone multi-step work wrap the entire verified sequence in a declarative Make target.
- On successful return and log synchronization, the guard removes its own empty directory or the marked disposable tree. It checks the root identity, refuses nested .git entries, special files, multiple links to a file and other devices, and never follows symlinks. Failures, missing attestations on nonempty scratch and identity changes require inspection. A filesystem error during removal can leave partial scratch. Preserve the phase log and any remaining files. No cleanup command accepts an existing directory.
- Retain one verified canonical copy of identical new archives when the evidence contract allows. Preserve independent generation records, hashes, payload and mode inventories and replay results. Reuse verified immutable inputs only where allowed. Consider Btrfs copy-on-write sharing for immutable data. Avoid hard links to writable fixtures. Losslessly compress eligible new logs and raw data and verify round trips. Keep required original encodings, failure evidence and privacy controls intact.

## Existing material

Never automatically delete, rewrite, deduplicate, compress, prune or repurpose historical files, Git data, worktrees, fixtures, archives, proofs, certificates, evidence, diagnostics or uncommitted changes. Present a categorized proposal listing exact paths, sizes, exclusive-space estimates, purpose, dependencies, recovery procedure, retained copies and hashes. Wait for **explicit approval for those paths and that method**. Recheck identities, mode, ownership, dependencies and isolation immediately before action. Skip changed entries. Record before and after measurements and verify retained evidence. A clean Git status cannot establish that ignored files are expendable.

## Supervision and evidence from GD41

The Linux supervisor becomes a child subreaper before launch. It waits for the foreground process and all adopted descendants. It samples available space on a nominal 100 ms cycle, checks for gaps over 250 ms and rejects supplementary measurements older than six seconds during supervision. A missed deadline can be detected only on resumption. The guard cannot prevent writes while it is descheduled. Maintain the reserve and reaction allowance. Check the post-reap sample, child status, signal, drain and guard status separately.

For separate output capture, put `--capture` immediately after the new absolute log path. Preserve that path and its pressure, stdout and stderr sidecars. A path substitution, interrupted command, lost telemetry or failed drain invalidates the attempt. Use a new location and run the whole affected command again after preflight. See the [attempt procedure](verification/gd41/preflight.md) and [historical reconciliation](verification/gd41/stops.md). Never promote late output from a stopped process.

## Sampling boundaries from GD42

For this host keep `MEMSAFEC_RESERVE_GIB=66` or a higher calculated reserve. Include the additional GiB of reaction margin at admission. Start measuring before the initial space reading. Recheck before fork, bracket each space sample and include time spent waiting on the final supplementary reading. A late observation invalidates the attempt even if the child exited zero. [Timing controls](verification/gd42/stops.md#gd42-timing-correction) cover setup, the final sample and the interval across two polls.

Below the device health target, further chunk allocation during a phase requires a stop. Reassess the new allocation, headroom, pressure, errors and operation state before retry. Keep partial evidence separate. Verify the original archive and immutable extraction before restarting a failed replay with fresh writable copies. See [the GD42 register](verification/gd42/storage.md).

## Mandatory opening and closing report

| Field | Opening | Closing |
|---|---|---|
| Filesystems and project | Capacity, used, available, category totals, largest roots, exclusions | Same scope, final free bytes and changes |
| Peak additional storage | Forecast, calibration source, floor, budget and margin | Minimum sampled free bytes, start minus minimum, sampling gaps and concurrent writes |
| Temporary storage | Disposable paths and retention conditions | Allocations retired, actual free-space change and incomplete scratch |
| Permanent storage | Evidence and archive allowance | Added paths, reported allocation, measured physical cost if available |
| Potential recovery | Itemized estimates and approval status | Remaining candidates, actual recovery, approvals and unresolved risks |
| Verification | Required independent runs and evidence | Results, interruptions, retries, evidence locations and pending checks |

Report a sampled high-water mark as an estimate. Across phases compare each minimum with milestone opening free space. Never sum overlapping peaks. Reconcile file-level allocation with filesystem-wide changes and disclose unknowns.
