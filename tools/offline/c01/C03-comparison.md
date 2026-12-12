# C03 independent comparison of M's six C02 windows

Input and CLI pinned at 74878e4915e0d512c33303fd469d2f9193a64a55. Reproduce from that checkout with `python3 tools/offline/c02/replay.py tools/offline/c02/windows.jsonl`. S inspected the ordered events in each original JSON line to classify its first decision, then compared with the CLI output. Event positions below are one-based within each case.

All six use scope [fixture,c02-fixture-v1,1,7,2], source receipts [4,0,30,31] → [5,1,32,33] and owner [0,3,12,41] (Converter slot, incarnation, clone ID, copy fence). The previous ticket is [7,1,22,8,0,20,50]. Current tickets below follow [registration, device, swapchain, swapchain generation, image index, acquire ID, native frame].

| Case | First decision and current ticket | Independent evidence | M comparison |
|---|---|---|---|
| early-release | #5 decide, [7,1,22,8,1,21,51], admitted | #3 opens current window, #4 exact clone ready. #6–7 synthetic Submit/Present. #9 release, #10 reclaim attempt lacks final GPU read, so no recycling. | matches all six columns |
| legal-overlap | #5 decide, [7,1,22,8,1,21,51], admitted | Same open-window overlap. #9 release alone does not authorize #10 reclaim. #11 last GPU read permits #12 reclaim. #6–7 synthetic Submit/Present. | matches all six columns |
| current-host-order | #6 decide, [7,1,22,8,1,21,51], closed_window | #4 native Present closes the matching window before #5 clone readiness. Unused clone reclaimed #7. | matches all six columns |
| other-swapchain | #5 decide, [7,1,23,8,1,21,51], identity_conflict | Previous Acquire #1 belongs to swapchain 22, current Acquire #3 to 23. Ready clone at #4 cannot bridge that pair. Unused clone reclaimed #7. | matches all six columns |
| recreated | #5 decide, [7,1,22,9,1,21,51], identity_conflict | Same swapchain 22, previous generation 8, current generation 9. Host generation remains 2. Unused clone reclaimed #7. | matches all six columns |
| not-ready | #4 decide, [7,1,22,8,1,21,51], clone_not_ready | Current window open; clone arrives #6 after #5 native Present. Unused clone reclaimed #7. | matches all six columns |

CLI exit 0. Six decision/Submit/generated Present/release/final read/recycled tuples agree. In the four fallback cases the replay contains no generated Submit/Present, Layer release or final consumer read. Every event here is synthetic; actual visible output is unobserved for all six. The positive fixture assumes scene/UI identity. Accurate real swapchain binding, pixel semantics and readiness before its real window closes remain unverified.

[Input](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/blob/74878e4915e0d512c33303fd469d2f9193a64a55/tools/offline/c02/windows.jsonl) · [Existing CLI](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/blob/74878e4915e0d512c33303fd469d2f9193a64a55/tools/offline/c02/replay.py)
