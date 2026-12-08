# Product acceptance: improve actual FG, not just model evidence

## Current truth
The uploaded Schema14 in-game observer shows real raw client EHANDLEs and
moving bone matrices in consecutive RenderView scopes. It does NOT
show actual generated model pixels or a winning A/B comparison against
the current FG. Host schema 11 still used a 32-bit pointer hash as a
candidate pose key. The new Producer+Host contract fixes that identity
transport but does not change any shader, native depth or generated
pixel. No claimed performance win or VAC guarantee follows.

## This bounded branch update
* One existing LDB extension channel, no new hook or extra send:
  Type 2 / Version 1 carries the legacy pointer hash (diagnostics
  only); Type 3 / Version 2 carries the actual x86 CBaseHandle
  low12 entry and high20 serial observed after exact SHA / RTTI /
  memory code / vtable checks. Both are packed 104-byte header plus
  exactly 48 bytes per bone, at most 256 bones.
* Host uses only Type3 for its fixed-capacity 8-pose per-view
  history. Invalid entry/serial, malformed lengths, nonfinite
  matrices, stale frame, model checksum changes, repeated
  within-view ambiguous poses or recycled slot serial fail closed.
  Legacy pointer hash NEVER enters verified history, even when it
  numerically looks like a valid handle.
* The Host does NOT independently prove that a producer assertion
  reflects a native entity-list lease, valid loaded MDL/VVD/VTX
  byte-for-byte revision, exact original Present, positive
  per-pixel world-depth coverage or Vulkan fence lifetime.
  Host is still diagnostic_only and camera_only with certified=0.
* CI runs a strict Linux C++17 test and sanitizers for the wire and
  history, plus the existing Win32 Observer and x64 Host build.
  No new workflow job or benchmark binary.

## Actual A/B shipping gate
Compare **generated** frames from identical recorded original
input frames and timestamps; NEVER compare different live play
sessions as if the inputs were the same. Keep DXVK, bridge,
model packs, resolution, tickrate, FG multiplier, model settings,
HUD and viewmodel settings identical. Baseline A = previously
working FG, experimental B = semantic model-enhanced FG.
Do not enable B by default or infer improvement from log counts.

Use matched-source sequences covering infected leap/attack, moving
survivor arms/legs and faces, dynamic props, close occluders and
camera pans. Capture original frames plus A/B midpoint images and
a repeatable crop set around dynamic model boundaries. Track
ghosted limbs, missing pixels, double silhouettes, disocclusion
holes, HUD corruption and static-scene regressions. The baseline
must be visually unchanged for unsupported or unverified geometry.

For each same-input run record GPU timestamps, generated-frame
p50 and p95 cost, VRAM, memory growth, native frame drops,
Reset/map-change state, GPU-fence errors and crashes. Require
reproducible visible improvement on real moving models with
no novel severe artifacts or unacceptable p95 cost. No
positive A/B output => no product recommendation.

## Next source/implementation obligation
Host must first establish true ordered original Present/depth
and resource leases, and import exact MDL/VVD/VTX revision and
pose matrix space; only then can the existing semantic motion
vertex/fragment shaders and legacy-mask union be used for a
guarded optional **real frame-output** experiment. The currently
sampled Studio RenderView or opaque draw flag does not
independently prove any of these.
