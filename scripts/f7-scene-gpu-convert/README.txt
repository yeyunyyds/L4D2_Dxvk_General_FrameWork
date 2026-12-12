LDGF F7 HDR16F-TO-RGBA8 + DEPTH/MOTION GPU INPUT PILOT
=================================================================

This is an EXPERIMENTAL independent LDGF F7 x86 + x64 Host package.
It is NOT a finished FSR3 implementation or a gameplay release.
No changes to DangoMusic, Bridge, DXVK, or FSR3 SDK Dispatch.
Only run offline with -insecure; do not use on VAC/public servers.

Back up the existing F7 producer, LDBHostExtension.dll, hostplugin.ini.
Extract the INNER ZIP's bin/ into the Left 4 Dead 2 installation root.
The package replaces only the stand-alone F7 producer + Host plugin.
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
valid primary Presents (source serials 4 and 5). An INDEPENDENT\nVulkan command pool/queue submission reads both pinned depth-motion\npairs PLUS four GPU-derived RGBA8 scene-color images, and fences a\n64,000-byte bounded tile sample. The two initial depth/motion signatures\nmust still match; serial 5 must repeat four color sample fingerprints. The consumer must\nretire before its source output images. This is NOT FSR SDK dispatch.
This is bounded private ownership only; NOT an SDK consumer lease.
Reset, lost continuity, or fence timeout fails closed and quarantines
any potentially in-flight resources. No SDK dispatch or Present injection.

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
 LDGF_F7_OUTPUT_RETIRE ... owners_before=2 owners_after=0

On failure:
 LDGF_F7_SCENE_REFUSED ... no_retry=1
 LDGF_F7_SCENE_QUARANTINE ... pending=1\n LDGF_F7_GPU_CONSUMER_REFUSED ... reason=...
Never assume a timeout or partial log means success.

Important: three native GPU copies plus two compute conversions can
stall frames and potentially destabilize driver/game. GPU command completion AND a 19,200-byte bounded private output sample
are measured. No full-image CPU export, dynamic geometry motion,
occlusion truth, HUD separation, world-phase authority, FSR3 API call,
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
\nIMPORTANT COLOR LIMITATION: F7 scene is HDR16F. This pilot uses Vulkan\nformat-conversion blits into RGBA8, which SATURATE HDR values. It does\nnot reproduce the game's tone mapping, match BGRA8 final Present, or\nprove any HUD/viewmodel separation. It provides actual private native\nSDK-format color IMAGE OWNERSHIP only; SDK dispatch remains DISABLED.\n