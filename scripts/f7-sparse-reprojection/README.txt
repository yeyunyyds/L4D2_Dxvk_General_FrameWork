LDGF F7 SPARSE D24 DEPTH REPROJECTION — OFFLINE RESEARCH

Close the game. Back up previous LDGF Host/hostplugin.ini.
Extract the INNER ZIP's bin/ directly beside left4dead2.exe.
DangoMusic, Bridge, DXVK, and original verified independent x86 F7
plugin are NOT rebuilt or modified. No need to press F7.

Exactly three previous F7 HDR/Depth snapshots are retained as behavior.
Each fenced D24 25-patch readback already copies only 6,400 bytes.
The Host now reuses those same 1,600 CPU depth values and the exact-stage
engine-camera matrices to test sparse previous/current reprojection.
Only one small CPU sample frame is retained (no persistent Vulkan image).
There is NO new Vulkan queue submission or new shader compilation.

Inspect in LDGFHost.log:
 LDGF_F7_SPARSE_REPROJECT seq=2,3
 - nonclear_current: valid current geometry-depth test inputs
 - projected_inside: projected in prior camera clip rectangle
 - overlap: current points landing within a previous 8x8 patch
 - agree/disagree: normalized depth error <=/> 0.002
 - covered_tiles: previous depth patch count having candidates
 - coverage_sufficient: at least 16 overlap pixels and two patches
 - overlap_insufficient=1: no conclusion from sparse coverage.

Assumption is FIXED for this test (not auto-tuned to 'best'): row-major
world-to-clip, column vectors, D3D-style NDC Z=depth 0..1, Y-down
screen transform. If the engine uses different projection, it can fail.
Even high agreement does NOT prove HUD exclusion, motion vectors, correct
scene geometry or FSR3 input quality. Offline -insecure only.
