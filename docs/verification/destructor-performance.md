# Cleanup measurements

e374243 versus 92aab3d. Three CPU times per implementation in ABBAAB order on the same inputs, Fil-C 0.687 release settings. CPU 3 except the shared projection subject on CPU 2. Values are median milliseconds with observed ranges. Builds were concurrent. Differences in frequency and load limit speed comparisons. The [previous measurements](call-performance.md) remain separate.

|Work|Parent|Candidate|
|---|---:|---:|
|50k initializations|24.305 (18.464–24.522)|18.312 (17.762–18.472)|
|50k ancestry extensions|15.616 (15.321–19.357)|12.336 (12.091–14.860)|
|50k blocks|374.799 (281.630–437.719)|292.069 (266.191–296.247)|
|50k functions|647.709 (560.620–690.563)|561.492 (484.023–626.145)|
|128 site copies|44.059 (39.030–50.898)|38.785 (33.568–48.642)|
|128 site joins|21.924 (19.122–24.932)|19.953 (17.770–24.628)|
|100 largest CFGs|1551.246 (1404–1720)|1382.008 (1255–1817)|
|16 projections|83.389 (82.898–92.319)|90.140 (83.993–90.834)|
|16-target stores|277.686 (275.994–302.705)|291.690 (272.877–292.410)|
|copied parents, final group|9.865 (9.805–10.797)|10.001 (9.233–10.377)|
|4-function 16-leaf ring|8.561 (8.560–8.636)|8.206 (8.042–8.426)|
|32-function 4-leaf ring|9.525 (9.473–9.610)|9.409 (9.208–9.419)|
|50k conditional guard decisions|1.145 (1.078–1.231)|1.203 (1.059–1.231)|
|5000 plans, 1 scope|8.890 (8.834–9.362)|8.986 (8.870–9.607)|
|4 scopes|12.161 (10.912–12.318)|12.341 (10.596–12.887)|
|16 scopes|23.823 (21.776–24.574)|24.209 (24.195–24.960)|
|64 scopes|69.882 (69.433–72.034)|66.533 (64.992–74.216)|
|50 frontend checks, 1 scope|95.907 (93.968–97.358)|98.347 (97.198–103.853)|
|50 checks, 4 scopes|252.587 (247.626–261.152)|257.382 (253.127–279.945)|
|50 checks, 16 scopes|2600.576 (2464–2608)|2588.742 (2555–2750)|
|3 checks, 64 scopes|4754.515 (4700–5027)|4778.838 (4736–4798)|

The final group combines nested by-value glue (depth capped at 16), a checked recursive helper reached by a destructor, conditional transfers, one defer and temporary argument per scope. It measures whole checking including parsing. The largest check is expensive in both versions. Three checks per sample at 64 limit runtime. The pilot reused a cell while a conditional owner could still read it. It was accepted by the parent and correctly rejected by the candidate. See overlap.sc and overlap-*.log. The reported runs use distinct cells throughout. No exclusion of successful timed repetitions.

Principal peak RSS was 41,984 versus 42,620 KiB. Nested peak was 165,756 versus 181,372 KiB. Exit actions remain 88 bytes and ScMirStmt grows from 248 to 256 bytes. The guard is constant time. Plan construction is linear in the deeper suffix with at most 88 bytes per selected or filtered registration plus arena overhead. Discovery takes at most R+1 scans of the owned edges for R records plus wrapper traversal. A drop visits by-value layout nodes and scans origin bits per selected lane, with additional target enumeration for indirect views. Export allocates one ScLoanRange per emitted occurrence. Stack depth follows layout depth. No persistent summary bit was added. Downstream conflict tests still depend on loan count and ancestry. No new cross-product of all holders is stored.

Borrow subjects (8/16/32 holders, 8/32/128 sites, depth 2/4/8, 2/8/32 blocks) used two sweeps per analysis. Including direct parent rows the modeled state payloads are 432, 2672 and 37344 bytes. In the ring experiment, widths 4, 8 and 16 at four functions took five rounds each, modeled summary bytes 672, 2624 and 7776, scratch 5120, 19200 and 55680. Candidate medians 1.077, 2.871 and 8.206 ms grow with the member image and output substitutions even at fixed iteration count. The 8-input 4-output case took eight rounds. The ring has no hidden drop, isolating the old recursive path. The previous increase from 4.192 to 6.138 ms concerned substitution work. These data do not isolate an individual instruction or justify weakening it. Raw runs and drivers are in replay (b/c, a/d, ra/rb and j/h respectively).
