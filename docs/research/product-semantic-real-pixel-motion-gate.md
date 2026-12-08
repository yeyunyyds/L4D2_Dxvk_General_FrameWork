# Actual on-model pixel effect gate (not a quality claim)

Cross-matched uploaded Schema15 observer against user-provided LDGFModels
cache (HostPlugins.zip) using runtime name, source checksum and bone
count: 10 actual matching installed models.
Boomer (checksum 0a3516e0) observed LOD 1 or 3, while current Host
geometry preparation supports LOD 0 only: do not substitute another
LOD to invent precise geometry agreement.

CPU model-only raster replay, with the actual source camera/clip
matrices and verified consecutive EHANDLE poses, compared:
A camera-only flow (same current geometry at old camera);
B bone-aware flow (previous bone geometry at old camera).
For Spitter (checksum 6a9ebbf7), views 1/2, source 1920x1200,
at 480x300: 25,661 selected triangles, 96 rasterized triangles,
48 self-depth pixels. Additional bone motion p95=0.02754
preview pixels, only 0.11015 source-resolution pixels; there
were zero covered pixels above 0.5 source pixels. This is
NOT a plausible observable improvement for this sample.
For Witch Bride views 7207/7208, 854 covered preview pixels,
p95 of additional bone motion was about 0.0000227 preview pixels.
Prior statements of 129 changed-palette pairs were bitwise
comparisons, not visible-pixel displacement statistics.

The local offline comparison uses user-supplied LDG1 model meshes,
BoneToWorld times bind, actual clip matrices, perspective-correct
previous homogeneous-clip interpolation and a private per-mesh
self-depth test. It CANNOT certify native world-depth occlusion,
accepted original Present, correct final viewport color or any
generated FG quality advantage over the installed baseline.

scripts/semantic_pixel_gate.py is a strict stdlib-only CI barrier.
It requires p95 >= 0.5 source pixels, at least 5 percent of
self-depth covered pixels above 0.5, and >=100 covered pixels
even to call a sample a possible visible-model-motion candidate.
It cannot authorize output replacement or declare a quality win.
Only matched-original-frame A/B generated pixel comparisons,
alongside depth/HUD/cost/stability evidence, may justify release.

The next necessary development is a qualified visibly moving
actor pair at the correct cached model LOD; subsequently verify
the ordered native Present, scene-world-depth coverage, and
GPU resource fence ownership. No further generic whitelist
expansion or pointer-only sample accumulation should be mistaken
for pixel output progress.
