# LDGF FSR3 — continuous nonblocking F7 GPU depth / motion conversion

Research branch `research/ldgf-f7-stream-converter`, 2026-12-12 UTC.
Main/LDB stable, DangoMusic, native game Present and the prior
official two-frame FFX SDK pilot remain unchanged.

## New real implementation

`tools/host_extension/fsr_f7_stream_converter.h` is a Vulkan-native,
single-Host-dispatcher GPU converter with three resident output owners.
It executes the repository's **real**
`shaders/fsr_camera_inputs.comp` shader twice per valid source pair:
first output pass converts previous depth, then the second converts
current depth and writes RG32F motion. **Each pass has its own
descriptor set**, preventing a later descriptor rewrite from corrupting
an earlier recorded GPU Dispatch. The two passes occupy one command
buffer/submit and use explicit compute image-memory barriers.

Each slot owns R32F previous/current depth, RG32F motion, command
buffer, descriptor-set pair, GPU completion fence and incoming source
image views. All Vulkan images/pipelines are allocated once per
device/shape and reused only after fenced retirement and explicit
output release. The original Snapshot pair is retained until the
converter's **separate GPU fence signals** and the source views are
destroyed. Neither `vkWaitForFences`, a sampled-output readback, nor
a fabricated GPU completion receipt is used in the real Host hot path.
The Host still uses DXVK QueueLock around native VkQueueSubmit.

`tools/host_extension/fsr_f7_stream_converter_host.h` resolves the
same live native VkInstance/VkDevice/VkQueue/queue family via the DXVK
interop, checks that both F7 private source Snapshot owners came from
that device and that their own copy and original-DXVK-return fences
have retired, then submits the GPU conversion. Its COM pointer is
move-only; a returned Win32 native probe cannot double-Release the
interop interface.

`tools/host_extension/fsr_f7_async_gpu_capture.h` now tracks each
source Snapshot's number of active downstream converter readers.
There may be two overlapping adjacent pairs in the three-slot ring.
No source may be recycled until the **last** conversion fence
completes. Out-of-order completion is handled correctly: older
zero-reader Snapshots are retired only when a newer submitted source
exists; a later conversion completing before an earlier one does not
falsely authorize GPU image destruction.

The real x64 `Host::AfterPresent` path schedules these conversions,
polls all pending converter fences on subsequent PRIMARY Presents,
releases the corresponding two pinned sources and retires their
previous output after completion. Source frame mismatch, physical
device/queue change, Reset while work is in flight, failed native
Submit or missing original Present refuses or quarantines the stream.
BeforeReset may destroy fully drained native converter resources only
when the exact previously registered VkDevice/queue are still live.
Unknown/pending GPU resources are quarantined rather than freed from
a possibly retired device.

## Important semantic limitations

These are **real candidate R32F / RG32F GPU images** and a live Host
conversion path, but the game camera matrices and dynamic model/pose
motion for continuously sampled F7 frames are **NOT** certified.
The live Host therefore deliberately sends `Push.flags[0]=0`,
producing zero motion vectors rather than claiming a fabricated
camera/object motion field. The correct motion reprojection and final
HUD-less/display-tone-mapped source are the remaining major source
semantic gaps.

The output images are private `VK_IMAGE_LAYOUT_GENERAL`, not Asteria
`SHADER_READ_ONLY`; the separately CI-verified Asteria copy/lease
adapter can transform such images but is NOT wired to the live Host
in this branch. No actual FidelityFX SDK frame interpolation runs
during the new streaming conversion and
`generated_present=0` by design.

At runtime the adapter still incurs DXVK FlushRenderingCommands,
two D3D9 source queries and two ordered Vulkan submissions
(Snapshot + Converter); removing CPU-side blocking fence waits does
not establish any particular FPS uplift. The CPU/queue latency on the
Intel Arc B580 remains unmeasured.

## Offline CI evidence and limitations

The native Vulkan Lavapipe/Khronos fixture
`tools/fsr_f7_stream_converter_vulkan_smoke.cpp` runs SIX adjacent
independently allocated depth pairs using the exact
`shaders/fsr_camera_inputs.comp` GPU shader: 12 compute Dispatches,
three persistent converter slots, three safe reuses, R32F depth
readback checks and zero-motion correctness checks. The 12 passes
produce no Vulkan synchronization validation errors.
The fixture uses synthetic D32_SFLOAT input in place of real
DXVK-borrowed D24_UNORM_S8_UINT source content, and does not certify
game rendering stages.

The workflow `.github/workflows/ldgf-f7-stream-converter.yml`
compiles that checked-in shader with `glslangValidator`, then passes
the same tested SPIR-V as an artifact to the Win64 Host build.
The Windows job builds the actual Win32 F7 producer plus x64 Host
plugin with the additional stream converter code and opt-in read
from `hostplugin.ini`. Portable tests cover source sequence and
GPU private-pair identity/retirement gating.

**Only after the workflow finishes successfully on the latest commit**
can the research branch be described as CI-verified. A Windows Host
plugin build/config test is not proof that its Vulkan/DXVK per-frame
source conversion has been exercised inside the game.

## Opt-in & next combined game-test policy

Producer: process env `LDGF_F7_CONTINUOUS=1`.
Host `[LDGF]` section: `F7StageProbe=1`,
`F7ContinuousWire=1`, `F7AsyncGpu=1`, and
`F7StreamConvert=1`. All remain OFF by default.
This is a **research diagnostic**, not a production FG or game
installation package.

NEXT: verify continuous camera/depth motion semantics and model
motion; obtain authoritative world-to-HUD pre/post boundaries,
tone-mapped scene color and authentic UI overlay; then connect ONE
actual Asteria Layer native Acquire/SubmitV2/retirement interface.
Only after those integration gates are CI-clean should one combined
game experiment test correctness, crash/fallback, native generated
Present, queue pacing and end-user performance. No separate game
retests are needed for the already proven Vulkan shader, alpha,
layout, dual-Fence and independent resource-owner experiments.
