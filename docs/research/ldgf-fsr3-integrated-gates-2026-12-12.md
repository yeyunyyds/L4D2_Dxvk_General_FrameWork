# LDGF FSR3: consolidated offscreen quality, private full-resolution compose and display admission
Branch: `research/ldgf-fsr3-integrated-gates`. 12 December 2026 UTC.

## Evidence from last real-game log

In `LDGFHost(20261212-024220).log`, the F7 scene GPU source capture
completed its previous gates and official SDK dispatched twice with two
GPU fences. Generated SDK RGBA8 output was read with 25 8×8 tiles,
1,600 pixels / 6,400 bytes: `nonblack=1600`,
`alpha_nonzero=0`, `distinct_tiles=24`.
The private source converter owners retired 2→0; generated Present
remained zero. These facts establish real generated RGB content but NOT
correct display alpha, HUD composition, full geometry motion or any
increase in user-visible FPS.

## Parallel changes merged into ONE next field experiment

### Workstream 1: Generated-vs-real-source image quality

After official FidelityFX OF+FI produces the private SDK output, one
additional fenced GPU command buffer copies the same 25 8×8 tiles from
**three** images: generated RGBA8 output and the two real clamped RGBA8
F7 scene colors actually passed to the SDK (F7 serials 2 and 3).
`ldgf_fsr_quality::analyze` computes RGB absolute byte differences
between generated-vs-prior, generated-vs-current and prior-vs-current,
a conservative count of visibly changed source samples, per-channel
generated value extrema, complete alpha zero/opaque/partial histogram,
and sample FNV64 and tile-difference counts. These numeric measures
can diagnose gross defects, but they cannot prove interpolation accuracy
or occlusion correctness without a reference midpoint frame.

### Workstream 2: Full-resolution private alpha compositor

`shaders/ldgf_private_output_compose.comp` creates a separate full-size
RGBA8 private GPU output. This compute shader copies raw SDK-generated
RGB and explicitly stores opaque A=1. The shader does **not** derive a
native UI mask or game tone mapper, and must not draw into any
swapchain image. Its 25 sample tiles are copied into a *fourth* part of
the same GPU staging buffer. The diagnostics check that 1,600
composited RGB samples match SDK RGB and all 1,600 opaque-alpha
samples are 255. A successful sampled match is not full-frame pixel
proof, but the compute Dispatch is full-resolution.

Vulkan source image transitions are restored to original layouts;
the temporary composition image and sampled buffers are separate
owners freed after the third completion fence. If native fence status
is uncertain, the existing fail-closed quarantine retains all GPU
objects and their upstream owners.

### Workstream 3: SDK timing and native Present admission

`LDGF_F7_SDK_TIMING` now measures both SDK Dispatch+fence **Host wall**
durations and the combined third GPU submission/readback Host wall
duration; it does not mislabel these as GPU hardware timestamps.

`ldgf_fsr_gate::Evidence` adds twelve mandatory display contracts:
authentic native world phase, display-correct color, pre-HUD boundary,
dynamic object motion, calibrated camera, generated pixels, genuine
Present ticket, queue lease, frame pacing, user opt-in, Reset lifetime,
and full-image UI composition. Default is *refused*. Sparse output
sampling cannot grant any of the missing conditions. Both the C++
gate and its twelve independent negative test cases compile offline.

The Host logs `LDGF_FSR_INTEGRATED_GATE`, including explicitly
`display_authorized=0 display_attempted=0 game_present_unmodified=1`
until those conditions are independently proven. This does not silently
attempt to substitute D3D9 or DXVK Present.

## Unified validation and test economy

In CI:
1. Build official, pinned FSR3 x64 SDK DLL.
2. Compile+validate full-resolution private compose shader using
   `glslangValidator` and `spirv-val`, convert validated SPIR-V to
   a generated C++17 header and reuse the identical bytes in MSVC.
3. Compile Host x64 and F7 x86, run existing source/Presents tests,
   quality histogram/comparison tests, and twelve independent Present
   admission fail-closed tests.
4. Run integrated synthetic log self-test including missing/forged
   quality, alpha, timing and Present-replacement receipts.
5. Produce **one research ZIP** with the exact pinned SDK DLL, F7
   producer, Host, configuration and unified analyzer.

Then **one offline game run** exercises all observational pathways
together. No individual new tests are requested for alpha, generated
color, or SDK wait timing.

## Still outside current implementation

Native world vs HUD boundary and color tone mapping remain
unauthenticated, dynamic per-model motion remains unverified,
GPU hardware timestamp and real display frame cadence are not yet
measured, and the game swapchain's present tickets/ownership have
not been leased to the FG pipeline. There is deliberately no actual
generated frame Present or FPS uplift claim. Those are separate
engineering prerequisites for authorizing output replacement.
