# LDGF Studio Draw Witness — first live candidate handoff

**Adapter:** reuse LDB experimental `research/v136-host-extension` at
`84784fada8eebb864a4a63d4cbc8df3e4a1dc2ee`. Official LDB v1.3.7
does not expose the LDGF plugin endpoint and must remain unchanged.

The previous offline run proved Camera + FrameObservedView association
(192/192) and received 111 associated EHANDLE poses. It did not independently
prove which exact Studio draw submitted each pose, let alone native
main-world depth coverage.

## Implementation

The existing, PE-checked x86 Studio hook now publishes the new
`StudioDrawType=6` candidate **immediately before** the matching Type3
VerifiedPose, using the same `ldb_extension::IStream` lease and channel.
The bounded wire transports exact raw EHANDLE (entry + serial), Studio
RenderView ordinal, model checksum, LOD/body/skin, bone count, Studio flags,
pinned caller RVA, exact 64-byte model name, and checked client class/handle status. No raw game
pointers are transported.

The x64 Host independently requires single DrawModel RVA 0x6a35d or direct Array2 RVA 0x6a7a1 (flags=1); the queued Array2 RVA 0x681ce is rejected.\n\nThe x64 Host keeps one pending candidate per device and uses a one-shot
receipt that compares all pose identity and variant fields, the exact model-name bytes, plus increasing
Host command UID. A new Camera, Reset, Present or interrupted pose clears
the candidate; replay or wrong candidate cannot be promoted. Only an
associated Camera/View envelope **and** matching Studio candidate can
allow the bounded diagnostic Type3 pose into existing temporal history.
`LDGF_STUDIO_DRAW` and `studio_draw_associated` identify results; the new Host log identifies itself as Schema 13.
`scripts/analyze_ldgf_handoff.py` aggregates both counters.

All values remain **Studio candidates**:
- The pinned direct/queued Studio caller and client EHANDLE do not attest
  a high-level `CModelRenderSystem` main-world draw.
- Checksum is only a 32-bit MDL checksum, not a trusted live asset revision;
  MDL/VVD/VTX full byte identity is not proven.
- The RenderView ordinal is *not* a unique native Present frame.
- No positive world-depth, Vulkan image/queue/fence ownership, pixel mask,
  real GPU geometry velocity, FSR3 SDK dispatch, or RT is enabled.

## Next in-game acceptance

Use a matching x86 Producer and x64 Host Plugin built from the same
research commit, together with the pinned matched experimental Bridge
Client/Host pair. Do not mix earlier Host and newer Studio Producer;
the former does not recognize Type6. Test offline/non-VAC only. Record:
- `LDGF_STUDIO_DRAW` entries with `stage=studio_candidate`;
- `LDGF_POSE_EHANDLE` with both `camera_envelope_associated=1` and
  `studio_draw_associated=1`;
- any `stored=0`, `rejected`, or `LDGF_POSE_PAIRS` anomalies.

Only afterwards should we take on independently verified live-model
revision and native render-pass authority, then private GPU raster resource
lifetime. A Type6 match must never set `nativeFrame`, `meshRevision`,
`worldCoverage`, `queueLease` or `gpuLifetime` admission gates.
