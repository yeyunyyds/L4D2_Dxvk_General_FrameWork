# Source-semantic FG: native-camera-projected actor triage

No new runtime hook, DLL or source modification. This is a bounded
offline reader of already collected Studio Observer Schema15 and,
optionally, the same HostPlugins.zip model manifest. It does not
require any game installation or process access.

## Run

From the repository root, with Python 3.10 or newer:

    python scripts/semantic_projected_bone_triage.py "LDGF-Studio-Observer (2)(7).zip" --model-bundle "HostPlugins.zip" --output projected-bone-report.json

The script requires strict same-thread, consecutive COHORT RenderView
view IDs, 1..100 ms GetTickCount gap, verified CBaseHandle entry and
serial, exact model identity/body/LOD and unique same-view samples.
Only kind=0 BoneToWorld palettes with LOD0 and the native camera's
matched 1920x1200 (or other actual logged size) are ranked. The model
index is a *manifest match only*, not a loaded mesh or revision proof.
Unknown LOD, gaps, duplicate handles, missing cameras and mismatched
identity fail closed.

For each valid pair it projects bone origins with actual old/current
camera clips; A uses current bones in the old camera, B uses previous
bones in the old camera. The A/B difference is bone-origin motion in
native resolution pixels, not skin-surface coverage. A candidate
requires p95 >= 0.5 px and at least one visible bone origin above
0.5 px. A successful candidate only selects the next real-mesh
raster test; it can NEVER trigger generated-frame replacement.

## Real previously uploaded Schema15 analysis (December 8, 2026)

Against the actual uploaded LDGF-Studio-Observer (2)(7).zip and
HostPlugins.zip manifest: 48 views with camera evidence; 180 unique
time/LOD/model-index-qualified adjacent pairs, **zero** candidate
pairs above the 0.5-pixel bone-origin p95 threshold. Highest was
Smoker, p95 0.185661 native px in views 2->3 (31 ms). Charger in
views 3->4 measured p95 0.061056 px (47 ms).

Skips: nonzero LOD 118, manifest miss 235, view timing 52, bones
offscreen 10, invalid pose rows 23. These are screening categories,
not a complete accounting of all render records.

The independent real-mesh *surface* raster replay documented in
product-semantic-actor-motion-triage.md likewise found no positive
Spitter/Charger sample. Bone-origins cannot rule out rotational
surface motion, so this result does not prove semantic FG is useless.
It does mean there is no **qualified, visibly moving model-pixel
sample** from the current capture.

## Next step

Collect a bounded real combat / moving-survivor capture and rerun
this exact tool. For the top candidates, reuse the verified local
LDG1 geometry and perform pixel coverage/motion A/B with exact
source camera and LOD. Require visible model pixels, world depth,
accepted original Present and sound resource lifetimes before
enabling optional output. Keep existing FG untouched otherwise.

## P5 pre-capture qualification hardening (December 8, 2026)

The offline Schema15 triage now compares COHORT GetTickCount timestamps in
unsigned 32-bit arithmetic. A genuine 0xffffffff -> 0 rollover can
still produce a qualified 1..100 ms pair; zero-ms intervals and long
gaps remain rejected. Inputs outside unsigned 32-bit tick range fail
closed rather than being interpreted as frame intervals.

It also rejects duplicate native cameras and duplicate pose identities
within the same view/handle even when one duplicate has malformed
numeric, screen or palette fields. The rejection is independent of
which observation came first, avoiding a false candidate promoted from
a valid record alongside a corrupt record. Synthetic tests cover valid
rollover, zero/backward ticks, malformed-first and malformed-last
repetitions and out-of-domain ticks.

These changes only harden candidate selection. They are **not** a new
qualified visible-motion capture, do not certify native Present, and
do not authorize FG replacement or a release.

## P5 rotation-only triage (December 8, 2026)

