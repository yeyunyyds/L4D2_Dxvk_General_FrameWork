# F7 two-scene private GPU full-frame conversion (research, SDK OFF)

Field baseline: `LDGFHost(20261211-094203).log` has exact adjacent
serials 1/2/3, successful Presents 31702/31703/31704,
3/3 fenced+returned Color+Depth captures, and for serials 2/3
17/17 depth-consistent sparse matches with a 7.282px mean vertical
motion (serial 1/2 had insufficient sparse coverage).

The architectural obstruction was not access to scene pixels but the
**ownership lifetime**: `tryF7TemporalGpuCopy` destroyed every private
Color/Depth snapshot immediately after 6.4KB sample readback.
The existing Vulkan Converter requires both prior and current private
Depth frames simultaneously alive. FSR3 frame generation cannot
consume samples held only on the CPU.

This branch explicitly retains at most two completed private Vulkan
F7 scene snapshots while checking previous successful F7->Present
and exact serial/generation/camera continuity, then invokes the
already-bundled full-resolution Vulkan shader generating R32F Depth
and RG32F camera-motion *candidate* textures. It must finish its
own GPU compute fence BEFORE either input image can be destroyed.
Converter failures with pending GPU work quarantine all dependent
images. Device Reset must destroy only retired resources or detach
uncertain owners without access to a dying VkDevice.

The original Converter incorrectly requires a Present Color snapshot
in the SAME format as the F7 HDR scene. Real stage Color is RGBA16F
while primary Present is BGRA8. Fabricating a matching Present image
would conceal missing HUD evidence. New `runF7SceneOnly` does not
require a Present resource and NEVER creates or submits the overlay
pipeline. It prepares only depth and motion private GPU buffers.

Expected evidence: 2 `LDGF_F7_GPU_MOTION` compute-fenced receipts
for seq=2,3, no leaked Vulkan sources, and no FSR3 Dispatch. A
compute fence proves pipeline execution only, NOT pixel correctness,
shader camera semantics, dynamic entity vectors or SDK compatibility.
Next gating step is a bounded GPU motion pixel readback and validation
against the independently verified CPU sparse motion (and a moving
entity case), then a longer-term owned per-frame ring rather than the
present three-frame bounded test.
