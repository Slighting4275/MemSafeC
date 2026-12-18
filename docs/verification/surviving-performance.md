# Surviving effects measurements

92aab3d versus 833a041. Same Fil-C release flags, interleaved ABBAAB order, CPU 3 except shared projection on CPU 2. Medians and ranges of three process CPU times in ms. Build and verification activity overlapped some measurements. Compare with the separate [previous campaign](destructor-performance.md). No significance claim.

|Work|Parent|Candidate|
|---|---:|---:|
|50k initializations|10.865 (10.850–14.878)|14.948 (10.425–15.032)|
|50k ancestry extensions|7.732 (7.656–10.261)|9.749 (7.265–12.600)|
|50k block transfers|172.848 (172.490–186.749)|169.386 (168.514–173.431)|
|50k analyses|311.741 (310.739–327.193)|330.699 (321.966–336.471)|
|128-site copies|24.208 (21.544–27.468)|22.462 (22.344–23.229)|
|128-site joins|11.276 (11.064–12.741)|10.851 (10.800–11.024)|
|100 largest analyses|817.714 (793.329–823.749)|731.064 (730.883–735.897)|
|Copied parent, last group|5.332 (5.152–5.346)|5.131 (5.128–5.367)|
|16-level projection|44.560 (44.152–44.881)|43.785 (43.737–43.910)|
|16-target store|151.746 (151.488–155.027)|152.002 (151.765–152.120)|
|50k guards|0.549 (0.530–0.550)|0.551 (0.535–0.562)|
|5k plans, depth 64|37.488 (37.379–40.420)|37.894 (37.060–42.821)|
|3 complete checks, depth 64|2669.377 (2653.468–2710.947)|3100.410 (2909.334–3145.382)|
|Recursive ring, width 4|0.791 (0.776–0.962)|2.831 (2.700–2.898)|
|Recursive ring, width 8|2.190 (2.145–2.209)|16.157 (15.937–16.194)|
|Recursive ring, width 16|6.527 (6.524–6.565)|104.715 (104.602–105.523)|

The 4-function ring has two outputs and four value arguments. All three widths still take five rounds, with the same modeled base summary/scratch payloads 672/5120, 2624/19200 and 7776/55680 bytes. The 16-leaf case still yields 576 returns and 8640 extra alternatives. There is no destructor in the ring. The new shared writer trigger visits peer lanes even when an active source replaced the member marker. For I inputs, P outputs, E effect lanes, W bitset words and K caller origins, a closure pass per substituted row can cost O(I(PW + E(W + K²))). Each growing pass adds a bit. Ordinary function analysis is much less affected. A separate local experiment skipped unions already contained in the active set. Two paired runs during concurrent validation fell from 182.280 and 182.096 to 163.333 and 162.517 ms. This still visits the lane product and would require another bound on bitset sizes plus renewed source admission. It is excluded from production. The raw comparison and fast.inc are retained. A compact index of shared actual lanes remains an optimization opportunity.

|New candidate workload|4|16|64|
|---|---:|---:|---:|
|5k reverse CFG queries|0.385 (0.381–0.474)|6.004 (5.991–6.021)|100.965 (100.914–101.102)|
|50k full mutation scans|2.111 (1.824–2.271)|7.302 (7.287–7.320)|26.665 (26.652–27.450)|
|50k weak output updates|3.443 (3.435–3.451)|12.809 (12.808–12.812)|55.045 (55.037–57.362)|

The reverse chain visits entry then descending ids down to a final killing return. It takes B−1 growing passes or fewer and a quiet pass. CFG search costs O(B(B+edges)) with three B-byte Boolean arrays including caller facts. Validation of nearest same-block copies can additionally scan quadratically in statement count per candidate lane. Mutation recording scans I inputs and stores a lazy row of 8W bytes plus 2I selector bytes per writing summary, alongside the 104-byte fixed summary descriptor. Weak application scans K targets plus word unions and reuses call scratch. No global cell-by-cell must matrix. New workload peak 38,736 KiB.

Principal peak RSS 40,728 versus 40,548 KiB. Nested peaks 193,172 versus 193,824 KiB across three runs, individual candidate readings 160040, 168360, 193824. This does not establish a general RSS reduction. Nested checks combine construction, temporary planning, region analysis and demand export. The 88-byte exit action and 24-byte exported range are unchanged. The range uses padding for selector and write bit. Disjoint CALL and DROP pointer storage decreases each MIR statement from 256 to 248 bytes. Existing per-occurrence demand nodes are reused, without a second mutation list. The 8/32/128-site scaling subjects retain two sweeps and modeled payloads 432/2672/37344 including direct parent rows. Replay files b/c, a/d, j/h, ra/rb and sp retain raw measurements and the drivers are alongside them.
