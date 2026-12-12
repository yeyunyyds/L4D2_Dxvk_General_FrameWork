# LDGF private official FidelityFX FSR3 dispatch pilot
12 December 2026 (UTC) · branch: `research/ldgf-f7-private-sdk-dispatch`

## Ground truth: user field log 20261212-011254

- 24 consecutive Stage/Present pairs authenticated as *matching transport receipts*;
  native postscene GPU stage remains **semantically unauthenticated**.
- Fenced private HDR16F+D24S8 source capture: exactly 3/3.
- Converted GPU R32F depth and RG32F camera-only motion: 2/2,
  with 940/940 and 960/960 non-full D24 sample comparisons.
- HDR16F to RGBA8 private color blits: two fenced converter owners.
  Color is native **saturating float->UNORM conversion**; cannot claim
  native final tone mapping or HDR display correctness.
- Independent native Vulkan GPU consumer after original snapshot retirement:
  source serials 4 and 5; both copy 8 native images and read back 64,000
  bytes of 25 tile samples. Both have depthMid=1900,
  motionNonzero=1516, motionInvalid=0, both fingerprintsMatched=2,
  colorSamples=6400, colorNonzero=6376. Serial5 colorStable=4.
- Both converted source-detached GPU owners retired 2->0,
  without any documented GPU quarantine/refusal event.
- The game field log **did not execute FidelityFX SDK dispatch**:
  all its receipts explicitly had `sdk_dispatch=0`.

## New implementation

The existing research backend `LDGFFsrTrial64.dll` already implements
official FidelityFX OpticalFlow and FrameInterpolation components, but
its older LdbFsrFrame ABI always regenerated motion from depth and
expected nine scene, final, HUD and near resources. The new isolated
`ldgf_fsr_scene::Api` invokes the official FFX `Components::dispatch`
**directly** with the real, privately owned R8G8B8A8_UNORM color,
R32_SFLOAT depth and R32G32_SFLOAT motion inputs from the demonstrated
F7 chain. No second motion re-generation shader is called by this API.

When `F7SceneSdkPrivate=1` is explicitly set in the bundled research INI,
the standalone Host, **after** successful second independent native
consumer test at producer serial 5, creates one SDK context, records
and submits frame 2 then 3 on the verified DXVK queue, waits on separate
fences, and holds the SDK's private RGBA8 Vulkan output image. This
does not replace D3D Present and does not publish a public game build.
The consumer must free its SDK context before the depth, motion and
color producer owners can retire. Any uncertain in-flight SDK work
quarantines all dependent native resources.

The official SDK DLL is cross-built from a SHA-locked FidelityFX SDK in
CI and packaged alongside the x64 Host DLL and x86 F7 producer as one
offline `-insecure` ZIP, with INI and one-run log analyzer.

### Required success receipts

- `LDGF_F7_SDK_CONFIG enabled=1 offscreen_only=1 max_sdk_dispatches=2`
- All previous native F7 source/Present, depth/motion, private RGBA8
  and independent-consumer checks pass.
- `LDGF_F7_SDK_OFFSCREEN official_fsr3=1 private_input_frames=2
  sdk_dispatches=2 gpu_fences=2 private_output=1 generated_present=0`.
- `LDGF_F7_OUTPUT_RETIRE owners_before=2 owners_after=0`.
- No `LDGF_F7_SDK_REFUSED`, `LDGF_F7_SCENE_QUARANTINE`,
  or `LDGF_F7_GPU_CONSUMER_REFUSED` events.

## Remaining for actual displayed frame generation

This first SDK run proves neither visual correctness nor full FPS
improvement. The scene color is **clamped** instead of game's final
tone mapped color; engine/native main-world and HUD boundaries aren't
certified; model/particle motion and occlusion remain incomplete;
the frameTimeMs is a diagnostic fixed value; the engine camera matrix
is a candidate, and FFX output has no full-frame image readback or
presentation. After offscreen SDK work is proven on live game GPU,
next stages are generated output sampling and format validation,
camera/motion correctness, HUD and viewmodel composition, retirement
and proper native Present integration, then in-game frame-time and
latency benchmarking. Optimize or simplify only after full path works.

No L4D2 copyrighted game source is included or reproduced here.
