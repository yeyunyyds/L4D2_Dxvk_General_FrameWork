# F7 consecutive native GPU Color+Depth & sparse rigid-motion: success

Field `LDGFHost(20261211-094203).log`, generation=2,
exact-stage independent F7 x86 producer and x64 Host from Actions
48755220499. This is a strictly **offline experimental** result.

## Completed consecutive-frame lifecycle

- Startup menu-to-map reset: `LDGF_F7_ADJACENT_RESET rearmed=1 attempted=0 disabled=0 quarantined=0`.
- 24 F7 stage -> primary Present pairs, exact serials 1..24,
  `ordered=1 backend_ok=1 stage_complete=1 present_complete=1
  same_depth=1 same_extent=1`; the source HDR Color and Present
  backbuffer differ as expected (`same_color=0`), with different
  formats (`same_formats=0`).
- Exactly 3 private Color RGBA16F + D24S8 GPU copies from consecutive
  serials 1,2,3: 3.781, 2.789, 2.246 ms measured one-shot.
  Fence completed and source layout returned 3/3, private owners
  retired 3/3, Present gate `paired=1` 3/3.
- No `LDGF_F7_GPU_COPY_REFUSED`, `LDGF_F7_GPU_QUARANTINE`
  or `LDGF_F7_ADJACENT_REFUSED`. No SDK dispatch or generated Present.

## Camera and depth correlation

Each camera candidate was ready, exact producer epoch/serial/thread/size,
finite and nonidentity. Both engine view and world-to-screen matrices
changed on transitions 1->2 and 2->3.

| Seq | Source stage UID | Primary Present UID | Mid-depth /1600 |
|---|---:|---:|---:|
| 1 | 9176306 | 9179050 | 920 |
| 2 | 9196055 | 9198038 | 940 |
| 3 | 9215011 | 9217246 | 960 |

Sparse reprojection:
- 1->2: 940 non-clear current pixels, 556 project within previous
  viewport, but **0** land inside previous 25 tiny 8x8 sample
  patches. Insufficient spatial overlap; no accuracy conclusion.
- 2->3: 960 current non-clear pixels, 960 in-bounds, 17 actual
  patch correspondences spanning 3 tiles; 17/17 pass the
  research depth agreement threshold, average absolute normalized
  depth error 2.1551388e-16, maximum 5.5511151e-16.
  Sparse camera-only displacement: mean dx=-5.7011e-12 px,
  mean dy=+7.2823 px, maximum length 7.498 px.

This is strong evidence that a rigid-camera reprojection convention
can produce nontrivial correlated motion on consecutive frames; the
17 sparse correspondences are not a statistical guarantee of general
geometry, precision, dynamic-object vectors, HUD separation, occlusion
or FSR3 suitability. Depth agreement may be easier on a common plane.

## Architectural next step

Current `tryF7TemporalGpuCopy` destroys each F7 private snapshot
immediately after its fenced 6400-byte readback. Thus the existing
`fsr_gpu_convert.h` GPU R32F-depth / RG32F-motion shader cannot
simultaneously access two adjacent *live private* depth images.
Address this lifetime incompatibility directly: hold at most 2
fenced and returned private F7 snapshots across the confirmed
primary Present boundary, add an explicit **scene-only** converter
mode that does NOT fake the unlike-format Present BGRA8 resource as
an HDR Color snapshot, execute just the GPU R32F/RG32F conversion
with the known adjacent candidate matrices, then fence and retire
every dependency. Keep absent SDK, HUD, Present injection and
dynamic-entity motion unambiguously unverified.
