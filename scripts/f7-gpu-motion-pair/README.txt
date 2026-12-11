LDGF F7 TWO-FRAME GPU R32F DEPTH + RG32F CAMERA MOTION (RESEARCH ONLY)

Back up the old LDGF Host DLL / hostplugin.ini and close the game.
Extract the INNER ZIP's bin/ directly beside left4dead2.exe.
The standalone x86 F7 producer is reused bit-for-bit from CI 48755220499.
NO change to DangoMusic, Bridge or DXVK, no installer and no F7 key.

Only -insecure offline! Native Vulkan commands, device synchronization
and two adjacent private GPU frames create extra frame stalls and risks.
NOT recommended in public/VAC gameplay or as a normal LDGF update.

Prior baseline: 3 consecutive F7 Color RGBA16F+Depth D24 private
snapshots and 24/24 F7->Present pairs. In the new build:
 - seq 1 holds a fully fenced private scene image across its Present.
 - seq 2 copies a new fenced scene, and executes two GPU compute passes
   from the retained and current private Depth images, converting to a
   full-resolution PRIVATE R32F depth and RG32F motion image.
 - seq 3 repeats after a confirmed adjacent Present, and releases all
   owners after the converter fence and source-return checks.
 - max 3 source GPU captures, 2 converter pairs, no other GPU workload.
 - Scene-only: the actual Present backbuffer BGRA8 is NOT represented
   as an HDR RGBA16F input; overlay/HUD conversion is disabled.
 - no FSR3 SDK dispatch and no generated Present.

Expected Host markers:
 LDGF_F7_GPU_MOTION_CONFIG enabled=1
 LDGF_F7_GPU_HISTORY_HELD seq=1,2
 LDGF_F7_GPU_MOTION seq=2,3 shader_dispatched=1 compute_fenced=1
 LDGF_F7_GPU_HISTORY_RETIRED (twice)
 LDGF_F7_GPU_RETIRED (seq 3)
 LDGF_F7_ADJACENT_PRESENT paired=1 (3 times)
 or LDGF_F7_GPU_COPY_REFUSED / GPU_MOTION_QUARANTINE.

The GPU texture is an UNVERIFIED camera/rigid-background motion candidate:
no raw motion pixel verification, dynamic skinned entity motion, HUD
isolation, optical flow integration, FSR3 dispatch or frame scheduler.
Do not describe this experiment as complete FSR3 inputs.
