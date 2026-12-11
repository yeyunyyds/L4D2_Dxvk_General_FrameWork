# Independent F7 two-owner GPU scene-only conversion experiment

Base field evidence is `LDGFHost(20261211-094203).log`: 24/24 consecutive
F7->primary Present matches, 3/3 fenced private RGBA16F + D24S8 copies,
and 17/17 depth-agreeing sparse rigid-camera correspondences on frame 2->3.

## This branch

- Opt-in `F7SceneGpuConvert=1` in research-only `hostplugin.ini`.
- Holds one previous fenced private Color+Depth snapshot until next
  strictly-adjacent F7 capture, temporarily holds one current snapshot.
- Calls explicit `Converter::runSceneOnly(previous,current,worldToScreen)`.
  Existing Vulkan shader converts both full-size private depth images into
  two R32F images and generates a private RG32F camera-rigid motion
  candidate; no Present backbuffer image is supplied or aliased.
- Compute fence is waited before retiring previous image or converter.
  After next successful Primary Present the current image may become
  previous; after the third Present all private owners are retired.
- Reset / Destroy / submit timeout fail closed, and never destroy images
  while a converter fence might still read them.
- Production LDB/DXVK, FSR3 SDK, HUD/overlay and generated Present untouched.

## Acceptance

Windows x64 Host CI compile and existing F7 x86 producer + CPU tests must pass.
Field log is necessary for **actual** GPU success:
3 GPU copies, two `LDGF_F7_SCENE_GPU_CONVERT ... gpu_fenced=1`,
three paired Presents, one `SCENE_COMPLETE`, no
`SCENE_REFUSED` or `SCENE_QUARANTINE`.

This is not a verified FSR3 input contract: private output readback and
pixel validation are IMPLEMENTED but not yet successfully observed in game;
no SDK input lease is published. Dynamic-entity velocity, world/HUD
separation, disocclusion and real presentation cadence remain open.

## Multi-node one-session field coverage

The scene converter now copies matching 25 x 8x8 tiles (19,200 bytes)
from *private* converted R32F depth and RG32F motion in one extra
fenced GPU submission per converted pair, so it can correlate the
generated depth values with the same captured raw D24 pixels and
check finite motion. This is a pixel-content test, NOT world scene,
dynamic motion, HUD or SDK lease certification.

Packaged `analyze_one_run.py` combines independent acceptance
checks and fail-closed receipts into one structured JSON report.
Test the parser in CI; actual GPU acceptance requires a real Host log.

## Field regression and corrective action (2026-12-11 10:16:33)

Observed `LDGFHost(20261211-101633).log`: 24/24 valid F7 stage/Present
receipts, frame 1 GPU copy (3.254 ms), 1,600 nontrivial D24 pixels, and
`LDGF_F7_SCENE_HOLD seq=1 gpu_owners=1`. No subsequent GPU copy,
`LDGF_F7_ADJACENT_PRESENT`, conversion, sample, or completion.

Root cause in `host.cpp`: the legacy after-capture guard treated any
`f7PrivateSnapshot` as a failure and set `f7CopyDisabled`, while the
adjacency gate's `captured()` required that same pointer to be null.
The new scene-only mode MUST retain the private owner until a confirmed
primary Present, so the two legacy guards deadlocked progress after the
first valid GPU copy. There was no evidence that a second Vulkan copy
was attempted or failed.

Correction: discriminate an expected, fenced scene snapshot held for the
current serial from an unexpected live owner. Register the adjacent
Present receipt while the owner is held, so AfterPresent may transfer
ownership into the previous slot and arm the next strictly adjacent
capture. An explicit `LDGF_F7_SCENE_AWAIT_PRESENT` receipt plus the
one-run analyzer's `retained_owner_present_armed` gate prevent this
silent stall being misclassified as a compute failure.

**Next real acceptance:** one map entry with early camera movement and
no F7 keypress, use the rebuilt combined CI artifact. The report must
show 3 held/armed/paired Presents, 3 fenced GPU copies, 2 scene-only GPU
conversions with 1,600 depth+motion output samples each, plus final
resource retirement. Do not infer field success from CI compilation.
