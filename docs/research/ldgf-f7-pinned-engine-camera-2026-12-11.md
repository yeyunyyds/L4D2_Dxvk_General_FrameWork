# F7 exact-serial engine camera witness

## Prior field result

`LDGFHost(20261211-074406).log` confirms all 3 F7 private HDR/Depth
copies fenced and source-returned (1.589, 1.144, 1.223 ms), all 3
D24 depth-content readbacks non-flat, and all 3 private owners retired.
The host's D3D9 `GetTransform(VIEW/PROJECTION)` returned S_OK but
two identity matrices in all three frames, with zero delta while depth
changed 16/25 tiles from frame 1 to 2. Those fixed-function states
cannot serve as a shader-camera source.

Existing separately emitted Studio Observer CameraType observations
are also NOT suitable for naïve pairing: observer's sampled camera
stream stopped at an earlier Host UID, while F7 snapshots 2/3 were
later. Reusing last camera is stale data. These do not show that engine
camera matrices are stationary.

## New narrow field gate

Independent LDGF x86 F7 postscene producer calls two already-studied
VEngineClient013 matrix getters only when pinned engine.dll SHA and
the five known interface slots exactly match. It never modifies
game client virtual tables or D3D resources beyond its existing
verified hook. Validated, by-value 160-byte Type 9 status+matrix
candidate is emitted synchronously before Type 8 F7 stage, with the
same epoch, serial, thread and extent.

Host only uses a Type 9 if it immediately precedes a matching Type 8
(maximum Host UID distance 4), with identical epoch/serial/thread/size;
anything else cannot become the camera for that F7 image. It logs
matrix content digests and deltas, not raw float positions, and only
compares sampled depth if a matching current camera exists. Failure of
the matrix probe leaves existing 24 F7 Stage and three private GPU
depth snapshots working.

All camera values remain only candidates, not actual shader-state
proof. Never claim these are authenticated view/projection semantics,
motion vectors or FSR3 inputs without independent pixel-space
reprojection checks. All code is independent of private engine source.
