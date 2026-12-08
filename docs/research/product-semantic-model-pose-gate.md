# P5 native Studio geometry-to-pose submission gate

## Exact inputs reused

- Bounded pose history in integration/semantic/pose_history.h, which
  owns both snapshots and commits only on accepted, adjacent frames.
- Immutable, revision-keyed MDL/VVD/VTX-derived geometry and inverse bind
  normalization in integration/semantic/geometry_cache.h.
- Existing Vulkan semantic_motion.vert/frag accepts explicit bind-to-world
  current/previous palettes and indexed body-group draw ranges.
- Source x86 Studio Observer diagnostic wire's pose identity is a
  hash of game-observed pointers and header checksum; it is NOT a
  certified entity incarnation, hardware revision or native Present.
  The diagnostic view counter increments per RenderView, and must never
  be directly treated as a stable pose::Identity.view across frames.

## New CPU owner boundary

geometry_submission.h prepares an **owned** geometry+palette upload recipe
only when:
- exact current and adjacent previous device/generation/frame pair;
- valid aligned cameras; distinct owned current/previous depth and scene
  resources with matching extent and single sample;
- source-verified entity incarnation, exact hardware geometry revision,
  native main world pass, opaque depth writes and positive visible coverage;
- exact palette space known and pixel alignment/depth lifetime retained;
- strict main < model draw < world-depth < scene < Present ordering;
- immutable cached model revision and matching stable pose::Identity;
- nonconflicting complete current and previously accepted bone palettes;
- supported LOD/body model ranges, bounded draw count, finite normalized
  skinning matrices.

The resulting Batch owns two normalized bind-to-world palettes, indexed
draw ranges, shared immutable geometry and camera/depth identifiers.
On any failure it returns an explicit reason and clears the prior output.
The GPU renderer must STILL independently lease actual Vulkan handles
and only retire them at fence/timeline completion. A CPU Batch is not
permission to render, not a depth mask and never evidence that no other
uncovered geometry exists. No replacement of the legacy model mask.

No new Hook, game binary code, model raster duplication, graphics pipeline,
FSR3, Host extension schema, or installable artifact. This is a source
producer contract, not real L4D2 runtime evidence.

CI compiles native geometry-submission positive and negative paths under
strict C++17 and ASan/UBSan, including mismatched revision/incarnation,
view class, invalid phase, stale/reset frame, depth alias, failed Present,
unknown palette space, translucent pass and resource lifetime. Reuses
existing native job only; unrelated binary jobs stay skipped.

Next bottleneck: the real engine adapter must produce these exact verified
identity and visibility proofs (not from the current diagnostic hash);
then the existing motion renderer can be fed a valid per-frame GPU
resource lease. Until that source-backed proof exists, keep legacy GF.
