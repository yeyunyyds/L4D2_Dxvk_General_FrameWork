LDGF F7 SCENE-ONLY GPU DEPTH + CAMERA MOTION, OFFLINE RESEARCH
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
Once the GPU fence completes, it releases the old snapshot; it retains
the newest snapshot until the next pair or final primary Present.
Reset, lost continuity, or fence timeout fails closed and quarantines
any potentially in-flight resources. No SDK dispatch or Present injection.

Expected LDGFHost.log evidence:
 LDGF_F7_SCENE_GPU_CONFIG ... enabled=1
 LDGF_F7_GPU_COPY ... seq=1,2,3
 LDGF_F7_ADJACENT_PRESENT ... paired=1
 LDGF_F7_SCENE_HOLD ... seq=1,2,3
 LDGF_F7_SCENE_GPU_CONVERT ... seq=2,3 shader_fenced=1
 LDGF_F7_SCENE_COMPLETE ... captures=3 gpu_conversions=2

On failure:
 LDGF_F7_SCENE_REFUSED ... no_retry=1
 LDGF_F7_SCENE_QUARANTINE ... pending=1
Never assume a timeout or partial log means success.

Important: three native GPU copies plus two compute conversions can
stall frames and potentially destabilize driver/game. Only GPU command
completion is measured; no readback of dense conversion output, dynamic
geometry vectors, occlusion, HUD separation, world-phase authority,
FSR3 API call or generated Present is certified.

One session now checks stage/Present pairing, three native GPU copies,
two scene-only compute conversions, two private 19,200-byte R32F/RG32F
output readbacks, source D24 depth agreement, camera-only motion and
GPU owner retirement. This replaces multiple separate game launches.

After the experiment, from the extracted research ZIP directory run:
 python Analyze-F7-One-Run.py "path/to/LDGFHost.log" --out F7-One-Run-Report.json
Share both the JSON and original LDGFHost.log for interpretation.
No nonzero motion on a stationary scene is not automatically a defect.
