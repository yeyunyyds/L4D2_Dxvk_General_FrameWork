# Schema15 adjacent-actor motion triage (diagnostic only)

The existing Schema15 COHORT evidence proves bounded, same-process
RenderView observations with verified raw CBaseHandle entry and serial.
It is **not** an accepted native Present identity.

`scripts/semantic_handle_cohort.py` now emits up to twelve LOD0
model/handle/view pairs and six nonzero-LOD pairs. Changed-bone counts,
maximum matrix-element change and maximum translation change are
computed from matching complete finite palettes. To avoid treating a
one-second pause as ordinary FG motion, ranked candidates require a
positive GetTickCount interval of at most 100 ms. Zero-ms pairs may
be valid fast frames but cannot be time-qualified by this coarse clock;
long pauses are preserved as identity evidence but not promoted.
Model checksum,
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

## Real Schema15 sample findings

On the uploaded 2026-12-08 Schema15 Observer capture, the first two
COHORT views were 1000 ms apart, unlike the usual 15/16/31 ms
intervals. Thus the first view pair is not a valid ordinary-FG
comparison. A model-pixel replay using the actual uploaded
HostPlugins/LDGFModels cache and exact view3-to-view4 pair found:

* Spitter checksum `6a9ebbf7`: 48 self-depth-covered pixels
  at 480x300, 0.22977 native-resolution px bone residual p95,
  zero fraction of coverage above 0.5 native px.
* Charger checksum `c51c3376`: 47 self-depth-covered pixels
  at 480x300, 0.10140 native-resolution px bone residual p95,
  zero fraction above 0.5 native px.

Both fail the project's >=100 covered-pixel minimum and >=0.5-px p95
threshold; these runs are a **negative** visual-qualification result.
They are NOT generated frame comparisons, and still lack real
world-depth/Present certification and any FG output substitution.

The next capture should deliberately include *on-screen, actively
moving* special infected or survivors at a supported exact model LOD
during a continuous known-performance period. After acquiring that
evidence, validate model coverage and screen-pixel residual on
same-input source frames before implementing experimental output.
