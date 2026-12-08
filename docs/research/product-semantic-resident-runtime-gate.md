# Resident source-built runtime acceptance gate

5ec32ea CI 47971031193 passed the corrected extended uniform ABI, 24 full
legacy/source shader comparisons (348960 equal bytes), 12288 direct helper
projections, identity direct comparisons and Vulkan validation. No actual
ResidentFg runtime evidence yet.

Reuse the existing D3D9 backbuffer fixture instead of another standalone
shader test or downloadable diagnostic. The fixture used frame ID as command
UID for every call; now it supplies a monotonically increasing command
counter so the actual ordered capture gate can be exercised. Same rendered
geometry, real Present/backbuffer pixel checks and existing resource owner.
Source-build option in the existing build script consumes CI-generated SPIR-V.
No changes to game code, runtime observer, official FSR3, bridge or releases.

The existing incremental resident job adds a local Wine/llvmpipe execution
of the actual source-built ResidentFg with direct mode disabled/enabled,
8 frames each, motion fixture, Reset at 4, and a deliberately generic scene
boundary at frame 2. Expect 6 generated and 8 original Presents per run,
current UI/near pixels and moving texture midpoint verified by existing
backbuffer oracle; direct on frames 1,5,6,7 only, fallback on 2 (wrong capture
boundary) and 3 (previous ineligible), no generated frame at 0/4. The direct
gate is still only observed D3D correspondence, not native engine authority.
The CI executes a pinned official DXVK release verified by existing hash.
No distribution artifact; only job output. Runtime availability of Wine,
software Vulkan and the exact fixture, source-build/link and actual pixel
results remain pending until this job completes. If fixture fails, diagnose
the failure rather than advancing or claiming native runtime success.
