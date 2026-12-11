# F7 sparse reprojection gate

The exact-stage engine camera/Depth correlation has passed the field:
3/3 nonidentity matrices, correct source epoch/serial/thread/extent,
and matching camera/depth change; CPU-only fixed-function state is
confirmed invalid. All 3 GPU copies are fenced and retired.

This phase tests the *first* actual depth-to-camera reprojection
hypothesis. No full-resolution pixel capture, no new GPU submission,
and no SDK/FSR3 work.

Retain only 1,600 already-read D24 values (6.4 KB) from the
existing 25x8x8 private depth patches and the previous 16-float
world-to-screen engine camera candidate. For the next F7 capture:
inverse current world-to-screen clip matrix (guarded, double precision),
unproject each current non-clear screen pixel and sampled D24 depth,
project to previous screen, and compare against prior D24 pixel only
if within one of the 25 small 8x8 patches. Discard out-of-bounds,
nonfinite, invalid-w, and clear-sky samples. Report overlap, observed
pixel depth error, and grid coverage, without disclosing raw pixels.

Assumption is explicitly a single non-authoritative D3D convention:
matrix stored row-major, column-vector multiplication, normalized clip
depth 0..1, clip Y up / screen Y down. No automatic hypothesis search,
which could manufacture reassuring matches. A moving camera may shift
all points away from tiny patch windows; 'insufficient overlap' is an
expected neutral outcome, not proof of bad camera or stale Depth.

Even a dense static-frame match does not certify geometric reprojection;
the next hard gate is moving-scene correspondences with adequate
coverage, then shader-camera convention/occlusion/HUD/world-phase proof.
No FSR3 launch or new GPU ownership is enabled.
