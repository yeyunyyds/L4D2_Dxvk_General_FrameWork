# Fused custom GF direct camera seed

847ff7c CI 47969731912: legacy/source-specialized full shader parity 24 cases,
348960 equal bytes, no Vulkan validation errors. All three compilation
configurations passed. This commit removes the previous unused resident
camera candidate allocation, descriptors, pipeline and dispatch. Frozen
standalone Camera Core and Schema 11 remain available for their original
research use.

In a source-built custom GF only, optional LDGF_RESIDENT_DIRECT_CAMERA=1
adds current->previous and previous->current transforms from the existing
camera matrices to the original uniform block (128 bytes appended, old
416-byte prefix preserved). Exact adjacent prior S_OK frame, existing history
and matching scene target checks remain necessary. The original shader is
still the default build. No provider or FSR3 modification, no output format
or descriptor changes. Source-built provider flag remains off and shader
explicitly excludes provider export from the new matching seed.

Direct projection uses a finite homogeneous transform with positive W,
valid depth and in-bounds destination. Uses existing custom FG integer
pixel-lattice convention, NOT the standalone camera snapshot's half-pixel
convention. The candidate supplies only the cameraOther search seed;
invalid direct projection falls back to the existing two-transform path.
Existing patch scoring, confidence/roundtrip, foreground and occlusion
checks all remain. No static-geometry inference from depth agreement.
Do not claim exact bone motion, native source authority or better image
quality. The optional path removes one 4x4 project operation per successful
direct seed at the expense of validation; performance not yet measured.
No new images, independent dispatch, copy, wait or readback in product code.
The previous experimental 35.16 MiB output texture is removed; not an
improvement relative to released FG, which never had it.

CI preserves complete 24 legacy/source output comparisons, adds identity
direct-path comparisons, and tests 12288 direct helper projections via
a test-only shader build and independent CPU affine oracle (two directions,
three shifts, positive/negative W, clear depth, screen bounds). Production
source SPIR-V does not contain test-only output. Fixture still synthetic,
not actual game depth or native camera phase. Source-built production
packaging and full real ResidentFg output/quality test remain pending.
No hooks, LDB, Observer, FSR3 or release changes. No new download.
