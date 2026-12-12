LDGF FSR3 INTEGRATED QUALITY + FULL-RES PRIVATE COMPOSE + PRESENT-GATE PILOT
=================================================================

This is an EXPERIMENTAL independent LDGF F7 x86 + x64 Host package.
It is NOT a finished FSR3 implementation or a gameplay release.
No changes to DangoMusic, Bridge, DXVK, or game Present. This research\npackage **DOES** execute two official FSR3 optical-flow and frame-\ninterpolation SDK calls on private GPU images after earlier gates pass.
Only run offline with -insecure; do not use on VAC/public servers.

Back up the existing F7 producer, LDBHostExtension.dll, hostplugin.ini.
Extract the INNER ZIP's bin/ into the Left 4 Dead 2 installation root.
The package contains the standalone F7 producer, Host plugin, research\nINI and pinned official LDGFFsrTrial64.dll in the same HostPlugins folder.\nIt does NOT install SDK code into the regular game or DXVK files.
No hotkey is required. F7 denotes an internal research stage, NOT F7 key.

The pilot uses exactly the FIRST 3 consecutive, exact-stage,
postscene HDR16F+D24S8 native GPU copies, with their 24-receipt
primary Present witness. It retains at most 2 fenced and source-
returned PRIVATE snapshots, then runs the existing Vulkan compute
shader to create PRIVATE R32F depth and RG32F camera-motion images.
The shader is scene-only: NO BGRA8 Present resource is claimed to
be HDR16F, and NO overlay/HUD/near-protection work is performed.
After the GPU fence AND readback, the converter destroys both borrowed
SOURCE-image views, leaving R32F and RG32F output allocations alive.
Two independent GPU output owners remain pinned across the NEXT TWO
valid primary Presents (source serials 4 and 5). An INDEPENDENT\nVulkan command pool/queue submission reads both pinned depth-motion\npairs PLUS four GPU-derived RGBA8 scene-color images, and fences a\n64,000-byte bounded tile sample. The two initial depth/motion signatures\nmust still match; serial 5 must repeat four color sample fingerprints. The consumer must\nretire before its source output images. The private FSR SDK step happens only at the last validated primary\nPresent, when both native F7 depth, camera-motion, color owners exist.
This is bounded private ownership only; NOT an SDK consumer lease.
Reset, lost continuity, or fence timeout fails closed and quarantines
any potentially in-flight resources. Two private FSR SDK Dispatch calls follow the last fence; no Present injection.

Expected LDGFHost.log evidence:
 LDGF_F7_SCENE_GPU_CONFIG ... enabled=1
 LDGF_F7_GPU_COPY ... seq=1,2,3
 LDGF_F7_ADJACENT_PRESENT ... paired=1
 LDGF_F7_SCENE_HOLD ... seq=1,2,3
 LDGF_F7_SCENE_GPU_CONVERT ... seq=2,3 gpu_fenced=1
 LDGF_F7_OUTPUT_PIN ... seq=2,3 source_views_detached=1
 LDGF_F7_SCENE_COMPLETE ... paired=3 conversions=2
 LDGF_F7_OUTPUT_WINDOW_READY ... pinned_outputs=2
 LDGF_F7_SCENE_COLOR_PIN ... seq=2,3 private_rgba8_pair=1\n LDGF_F7_GPU_CONSUME ... serial=4,5 gpu_reads=8 bytes=64000\n LDGF_F7_GPU_CONSUME ... serial=5 color_stable=4\n LDGF_F7_OUTPUT_WINDOW ... serial=4,5 remaining=1,0
 LDGF_F7_SDK_CONFIG ... enabled=1 offscreen_only=1\n LDGF_F7_SDK_CREATE_AUDIT ... stage=ready-for-dispatch create_status=0
 LDGF_F7_SDK_OFFSCREEN ... official_fsr3=1 sdk_dispatches=2 gpu_fences=2 private_output=1 generated_present=0
 LDGF_F7_SDK_OUTPUT_SAMPLE ... count=1600 bytes=6400 nonblack>0 distinct_tiles>0 gpu_fence=1
 LDGF_F7_OUTPUT_RETIRE ... owners_before=2 owners_after=0

On failure:
 LDGF_F7_SCENE_REFUSED ... no_retry=1
 LDGF_F7_SCENE_QUARANTINE ... pending=1\n LDGF_F7_GPU_CONSUMER_REFUSED ... reason=...\n LDGF_F7_SDK_REFUSED ... reason=... (SDK did not pass)
Never assume a timeout or partial log means success.

Important: three native GPU copies plus two compute conversions can
stall frames and potentially destabilize driver/game. GPU command completion AND a 19,200-byte bounded private output sample
are measured. No full-image CPU export, dynamic geometry motion,
occlusion truth, HUD separation, world-phase authority, generated Present,
consumer release signal or generated Present is certified.

One session now checks stage/Present pairing, three native GPU copies,
two scene-only compute conversions, two private 19,200-byte R32F/RG32F
output readbacks, source D24 depth agreement, camera-only motion and
GPU source-view detachment, two surviving GPU output allocations across
two actual later Vulkan consumer submissions, 4 image reads per Present,\nexact bounded output fingerprints, and final consumer-first retirement. One launch tests
all nodes rather than repeating separate isolated experiments.

After the experiment, from the extracted research ZIP directory run:
 python Analyze-F7-One-Run.py "path/to/LDGFHost.log" --out F7-One-Run-Report.json
