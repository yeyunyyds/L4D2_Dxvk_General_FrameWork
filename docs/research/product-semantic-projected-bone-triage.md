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
