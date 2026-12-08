# P3 verification — independent GPU execution and reuse of existing captures

P2/P3 commit 71d54b6 passed CI (47956991487). This commit adds executable validation, not another semantic abstraction or runtime hook. Source audit remains pinned to c6e36f8; current installed L4D2 phase authority still unverified.

## Actual GPU parity gate
The headless test dispatches the actual semantic_interval_mask.comp SPIR-V on a Vulkan compute queue with validation enabled, 37x19 non-aligned extent, RGBA32F input and R8_UINT output. Eight cases cover disabled categories, independent category switches, overlap, HDR, NaN/Inf, alpha-only and threshold effects. Readback is fixture-only; compares every byte against the existing independent CPU oracle. 5,624 pixel comparisons expected. Requires supported R8_UINT storage and shaderStorageImageExtendedFormats. Reuse existing Vulkan test utilities without changing the production renderer; both graphics and compute CI gates must pass. No local GPU benchmark or live capture evidence claimed.

## Existing GF capture reuse
Product main 3c28eeb [frame_generation.h 1419–1428](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/blob/3c28eeb2586204eb3d58b7e8a413647ce8ebfc3b/integration/ldb/frame_generation.h#L1419-L1428) saves frame-current, generated, previous, mask and optional before-ui PPM. [ResidentFg::save](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/blob/3c28eeb2586204eb3d58b7e8a413647ce8ebfc3b/tools/resident_frame_generator.h#L1304-L1370) uses default stride 3 and 8-bit RGB. Thus existing PPM triples can support sampled retrospective evidence but cannot prove exact native coverage, phase authority, full resolution or HDR parity. Viewmodel before/after resources exist in live capture but are not included in these debug exports.

New optional offline script:
python scripts/semantic_hud_capture_audit.py <existing frame-generation capture directory> --out hud-audit.json

It compares exact numeric-frame before-ui/current/generated PPM triples, reports changed-color candidates and residual generated/current differences in those pixels, and rejects mismatched/truncated pairs. This is not a HUD ground truth or objective visual-quality metric: post-HUD effects and mixed writes may be included, and valid interpolation can differ from current pixels. It does not change a file or game resource other than explicitly requested report. No actual user capture processed in this commit. The prior debug heuristic is never promoted to P1 authoritative evidence.

## Next gate
After GPU parity passes, validate a real same-frame exclusive color interval and its existing retained capture resource. If only existing PPM is available, use offline audit as a baseline, not as certification. Source-aligned world-depth/weapon/HUD boundaries still require independent installed-build evidence or authorized test instrumentation. Reuse existing capture flow rather than duplicate geometry. No new hooks, LDB, Observer, Host Schema 10 or FSR3 changes. Depth shader ablation not done here.
