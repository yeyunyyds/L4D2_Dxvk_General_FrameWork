# C15 source evidence review

Run from a repository checkout containing commit a40b19965d94473b629723bae962e2f24f0a0fce:

    python3 tools/offline/c15/check_sources.py --check

The CLI reads committed public reports with git show, emits one JSON object per candidate and checks the conflict columns against expected.json. Empty expectation lists mean insufficient evidence in all columns. Success of --check means expected refusals reproduced. The original archives are unnecessary.

The HDR report preserves floating-point values above one and nonconstant depth for a SetRenderTarget snapshot. A near-viewmodel boundary and nonconstant depth support analysis of that snapshot; they do not identify the game's final tone-map operator, establish a true-world/pre-HUD draw boundary, or register those images to the requested native frame pair. Clamping is an explicit hypothetical negative, not a claim that the archive clipped its floats.

The turn series includes same-frame matrix selection and measured reprojection on static scene pixels. This supports a historical camera candidate. Native-pair calibration and object-relative motion still require independent evidence. Stale-depth substitutes the preceding sample within this same published run. Original archive frame numbers in this negative serve as local serials, not Host serial receipts. Black/white replay and final-minus-pre are synthetic claims of UI origin. A matching difference or replay result needs a separately written, safely read UI resource for the same source frame. The legal-overlap Acquire is explicitly synthetic in windows.jsonl.

For a later independent review, pass --input normalized.jsonl. Each line has case, origin and source strings, an optional target frame object (session/build/device/generation/epoch/serial/present_uid), and evidence keyed by the SourceProof fields named in the CLI. Each item may carry its own frame, method, hdr_max and observation. For example:

    {"case":"depth mismatch","origin":"synthetic","source":"example","frame":{"serial":5},"evidence":{"sceneDepthMatchesFrame":{"frame":{"serial":4}}}}

This is an offline review format, not a Host logging interface. A known contradiction takes priority in first_reason; within each category columns follow the order in FIELDS. Missing assertions or unchecked positive claims remain insufficient. This version has no authenticated positive reference set or admission path. Provider queue synchronization, lease, opt-in, Submit and display are outside its scope. M's eventual field mapping must identify which records support each observation and preserve the distinction between actual, historical and synthetic inputs.

[SourceProof](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/blob/a40b19965d94473b629723bae962e2f24f0a0fce/tools/host_extension/fsr_asteria_v2_provider.h#L42) · [HDR capture summary](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/blob/a40b19965d94473b629723bae962e2f24f0a0fce/research/ldb-hdr-user-capture-validation.json) · [Camera series](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/blob/a40b19965d94473b629723bae962e2f24f0a0fce/research/capture-series-user-validation.json) · [Synthetic windows](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/blob/a40b19965d94473b629723bae962e2f24f0a0fce/tools/offline/c02/windows.jsonl)
