# C15 input handoff

Use the default-off [LDGF] C15InputPreflight key in hostplugin.ini. Existing producer pilots keep their own switches. The observer adds no native query. Only the private converter slot assigned during this callback is considered.

| Output | Callback source and earliest availability |
| --- | --- |
| device_id, generation, uid | Host state and the primary BeforePresent event. The queried native device is compared internally. |
| exact, color_bound, epoch, serial | queryExact followed by attachNativeTicket in this BeforePresent. Two full ticket identities are compared in memory. No raw handles are printed. |
| prior, f7_pair | probeBeforePresent, after adjacent source and ticket checks. |
| slot, depth_input, gpu_ordered | Same callback's successful private converter submission and its retained pair. UINT32_MAX denotes no slot. Input depth and queue order do not certify converted output or registered depth. |
| color_complete | Bound private pre/final color receipt. Final copy queues in BeforePresent. The current Host first collects the successful source and polls its color EVENT through afterPresent / collectReady. |
| authenticated_motion, independent_ui, clone_waits | Unknown at this observation point. Neither camera-only input nor a private slot supplies this proof. The existing Host services cloned output in AfterPresent. World phase, tone map, pre-HUD and independent same-frame UI remain uncertified. |

Reproduce the synthetic rejection rows from the repository root:
`c++ -std=c++17 tests/c15_host_preflight.cpp -o /tmp/c15-test && /tmp/c15-test`.

Example (synthetic, no game or Layer receipt): with device=1, generation=4, epoch=1, UID=9, current serial=14, prior=13 and matching Acquire=2, a private slot with queued depth input still returns `color_completion_unknown` when the bound color receipt has no completed EVENT. Source authentication and clone wait evidence remain missing even if the synthetic color-completion bit is set.
