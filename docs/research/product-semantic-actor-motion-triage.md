# Schema15 adjacent-actor motion triage (diagnostic only)

The existing Schema15 COHORT evidence proves bounded, same-process
RenderView observations with verified raw CBaseHandle entry and serial.
It is **not** an accepted native Present identity.

`scripts/semantic_handle_cohort.py` now emits up to twelve LOD0
model/handle/view pairs and six nonzero-LOD pairs. Changed-bone counts,
maximum matrix-element change and maximum translation change are
computed from matching complete finite palettes. Model checksum,
body, skin, LOD, bone count and same-view identity are required to
agree; same-view duplicate handles, serial mismatches and revision
conflicts are excluded. No untrusted pointer hash is used.

Run on a locally captured Observer 0.2.5 log:

```powershell
python scripts/semantic_handle_cohort.py "LDGF-Studio-Observer.log" --kind 0
python scripts/semantic_handle_cohort.py "LDGF-Studio-Observer.log" --kind 2
```

These rankings are **unprojected palette-space priority hints only**.
A changed matrix may produce no on-screen pixel motion. A large
translation can be off-screen or hidden. Rotations may affect surface
pixels without translating bone origins. The two render paths must not
be conflated. Nonzero LOD is explicitly separate: the current cached
geometry is LOD0 only and must never be substituted for observed LOD1/3.

Next acceptance step: for the highest-ranked *real* LOD0 actor pair,
load the exact verified MDL/VVD/VTX revision and perform a matched-camera
per-pixel raster/occlusion replay. Apply the existing
`semantic_pixel_gate.py` **before** any GPU-generated frame A/B.
Do not declare visual benefit or enable output replacement from these
rankings. Native Present ordering, real world-depth validity and GPU
resource ownership still require independent proof. Old FG remains
the runtime fallback.

No runtime hook, binary, graphics dispatch or bridge code changed.
