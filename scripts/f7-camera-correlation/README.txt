LDGF F7 CANDIDATE CAMERA / D24 DEPTH CORRELATION — ONE DIRECT ZIP

This is a narrow offline research build to distinguish repeated depth
data from a stationary camera. It replaces ONLY LDGF's standalone x86
F7 producer, x64 Host DLL, and Host INI. NO DangoMusic replacement.
Directly extract bin/ from the inner ZIP to the game root, after backing
up Host DLL/INI and fully closing the game. No installer or F7 key.

Only run -insecure and offline. Up to 3 GPU copies can stall a frame.
Each is fenced, fully returned and immediately freed; no FSR3 dispatch.

In LDGFHost.log inspect:
 LDGF_F7_CAMERA_CONFIG schema=1 enabled=1
 LDGF_F7_CAMERA_SAMPLE schema=1 seq=1..3 view_hr/projection_hr
 LDGF_F7_CAMERA_DELTA seq=2,3 comparable, view_changed
 LDGF_F7_DEPTH_PIXELS schema=2 seq=1..3
 LDGF_F7_CAMERA_DEPTH_CORRELATION seq=2,3
 LDGF_F7_GPU_RETIRED exactly three times if all three copies work.

WARNING: IDirect3DDevice9::GetTransform returns FIXED-FUNCTION state.
The game may use shader constants instead. Identity, static, unsupported,
or non-perspective transforms will be logged as inconclusive, NOT
classified as a real camera or as a failure of the depth capture.
This experiment does NOT validate camera-space geometry, world depth,
motion vectors, near/far planes, or FSR3 frame generation.