The same strict Schema15 qualified pair now exposes a **separate**
`rotation_diagnostic_candidate` when the p95 change of the three
normalized bone-affine basis directions reaches 2 degrees. This can
identify plausible rotating skins whose bone origins barely move.
The check requires all basis vectors on all bones to be non-degenerate;
scale-only affine changes do not count as rotation. Because arbitrary
scaled/sheared bone transforms do not define a single physical angle,
these are **basis-direction hints**, not verified rigid rotations.

`rotation_only_diagnostic_candidates` is reported separately from
`positive_bone_origin_candidates`; the latter retains the original
>=0.5px requirement. Rotational hints are prioritized for later exact
LOD0 geometry raster replay but never pass the existing strict pixel
gate, certify model coverage or claim a quality win. Projection and
model geometry, actual world depth, native Present order and GPU
resource ownership remain mandatory downstream. Synthetic tests cover
90-degree stationary-origin rotation, scale-only changes, degenerate
basis matrices, wrong LOD and long view gaps. Old FG is untouched.

## P6: exact cached-model vertex projection reference (December 8, 2026)

`scripts/semantic_surface_vertex_probe.py` adds a portable offline reference
that validates an LDG1 binary against its entire SHA-256 digest, original
MDL/VVD/VTX source revision hashes, model checksum, full geometry bounds,
range indices and bone count. It selects indexed vertices of the observed
body-specific LOD0 submodels, excludes marked special/flex ranges, and
deterministically subsamples at most 20,000 vertices.

For a **previously verified** Schema15 same-handle consecutive kind=0 pair,
the caller supplies old/new BoneToWorld palettes plus corresponding actual
native camera clips. The reference composes each palette with the LDG1
cached inverse-bind transforms (do not omit this step), skins original
vertices, then measures previous-camera previous-pose vs previous-camera
current-pose pixel displacement at exact native resolution. It preserves
camera-only separation, counts projectable vertices, and emits p95 and
fraction above 0.5 px. A stationary bone-origin with rotated attached
surface can therefore register a real **vertex** displacement.

The P6 result is deliberately `verified_LDG1_vertex_projection_only`, not
`real_local_derived_model_geometry_and_Schema15_pose` accepted by the
strict raster pixel gate. It does **not** certify triangle pixels,
alpha-tested coverage, world-depth occlusion, exact render visibility,
accepted native Present, or an FG quality win. Hints cannot authorize
output substitution. The module provides an isolated reference API;
automatic vetted-pair + mesh invocation and real pixel rasterization
remain separate tasks. Existing FG and main remain unchanged.

## P7 automated source-verified replay (December 8, 2026)

`scripts/semantic_schema15_vertex_replay.py` now joins a Schema15 Observer
log to the *user's own* `HostPlugins.zip` LDGFModels directory. It does
not inspect a running process or install hooks. Run from the repository root:

    python scripts/semantic_schema15_vertex_replay.py --observer "LDGF-Studio-Observer.zip" --model-bundle "HostPlugins.zip" --output "ldgf-p7-vertices.json"

The pipeline reuses the strict source-camera/handle/time/LOD0 qualifier;
reads only those approved adjacent poses and camera matrices; and checks
the model index, SHA-256 cache digest, checksum, bone count, exact source
revision hashes and LDG1 structure before computing skinned vertex motion.
The index is capped and duplicate identities are excluded. Corrupt cache
content fails closed, unsupported geometry is reported as a skip, and all
results explicitly forbid output promotion. A run with zero positive
results is useful evidence about the *captured sample*, not a broad proof
that the technique cannot improve frames.

This is a deterministic vertex-projection triage and does not yet rasterize
triangles or validate scene depth, final color, accepted native Present or
actual FG A/B quality. It does not claim the currently available previous
game capture has newly qualified motion. The next meaningful stage is
real sample replay followed by true per-pixel self-depth coverage on exact
opaque LOD0 triangles. Keep legacy FG as fallback.
