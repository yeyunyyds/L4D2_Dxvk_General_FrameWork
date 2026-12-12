# LDGF: real-game FSR3 SDK execution and private generated-image sampling
Date: 2026-12-12 UTC. Research branch `research/ldgf-f7-sdk-output-readback`.

## New real-game milestone

`LDGFHost(20261212-022838).log` is the **first positive official
FidelityFX optical-flow/frame-interpolation SDK run fed by actual F7
private scene data**. Previous `20261212-015911` had SDK context
creation refused with generic message, but the subsequent audit build
passed; the original failure therefore cannot be confidently called
fixed or explained as the message-ordering defect alone.

The run confirms:
- `LDGF_F7_SDK_CONFIG enabled=1 offscreen_only=1`.
- `LDGF_F7_SDK_CREATE_AUDIT stage=ready-for-dispatch create_status=0`;
  Intel Arc B580, Vulkan 1.4.335, all six queried storage formats
  supported (`storage_formats_mask=3f`), both captured camera
  projections accepted (`camera_compatible_mask=03`), near plane 7,
  far plane about 995270, vertical FOV approximately 1.4063 rad.
  No detailed SDK error is expected on *successful* creation.
- `LDGF_F7_GPU_CONSUME serial=4,5`: each samples 8 image roles /
  64,000 bytes; both are fenced; depth and motion sample fingerprints
  match; serial5 retains all four color sample fingerprints.
- `LDGF_F7_SDK_OFFSCREEN official_fsr3=1
  private_input_frames=2 sdk_dispatches=2 gpu_fences=2
  private_output=1 generated_present=0`.
- `LDGF_F7_OUTPUT_RETIRE owners_before=2 owners_after=0`.
- No SDK refusal or native GPU quarantine in this tested lifecycle.

This establishes true Vulkan-native FFX command recording, GPU
execution, fence completion and a non-null dedicated SDK output image,
with source owners correctly retired after the SDK context. It does
**not** prove the output image contains usable pixel values, that a
visually correct intermediate frame was produced, or any display-FPS
increase. The prior game did not receive generated Presents.

## Next experiment: bounded generated-image sampling

Rather than repeating source/depth/motion checks or changing the game
swapchain, add a one-shot private SDK output sampler:
1. Require both real input frames and both SDK dispatch fences completed.
2. Create one 6,400-byte host-visible, coherent staging buffer and use
   the DXVK-owned native Vulkan queue verified via interop.
3. Transition only the **SDK private RGBA8 output image**
   `GENERAL -> TRANSFER_SRC_OPTIMAL`, copy 25 interior 8×8 patches
   (1,600 RGBA8 pixels) via 25 `VkBufferImageCopy` regions, and
   restore layout `TRANSFER_SRC_OPTIMAL -> GENERAL`.
4. Use a **third separate Vulkan queue submission** and a private fence
   before reading staging; preserve the existing fail-closed timeout and
   lifecycle rules.
5. Log `LDGF_F7_SDK_OUTPUT_SAMPLE schema=1` with copied pixel count,
   bytes, non-black RGB sample count, nonzero-alpha count,
   distinct-tile count, and FNV-1a 64-bit digest.
6. The one-run analyzer requires a complete GPU sample with
   `count=1600 bytes=6400 gpu_submitted=1 gpu_fence=1`, and in the
   representative test scene at least one non-black RGB sample and
   one tile different from the first. This is a **diagnostic gate**,
   not a claim about black scenes or correctness of full images.

The pilot is explicitly still `generated_present=0`.
Colors are clamped from HDR16F to RGBA8 without the game's tone mapper;
models, particles, viewmodels and HUD remain unverified; camera-only
motion is insufficient for full quality. The next progression after
observing meaningful output pixels is qualified output-resource
transport and a controlled offscreen visual comparison, then native
Present integration, FPS/latency measurements, and later lightening.
No DangoMusic, LDB stable branch, DXVK or main build is modified.
