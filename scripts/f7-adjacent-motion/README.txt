LDGF F7 STRICT ADJACENT-FRAME RIGID MOTION, OFFLINE RESEARCH ONLY
===================================================================

Directly extract the INNER ZIP's bin/ into the game root beside
left4dead2.exe after backing up LDGF Host DLL and hostplugin.ini.
This pilot replaces ONLY independent LDGF F7 x86 + x64 Host, not
DangoMusic, Bridge or DXVK. No installer; F7 key is NOT used.
Use only -insecure offline. Do not use VAC/public servers.

The standalone x86 producer briefly emits its first 24 VALID F7
postscene stage+engine camera events consecutively (no 45-frame gap).
The Host limits GPU COPY to MAX THREE snapshots total and refuses
the next frame unless the previous copy was fenced, source-returned,
retired AND matched a successful primary Present. Producer source
serials must be strictly adjacent, with no extra primary Present
between sampled frames. If this cannot be established it fails CLOSED
without retry and does not manufacture a consecutive frame pair.

Only on consecutive pairs does it compute CPU sparse background camera
motion in pixel units (current -> previous), from previously tested
25 x 8x8 D24 samples and exact-stage engine world-to-screen matrices.
It requires matching reprojected depth, records coverage/error and
motion magnitude; no GPU motion raster, no dynamic-entity velocity,
no HUD segregation, no FSR3 SDK dispatch, no generated Present.

IMPORTANT: three successive native GPU copies may cause noticeable
three-frame stalls, and could cause game/driver instability. The
research branch is opt-in and NOT suitable for normal gameplay.

Host log:
 LDGF_F7_ADJACENT_CONFIG enabled=1
 LDGF_F7_ADJACENT_PRESENT paired=1...
 LDGF_F7_SPARSE_REPROJECT seq=2,3 ...
 LDGF_F7_SPARSE_MOTION seq=2,3 ...
 LDGF_F7_ADJACENT_REFUSED reason=... (clear failure, never retry)
 LDGF_F7_GPU_COPY schema=2 seq=1..3 ...
 LDGF_F7_GPU_RETIRED ... for each successful copy.

The first real-world sparse reprojection result is still pending.
These are camera-only motion CANDIDATES and cannot qualify as FSR3 inputs.
