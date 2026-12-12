# LDGF F7: SDK context creation failure in real game, December 12 2026

## Field evidence (LDGFHost(20261212-015911).log)
On the private-scene official FFX probe build, the Host explicitly enabled
`LDGF_F7_SDK_CONFIG ... enabled=1 offscreen_only=1`. The F7 producer,
3 private HDR16F/D24S8 native snapshots, 2 R32F/RG32F converter owners,
2 clamped RGBA8 color pairs and two independent native consumers all
continued to pass in the new game test:

- `LDGF_F7_GPU_CONSUME serial=4`: 8 images, 64,000 bytes,
  `depth_mid=1900 motion_nonzero=1516 motion_invalid=0
  fingerprints_matched=2 color_samples=6400 color_nonzero=6376
  color_stable=0 gpu_submitted=1 gpu_fence=1`.
- `LDGF_F7_GPU_CONSUME serial=5`: same 8/64,000 and content statistics,
  `color_stable=4`.
- **First official SDK attempt refused at context creation**, not on
  color sampling, GPU copy, motion conversion, command recording or
  submission:
  `LDGF_F7_SDK_REFUSED serial=5 reason=F7 SDK create context failed
  generated_present=0`.
- Converted GPU source owners then retired normally
  (`LDGF_F7_OUTPUT_RETIRE owners_before=2 owners_after=0`).
- NO `LDGF_F7_SDK_OFFSCREEN` receipt; 0/2 real-game SDK Dispatch
  calls actually completed. Synthetic SDK smoke in GitHub Actions had
  previously completed two calls with Vulkan validation errors = 0.

## Code finding

In `tools/host_extension/fsr_scene_sdk_probe.h`, the actual SDK
`legacy->create(device, physical, width, height, &backend, error,
sizeof(error))` was evaluated as one argument to
`ldgf_depth::require`, while `error[0] ? error : "F7 SDK create context
failed"` was another argument. Argument order is not guaranteed;
MSVC may evaluate the error message BEFORE invoking `create`.
Therefore the precise exception text from `tools/fsr_backend.cpp`
was lost. **The game log cannot establish the underlying SDK error.**

This branch first fixes evaluation order and preserves the return code:
`status = legacy->create(...);` followed by error-message reading.
Failure now reports numeric status, SDK message and partial-context
status, never a fake SDK success.

One structured preflight log entry
`LDGF_F7_SDK_CREATE_AUDIT schema=1` is emitted before either success
or refusal, covering the precise creation stage, error code/message,
VkPhysicalDeviceProperties (device name/vendor/ID/API/driver),
VkPhysicalDeviceFeatures (shaderInt16/shaderInt64),
physical memory type/heap counts and a six-format
`VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT` support mask.

A new analyzer node `sdk_context_created` requires
`stage=ready-for-dispatch create_status=0` for an accepted complete
test. Existing SDK Dispatch success also remains mandatory.

## Limits and next step

It is not yet known whether the real context failure is device feature
incompatibility, unsupported Vulkan extensions, resource allocation,
or a particular FidelityFX/Host integration bug. Do not infer root cause
from the masking bug alone. The new complete ZIP uses the exact same
offline, `-insecure`, single-game-run workflow: just install the
updated research files, enter a map, and send `LDGFHost.log`.
The audit will identify the real SDK fault in that one run. No main,
LDB, DXVK or DangoMusic release is altered.

Do not enable generated Present; native HUD/pre-HUD semantics and camera
quality are still uncertified, and the RGBA8 candidate is clamped.
