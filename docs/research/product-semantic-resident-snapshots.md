# P4/P5 bridge: resident depth snapshots, no extra engine capture

Schema 11 (bc16653) live pilot is the retained capture/performance baseline.
This change does not modify its DLL, the Observer, LDB, current product
renderer, or FSR3. It does not claim source-phase certification.

## Existing product path (inspected at bc16653)

- integration/ldb/frame_generation.h: sceneCopy (856–879) captures CurrentDepth
  through transfer, binds the candidate camera, then marks scene available.
  nearBegin/nearCopy capture separate viewmodel state. The existing phase is
  heuristic, not a verified complete world-depth boundary.
- tools/resident_frame_generator.h: OwnedImage (82–91) tracks view/layout/
  aspect/format. Allocation (708–752) already creates sampled native depth
  views. copyInto (879–900) copies into an owned snapshot and transitions it
  to SHADER_READ_ONLY_OPTIMAL. advance (1296–1303) swaps current/previous.
- generate (908–1105) already owns command recording, descriptor lifetime,
  previous/current images, and submissions. The provider input ring separately
  owns exported slots. Do not expose raw resource handles through a new ABI,
  create another history ring, or reuse a slot before its GPU consumer retires.
- shaders/frame_generate.comp already produces normalized provider motion and
  depth. Candidate motion uses pixel displacement plus two validity channels;
  it is NOT ABI-compatible with that output. Do not copy it straight into a
  provider slot or assume depth agreement identifies static world geometry.

## Implemented candidate

semantic_camera_snapshot.comp reads the two already-sampled depth images and
writes only RGBA32F candidate motion (xy previous-minus-current pixels, z
depth agreement, w projected). Same camera-core math and 80-byte push ABI,
three descriptors (0 current sampler, 2 output, 4 previous sampler).
No depth conversion destination, extra depth history, statistics or
readback in the shader. Extent mismatch outputs unknown. Existing Host
camera_core.comp is unchanged. No extra copy of native depth is needed
if an eventual resident caller really supplies its existing views.
At 1920x1200, avoiding one extra pair of R32F history images avoids
18,432,000 bytes of duplicate allocation (~17.58 MiB), conditional on the
future adapter. This is not a measured reduction in current product VRAM.

CI tests actual D32_SFLOAT sampled depth-aspect image views, not just a
color-format R32F texture, against independent known affine offsets,
previous-depth mismatch, clear depth, outside screen and no history.
Readback occurs only inside the standalone fixture. D24S8/D32S8 and actual
installed game capture formats remain to be confirmed. CI runs core only,
no downloadable DLL or extra test package. No real-game performance claim.

## Concrete integration decision

Use the existing ResidentFg owner and command stream, not a parallel
diagnostic Host. First establish that the existing depth capture and
native camera describe the same primary frame, conventional depth encoding,
full viewport, same projection and retained exact adjacent history. Then
record the candidate in that owner or fold the math into its existing
compute pass, before releasing/reusing histories. Keep existing provider
and protection paths unchanged until an explicit later integration decision.
Source mirror alone cannot certify native snapshot timing. Do not make
another diagnostic schema, nor add a redundant full-screen dispatch by
default. Native visibility of models remains a separate unsolved gate.
