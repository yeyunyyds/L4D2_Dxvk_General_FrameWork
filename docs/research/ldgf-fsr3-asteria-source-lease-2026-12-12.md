# LDGF FSR3: F7 source image layout isolation for Asteria native V2
Date: 2026-12-12 UTC. Branch:
`research/ldgf-fsr3-asteria-source-lease`.
Not merged into main, LDB stable, DXVK or DangoMusic.

## Problem from inspected source

The real-game F7 converter's R32F depth and RG32F motion outputs
are owned by a `Converter` and remain
`VK_IMAGE_LAYOUT_GENERAL` (`fsr_gpu_convert.h`), while the
existing patched Asteria `AsteriaFrameInputSubmissionV2` requires
`ASTERIA_FG_LAYOUT_SHADER_READ_ONLY`. The Asteria native input ABI
uses **source** images and runs the Layer's own FidelityFX interpolation:
the separate `LdgfFsrGetSceneStreamInterface` private generated
images are NOT directly accepted as generated Presents.

Changing the original F7 converter's live image layouts in place
would risk invalidating the proven two-frame SDK path or any later
consumer that assumes GENERAL. Instead, the new
`fsr_asteria_source_copy.h` uses independent destination images.

## Implemented GPU path

- Validate matched source generation, device extent, format and Vulkan
  queue family and a completed producer GPU fence. Reject aliased
  inputs, missing owners and unverified source layouts.
- Create **two new private GPU images** with matching R32F and RG32F
  formats, sampled/storage/transfer usage and their own allocations.
- Record on the source-owning queue:
  source GENERAL→TRANSFER_SRC_OPTIMAL;
  destinations UNDEFINED→TRANSFER_DST_OPTIMAL;
  `vkCmdCopyImage` for each matched source;
  sources back to GENERAL;
  destinations to SHADER_READ_ONLY_OPTIMAL.
- Recording does **not** submit GPU work, fabricate GPU completion or
  interfere with game Present. The caller owns the actual submission,
  fence, source-retirement and queue locks.
- Only after a real producer completion value reaches the recorded
  fence may either clone become available for the Presenter.
  `leaseToPresenter()` changes ownership; the allocated images
  cannot be reclaimed until the actual Presenter release callback.
  Unknown submit/device state uses quarantine instead of invalid
  early release.

## Actual CI evidence

`LDGF_ASTERIA_LAYOUT_COPY_PASS` from the Lavapipe/Khronos Vulkan
validation test confirms 12,288 R32F depth pixels and 12,288 RG32F
motion pixels exactly match the original GPU-uploaded float bytes.
The original source images remain `GENERAL`; private output images
are in `SHADER_READ_ONLY_OPTIMAL`. The independent native Vulkan
submit finishes without validation errors. Bad queue family,
source alias, false GPU-completion evidence and generation changes
are rejected before GPU work begins.

CI run:
https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48947557110

## Asteria source admission tightened

`fsr_asteria_v2_provider.h` now explicitly requires twelve pieces of
source-semantic evidence before calling the real Layer
`AsteriaSubmitFrameInputsV2`: true world phase, game-correct
tone mapping, pre-HUD separation, an overlay from the same frame,
dynamic-object motion, matched scene depth, calibrated camera,
producer fence, queue ownership, authentic native Acquire, real
image-lifetime callbacks and explicit user opt-in.

The Provider re-queries the actual native Acquire immediately
before its submission and compares the image index and acquire ID.
Its final authority is still Asteria's own ticket check, so a
concurrent swapchain recreate remains rejected by the Layer itself.
The Provider tracks outstanding retain/release callbacks and refuses
unregistration until all leases return. Ambiguous retain-then-fail
marks the Provider poisoned, preserving the source owners.

The tests deliberately forge an all-valid SourceProof only to test
correct acceptance of a *test* Layer function table. In the actual
game, a false or absent proof must not be promoted to true by image
format, an HDR-clamped source color, an opaque Alpha compositor, or
SDK Dispatch success alone.

## Next integration boundary

The current Host/F7 capture path is still intentionally bounded:
24 F7 observations, three GPU snapshots, two converted outputs.
It does not provide an always-on source producer or real HUD/UI split.

The next production-grade step is to add a continuously consumed,
backpressure-aware F7 source stream that preserves source owners
across the Asteria copy fence, and connect it to a real Asteria module's
register/query/submit/release exports with matching Vulkan queue family,
authoritative native Acquire, shader/read-only image layouts,
actual depth/camera and HUD-less/UI boundaries.

Do **not** issue a separate game test solely for this layout shim;
the native GPU copy has already been validated. Only the consolidated
continuous producer plus Asteria Presenter integration merits the next
game test. Native generated Present and performance improvement are
still unverified.

## Coordinated source-copy -> Presenter callback safety (subsequent commit)

The Vulkan image owner now requires the original source's
`TRANSFER_SRC` usage contract; this prevents the exact missing usage
error that affected the earlier seven-frame SDK smoke. It is a
producer-asserted creation contract (Vulkan does not expose an opaque
image's original usage flags for arbitrary introspection).

`fsr_asteria_source_handoff.h` is the single coordinator linking:
(1) F7 layout-isolated GPU clone with verified producer completion,
(2) Asteria native V2 input contract with strict SourceProof,
(3) actual Layer Query/Submit, retain callback, and
(4) Layer release callback before destruction. It compares the submitted
VkImage handles to the precise privately owned image handles; forged
or aliased image handles cannot pass. If native Submit fails after
retaining a lease, the copied image owner is **quarantined** rather
than freed.

The native Vulkan validation executable now exercises GPU copies and
then a synthetic Asteria V2 Query/Submit/release callback table in one
continuous test. This combined test proves our adapter's owner state
transitions and pixels, but the substitute ticket and HUD resource
handles are **mock-only**. Real game HUD semantic evidence and an
actual Layer-issued Acquire are still required; the production
Provider defaults to refusing unless all twelve source claims are
independently supplied. The Provider also re-queries Acquire just before
Submit to reject a stale image index or acquire sequence.
