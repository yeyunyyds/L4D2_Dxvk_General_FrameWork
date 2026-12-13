# C03 research: F7 real Host shadow / pre-HUD three-input Vulkan join

This research branch is stacked on PR #18 and **does not certify independent
HUD alpha or create a generated frame**. Everything new is disabled by
default, and no game-private source offsets or engine structures are added.

## Concrete native source ownership

The same **successful original Present** owns exactly three private
Vulkan input images:

1. Black-background image from the x64 Host's actual D3D9 Draw* replays
   (its own private D3D9 RT; independent DXVK copy+return fences).
2. White-background image from the same real D3D9 Draw* replay sequence
   (second private D3D9 RT; same independently fenced copy owner).
3. Original **pre-HUD scene-color candidate**, captured by the existing
   x64 Host D3D9 StretchRect pre-UI candidate; a *second* DXVK private
   copy owner also copies its original-final display companion so both
   resource borrow/return fences are proven.

The exact source tuple is
`generation/epoch/serial/stageUID/candidateUID/presentUID/width/height/
D3DFORMAT`. The native source tuple also requires identical VkDevice,
VkPhysicalDevice, VkQueue, queue-family, VkFormat, and distinct VkImages.
The Vulkan format enum is compared only with another **Vulkan** format,
not with the numerically unrelated D3DFORMAT enum.

The native 3-slot Vulkan compute converter is the one from PR #17.
After both independent **producer copy+return fences** retire, the
consumer submits a three-input compute dispatch under the existing
DXVK queue lock and waits asynchronously for its **consumer VkFence**.
No D3D9/interop owner can be recycled until that downstream fence has
signaled. Source/consumer fences never block the game Present thread.

## The policy deliberately refuses UI alpha

The first apparent fullscreen alpha-blended Draw does not establish a
genuine HUD boundary. Host does not prove shader feedback safety,
occlusion-query inactivity, or completeness of non-Draw UI operations.
Moreover, source input #3 is the ORIGINAL pre-HUD image, not an FSR3
generated/interpolated scene image.

Therefore the new source is marked
`researchOnlyUnproven=true`, `thirdIsOriginalPreHud=true`, with
`feedbackRead=true` explicitly representing UNKNOWN feedback risk.
It **never** passes the existing trusted `Source::valid()` route.
The native Vulkan converter's actual push constants set
`replayProven=0`: the shader MUST write **zero alpha** and **zero valid
mask** for all pixels and leave the original pre-HUD scene untouched.
No alpha or Layer/FFX/Presenter admission is authorized.

A real Mesa/lavapipe Vulkan fixture additionally executes **nine**
compute submissions, including one separate unverified batch of three,
and reads the private images back to check every pixel of the
zero-valid-mask output and 3-slot fence/reuse behavior. Actual native
Windows x64 Host compile/loading is verified separately.

## Explicitly opt-in only in a future combined field experiment

Build opt-ins: `LDGF_HOST_FSR_SOURCE_RECEIPT=ON`,
`LDGF_HOST_FSR_WORLD_PHASE_AUDIT=ON`,
`LDGF_HOST_FSR_PHASE_SURFACE=ON`,
`LDGF_HOST_FSR_GPU_SNAPSHOT=ON`,
`LDGF_HOST_C03_DISPLAY_GPU=ON`,
`LDGF_HOST_C03_SHADOW_DRAW=ON`,
`LDGF_HOST_C03_SHADOW_ALPHA_JOIN=ON`.

x86 experimental producer environment must have
`LDGF_F7_CONTINUOUS=1` and `LDGF_F7_PREHUD=1`.
Host runtime INI requires `F7ContinuousWire=1`,
`F7PreHudCapture=1`, `F7ShadowDraw=1`,
`F7ShadowAlphaJoin=1` (defaults **0**).
A separate `F7DisplayResidual=1` is **not** required.

In a *single* coordinated game test, verify matching serial/epoch/UID
in `LDGF_C03_ALPHA_JOIN_SOURCE`, producer private copy and return
fences, `LDGF_C03_ALPHA_JOIN_GPU_SUBMITTED`, then
`LDGF_C03_ALPHA_JOIN_GPU_RETIRED`. The original game Present must be
unchanged. Record GPU frame time and any unexpected occlusion or feedback
artifact; do not assume extra shadow Draws are harmless.

These logs show real host code execution, not correctness of every HUD
pixel, not independent Alpha, and certainly not valid FSR3 inputs.
Unknown Vulkan ownership is intentionally quarantined instead of
destroyed during Reset or DeviceDestroy.
