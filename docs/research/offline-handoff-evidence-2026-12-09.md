# LDGF offline dual-plugin observation — 2026-12-09

Source: local user-supplied `LDGFHost.log` (1,392 lines), captured with the custom v1.3.6-derived LDB Host plugin adapter, Host schema 12, `sync_depth_pilot=0`.

## Evidence counted in the original log

| Host event | Count | Meaning |
|---|---:|---|
| `LDGF_FRAME_ENVELOPE kind=5` | 192 | All report `camera_view_match=1 correlation=0` |
| `LDGF_POSE_EHANDLE` | 111 | All `camera_envelope_associated=1` |
| Verified EHANDLE stored | 108 | Three additional observations report `stored=0` |
| `LDGF_POSE_LEGACY` | 273 | Pointer-hash/legacy observations must not enter authoritative motion history |
| `LDGF_POSE_PAIRS` | 42 | Host diagnostic temporal pairing summaries, **all** `certified=0` |
| Pairs with `moving_pairs>0` | 41 | Source-palette difference, not pixel-correct motion |
| `LDGF_DEPTH_MARKER` | 192 | All report `available=0` |
| Native rendering state | 1 device, generation 2 | Device reset recorded; final `frames=40200`, `rejected=0`, `orphan=0` |

The depth marker is an optional extension availability observation, not proof that Source or DXVK never creates a depth buffer. The synchronous depth pilot was explicitly off. Do **not** enable a potentially unsafe synchronous GPU copy simply to turn this counter green.

The 192 Camera/View marker pairs are **message correlations**, not engine-trusted Present-frame witnesses. A pose-handle witness doesn't authenticate a complete mesh, model revision, material, inverse bind space, depth visibility, or GPU submission ownership. As a result the above counts must not be used to enable FSR3 or RT.

## Follow-up implementation

1. `tools/host_extension/pose_candidate.h::addAssociated` now explicitly requires an observed Camera/Envelope association before inserting any EHANDLE pose into Host temporal history. The Host additionally checks that the current view association remains valid at Present. Legacy messages still receive diagnostics only. Regressed in `semantic_host_pose_wire_cases.cpp`.
2. `integration/semantic/pose_motion_admission.h` defines independently verifiable gates for valid pose/history, native frame, owned geometry revision, bind-space, actual world coverage, visible depth, Vulkan queue lease, and GPU lifetimes. A successful Host diagnostic temporal pair now logs `LDGF_MOTION_ADMISSION` with missing bits and `gpu_raster=0 fsr_dispatch=0`.
3. `integration/semantic/geometry_motion_reference.h` composes an actual cached Mesh vertex, weighted bones, inverse-bind normalization and current/previous camera projection into **a portable CPU numerical oracle**, with two-bone and invalid-input regression cases. The oracle is for validating a future Vulkan shader; it does not generate or present a full GPU image.
4. `scripts/analyze_ldgf_handoff.py` also reports depth markers, pose pairing and admission counters. The original log predates `LDGF_MOTION_ADMISSION`, so its absence there is expected.

## Next engineering target

Obtain **trusted** model geometry revision/ownership and native scene-pass identity; establish valid source depth and renderer queue/texture leases. Then use the existing vertex/skin motion oracle to validate the first private Vulkan motion raster texture. Only once the pixel mask, occlusion and synchronization are proven should FSR3 consume it. RT work can reuse geometry, but has independent material and BLAS/TLAS requirements.

Official LDB v1.3.7 and released GF remain unchanged. All new Host diagnostics default to observer-only.
