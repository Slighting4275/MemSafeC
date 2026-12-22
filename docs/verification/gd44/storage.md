# X · GD44 storage and preservation

[Permanent policy](../../STORAGE.md) · [GD43 recovery and qualification](../gd43/qualification/storage.md) · [GD44 attempts](qualification.tsv) · [Reproduction](reproduction.md)

## Entry

Opening at 13:50:05 UTC on 22 December 2026. All values are bytes unless specified. The project, TMPDIR and private evidence share the compressed Btrfs root. Separate noexec tmpfs had 16,437,796,864 available of 16,594,321,408. Root capacity 1,023,116,574,720, used 898,070,507,520 and available 107,123,970,048. Physical usage 897,533,636,608 of 973,723,402,240 allocated. Unallocated 49,393,172,480. Single data occupied 864,384,839,680 of 922,116,685,824. DUP metadata occupied 16,574,234,624 of 25,769,803,776 logical. Global reserve 536,870,912 fully held. No exclusive operation, device error or 10-second PSI pressure.

The same targeted disjoint project roots totaled 548,263,911,424 reported allocation at entry. GD32 validation accounted for 260,002,230,272, GD34 evidence 222,914,101,248, GD37 evidence 32,318,959,616 and its separate retrospective 13,877,706,752. The sealed GD43 campaign occupied 2,524,790,784. No full home rescan. Reported blocks may include shared or compressed files. Per-group and detailed balance figures remain unknown. The block-group-tree limitation still precludes using the historical list-chunks result. No privileged operations or filesystem maintenance.

## Supervision

GD43 peak 11,786,551,296 gave twice the comparable burden rounded up to 22 GiB. The maximum of 64, 48 and 22 plus the additional two for concurrency kept the reserve at 66 GiB. The separate reaction margin is 1 GiB. Added 2 GiB for the pilot and proof evidence to the original 28 GiB forecast. The full 30 GiB probes therefore needed 97 GiB. Six full probes passed. The four later remaining-work probes used 26, 25, 25 and 21 GiB after more than 4, 5, 5 and 9 GiB respectively were already occupied from the original allowance. Each operation also passed its individual budget check. The 105 and 115 GiB preferences did not replace guard admission.

At 46 GiB device-unallocated the below-50 warning remained active. Keep 4 GiB charged metadata headroom, forecast plus reaction space within existing charged data, no further allocation, all device counters clear, full reserve, no exclusive operation and recent some PSI below 10 percent. Preserve the burst, drain and sampling limits. Nominal 100 ms monitoring with 250 ms ceiling and supplementary readings every five seconds with six-second limit. The GD43 guard SHA-256 was b64ff0df03a2e794761f619ef2c8df424b76b9db041bd767743a4c75136e3a2a. Rebuilt and tested before switching to the GD44 guard 390eeda1e5b40aaa39b34901546206732e0dc3af9aa08b11dfcad43b8f6d0516.

|Idle UTC observation|Metadata may-use before|During|Later reading after drain|
|---|---:|---:|---:|
|15:00|670,957,568|8,183,087,104|596,803,584|
|16:00|676,200,448|7,197,032,448|1,033,076,736|
|17:00|890,372,096|5,721,423,872|662,437,888|

At 17:00:11 occupied, may-use, pinned and reserved charges alone left at most 3,252,535,296 logical metadata room. A separate build was visible. Its share of measured pressure is unknown. Left qualification idle for these intervals, including a pause between compact creation and audit. Rechecked pressure and admission before continuing. At 17:01:33 the guard admitted 21 GiB remaining with 96,627,847,168 available. These idle observations are separate from supervised refusals or interruptions. No time limit changed.

## Completion and closing condition

All six restored replays passed before any disposal. Retirement covered only new GD44 scratch that had been verified and whose evidence was already retained. The inventory listed 152,632 entries and checked all 272 Wine link names and targets without following them. Seven guarded groups ran in sequence: trials, pilot data, stage, reviews, subjects, build and lists. Each had a 2 GiB budget, child exit 0, no stop and complete cleanup. The retention seals verified again afterwards.

|Measurement|17:13:54 UTC, before retirement|17:16:05 UTC, closing|
|---|---:|---:|
|Root available|95,534,403,584|104,665,407,488|
|Root used|910,039,429,120|900,556,136,448|
|Single data used of 922,116,685,824|875,974,406,144|866,843,402,240|
|DUP metadata used of 25,769,803,776|16,763,912,192|16,587,767,808|
|Device unallocated|49,393,172,480|49,393,172,480|

The retired paths' reported allocation totaled 38,450,102,272. Single data use fell by 9,131,003,904. The difference reflects compressed and shared extents, so the reported total does not measure physical recovery. At closing the 536,870,912-byte global reserve was fully held and unused. All five device error counters were zero, and no exclusive operation was running. PSI some avg10 was 0.03 and full avg10 was 0.03. The tmpfs had 16,432,480,256 available. Allocated space was 973,723,402,240. The below-50 GiB unallocated warning remains active.

The closing inventory ran under a 1 GiB guard at 17:16:37. It exited 0 with empty stderr and complete cleanup, and the guard's final available reading was 104,665,788,416. The targeted roots totaled 550,792,679,424, compared with 548,263,911,424 at entry. The increase of 2,528,768,000 is the retained GD44 evidence parent, the new implementation worktree and its worktree registration.

The [attempt register](qualification.tsv) contains 253 supervised attempts. None was refused, stopped by the guard or ended by a signal, and every attempt drained with complete cleanup. The 17 nonzero child statuses are all expected classifications. Seven are the original GD43 demand's 86. Five are Make's status 2 for the release and legacy workflows and the pilot policy check. Four are deliberate rejections or runner status 1. One is the pilot dry run, which earns no qualification credit. The idle burst readings above are separate observations. GD44 did no historical cleanup, deduplication or balance, and GD43's interrupted Group B remains closed.