Share both the JSON and original LDGFHost.log for interpretation.
No nonzero motion on a stationary scene is not automatically a defect.
\nIMPORTANT COLOR LIMITATION: F7 scene is HDR16F. This pilot uses Vulkan\nformat-conversion blits into RGBA8, which SATURATE HDR values. It does\nnot reproduce the game's tone mapping, match BGRA8 final Present, or\nprove any HUD/viewmodel separation. It provides actual private native\nSDK-format color IMAGE OWNERSHIP only; SDK dispatch remains DISABLED.\n\nThe FSR3 SDK is run ONLY after the existing eight-input GPU sample\nconsumer has passed, using the two real private scene frames at serials\n2 and 3. It records OF+FI GPU commands and submits/fences them on the\nDXVK queue. It creates a PRIVATE SDK output VkImage, but it does not\nsample the entire generated frame, display it, alter game Present, or\nclaim visual correctness. Each frame uses an illustrative 16.6667 ms\nframe delta, not yet measured engine time; camera motion remains a\ncandidate and HDR->RGBA8 clamping is not the game's tone mapper.\n\nIf the SDK DLL cannot load or rejects device/camera/format, the Host\nlogs LDGF_F7_SDK_REFUSED, and the independent pre-existing inputs can\nstill complete and retire. On unknown GPU fence completion, all affected\nresources are quarantined rather than freed while in flight.\n
NEW SDK CREATE DIAGNOSTICS (2026-12-12):
The last real Host log (20261212-015911) passed all native color,
depth, motion and consumer checks but refused the SDK before recording
any FSR3 work: 'F7 SDK create context failed'. Static review found
that create() and error[0] were previously evaluated as independent
function parameters. MSVC may evaluate error[0] before create() fills
it, hiding the real error. The new pilot separates these operations
and records create_status, create_detail, failure stage, real Vulkan
API version, GPU vendor/device, shader 16/64-bit feature flags, six
SDK-relevant storage-format feature bits and memory type counts.
This builds directly on the same GPU pipeline, not another rewrite.
If the native SDK rejects context creation, upload LDGFHost.log and
look for LDGF_F7_SDK_CREATE_AUDIT followed by SDK_REFUSED. The real
error will identify which stage/device requirement needs remediation.
No SDK refusal is to be mislabeled a successful frame generation.

OUTPUT VALIDATION (12 December 2026):
The latest real-game Host log (20261212-022838) has SDK create_status=0,
1920x1200 Vulkan 1.4 Intel Arc B580, both scene cameras compatible,
2 official FidelityFX OF+FI SDK dispatches and 2 GPU fences complete,
with an independent private SDK output VkImage and safe 2->0 owner
retirement. This new single-run pilot then launches a THIRD native
Vulkan submission, reading only 25 interior 8x8 RGBA8 tiles (6.4KB)
from that private FFX interpolation output. It logs non-black samples,
alpha nonzero count, distinct-tile count and FNV64 sample digest.
No generated image is ever copied to the L4D2 game swapchain or shown.
Passing nontrivial tile content DOES NOT establish visually correct
interpolation, HUD separation, full-scene color accuracy, or FPS uplift.
The requested game test stays identical: offline -insecure, enter map,
no need to press F7, send LDGFHost.log. Do not manually start scripts.

COMBINED DIAGNOSTICS (one -insecure game test, no hotkeys/scripts):
- Existing real F7 source, GPU copies, depth/motion, clamped RGBA8 colors,
  independent 8-image consumer and two FFX SDK dispatches are retained.
- One THIRD GPU submit now copies matching 25x8x8 RGBA8 tiles from three
  independent images: FFX generated output + real F7 input frame 2 +
  real F7 input frame 3. This is quality DATA, not full-image certification.
- An independent FULL-RESOLUTION compute shader in the SAME third submit
  emits a PRIVATE RGBA8 image with RGB copied from FFX and alpha=1. The
  same 25 tiles are sampled from this image (fourth sampled image).
  Its RGB/alpha correspondence to the raw SDK output is checked.
- New log groups:
  LDGF_F7_SDK_QUALITY ... output_vs_prev/current_rgb_abs, alpha_zero,
     alpha_opaque, alpha_partial, source_motion_pixels
  LDGF_F7_PRIVATE_COMPOSE ... full_resolution_compute=1,
     sampled_rgba_matches_generated=1600, sampled_alpha_opaque=1600
  LDGF_F7_SDK_TIMING ... *_host_wait_us (CPU wall wait, NOT GPU timer)
  LDGF_FSR_INTEGRATED_GATE ... missing_mask, display_authorized=0
- The Present admission contract requires twelve independent claims:
  native world phase, game-correct final color, verified pre-HUD boundary,
  dynamic model motion, calibrated camera, generated pixel validity,
  native swapchain ticket, queue lease, frame pacing, explicit display
  opt-in, Reset lifetime ownership and a full-image UI compositor.
  Passing SDK output readback alone can NEVER authorize game Present.
- CI compiles the PRIVATE GLSL composer with glslang, validates SPIR-V,
  embeds it for the exact Windows Host build, runs independent portable
  color/alpha and Present admission tests, and builds/packs all plugins.
  The game Present and old Bridge remain untouched; generated_present=0.

WHY THE GAME TEST IS NOT REPEATED PER FEATURE:
One field log already exercises SDK output quality, raw alpha,
source-to-generated differences, private full-frame alpha normalization,
GPU ownership/fences and measured Host elapsed times. If an independent
branch fails, the gate reports that stage without claiming a displayed
frame. Do not assume these metrics prove visually faithful scene motion,
tone mapping, viewmodel/HUD separation, or FPS improvement. All of those
still require real native semantic input and eventual explicit Present.
