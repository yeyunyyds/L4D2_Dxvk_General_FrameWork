# Camera core and incremental CI — next product gate

User hardware evidence (Intel Arc B580, synthetic R32F, validation off, complete
two-resolution benchmark, 2026-12-07):
1920x1200 with history: baseline 82.0841 ms; no_stats 0.0973 ms;
depth_only 0.0397 ms; motion_only 0.0793 ms; sparse_stats 2.6638 ms.
1920x1080 with history: 73.6921 / 0.0819 / 0.0356 / 0.0719 / 2.3293 ms.
Sparse counters exactly matched 9000 and 8040 samples respectively.
The isolated test strongly supports removing global diagnostic statistics.
It does not establish end-to-end frame cost or exact hardware/driver cause.

`shaders/semantic_camera_core.comp` retains the measured no-statistics math
and the existing 80-byte push ABI, bindings 0/1/2/4, and previous-minus-current
pixel displacement. Removes diagnostic binding 3 and compare branch entirely.
RG32 motion is NOT substituted yet; RGBA32F retains separate validity bits.
Only conventional [0,1] depth encoding and same-size single-sample owned
resources are supported by the intended adapter. A zero vector is not evidence
of validity. Previous depth agreement is approximate, not proof of static
geometry; dynamic model regions and uncertain pixels must retain legacy fallback.
The standalone Vulkan fixture checks actual output with seven cases of
known affine offsets, no history, invalid/clear depth, previous-depth
mismatch, outside view and negative homogeneous W at a non-aligned extent.
CI checks SPIR-V contains no atomic instructions or runtime arrays.
No game or provider wiring here: existing Host Schema 10 and production GF
unchanged. Source-confirmed actual world-depth boundary, frame ownership and
native GPU resource lifetime still require runtime evidence. No new hooks.
 
CI now routes by git diff, with explicit dependency sets, full fallback for
unknown relevant code or unavailable base, manual full regression. Shared
headers route conservatively. Only selected module jobs run; shader artifact
handoffs are module-specific, camera-core and interval tests do not package
user downloads. Benchmark and replay only build selected Windows target.
Geometry/game tools packaged separately. Existing full test remains
available via workflow_dispatch. Routing tests run first. No release changes.
