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
3 GPU copies, two `LDGF_F7_SCENE_GPU_CONVERT ... shader_fenced=1`,
three paired Presents, one `SCENE_COMPLETE`, no
`SCENE_REFUSED` or `SCENE_QUARANTINE`.

This is not a verified FSR3 input contract: the shader output is private
and is not yet read back, pixel-validated, or published as an SDK input
lease. Dynamic-entity velocity, world/HUD separation, disocclusion and
real presentation cadence remain open.

## Multi-node one-session field coverage

The scene converter now copies matching 25 x 8x8 tiles (19,200 bytes)
from *private* converted R32F depth and RG32F motion in one extra
fenced GPU submission per converted pair, so it can correlate the
generated depth values with the same captured raw D24 pixels and
check finite motion. This is a pixel-content test, NOT world scene,
dynamic motion, HUD or SDK lease certification.

Packaged `Analyze-F7-One-Run.py` combines 11 separate acceptance
checks and fail-closed receipts into one structured JSON report.
Test the parser in CI; actual GPU acceptance requires a real Host log.
