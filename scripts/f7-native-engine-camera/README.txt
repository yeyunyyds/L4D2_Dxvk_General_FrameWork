LDGF F7 NATIVE ENGINE CAMERA CORRELATION (RESEARCH, OFFLINE ONLY)

This build adds an x86 LDGF F7 producer with an independent, SHA-pinned
VEngineClient013 camera-matrix observation at the SAME post-scene F7
callback that produces the verified Color/Depth metadata. Type 9 is sent
immediately before the existing Type 8 F7 stage packet. The Host pairs
them strictly by epoch, serial, thread, dimensions, and Host ordering.

This DOES NOT replace or depend on DangoMusic. The x64 Host keeps the
previous 3x HDR+Depth private GPU snapshots, 25-tile readbacks, source
fence/return and immediate retirement. No new GPU work is added.

Close game, back up Host DLL/INI, extract the inner ZIP bin/ into the
game root. Works only on the SHA-pinned client and engine versions.
Missing engine profile is logged as camera unavailable and DOES NOT
disable the existing F7 Stage/depth witness. Do not force offsets.

Host log:
  LDGF_F7_ENGINE_CAMERA_SAMPLE schema=1 seq=1..3
  LDGF_F7_ENGINE_CAMERA_DELTA schema=1 seq=2,3
  LDGF_F7_ENGINE_DEPTH_CORRELATION schema=1 seq=2,3
Along with three GPU_COPY/DEPTH_PIXELS/GPU_RETIRED entries.
Plugin log: LDGFF7Stage.log (may close before gameplay if started late).

This only establishes same-callback candidate matrices from pinned
engine interface. It does NOT certify game shader constants, motion
vectors, projection-to-depth agreement, HUD boundaries or FSR3 readiness.
Do not install on VAC/public servers. Use -insecure offline.
