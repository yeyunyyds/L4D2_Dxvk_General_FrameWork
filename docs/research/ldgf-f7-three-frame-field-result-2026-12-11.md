# Three-frame F7 depth content: real offline result

Research-only field log: `LDGFHost(20261211-071657).log` (958 lines;
last line is incomplete). Tested the x86 stand-alone F7 producer and
x64 Host from CI run 48730599482, artifact
`LDGF-F7-Temporal-Depth-ONE-ZIP`.

All three native GPU snapshots were completed and fenced, all three
original source layouts returned and three private owners retired.
No GPU copy failure or quarantine occurred. Sample intervals use producer
serials 1, 46, 91. The Host read 24 F7 stage receipts, of which 23
complete F7->Present receipts are recorded; final log truncates during
a Present read, NOT an established failure.

| Seq | GPU copy elapsed ms | D24 min | D24 max | Full depth | Non-extreme | Varied tiles | 5-bit buckets |
|---|---:|---:|---:|---:|---:|---:|---:|
| 1 | 4.211 | 15767939 | 16777215 | 680 | 920 | 15 | 2 |
| 2 | 2.193 | 15699323 | 16777215 | 640 | 960 | 15 | 3 |
| 3 | 2.855 | 15699323 | 16777215 | 640 | 960 | 15 | 3 |

Spatial tile depth means (top row to bottom row, screen order).
Only 8x8 tile averages, not raw world pixels, are logged.

- Frame 1: `16777215 16777215 16777215 16777215 16777215`;
  `16777215 16777215 16777215 16777215 16537473`;
  `16746856 16627168 16777215 16659509 16537472`;
  `16279678 16279678 16279678 16279678 16279678`;
  `15776745 15776746 15776746 15776743 15776740`.
- Frame 2: `16777215 16777215 16777215 16777215 16777215`;
  `16777215 16777215 16777215 16582388 16777215`;
  `16284095 16536450 16777215 16582425 16387214`;
  `16243676 16243678 16243679 16243680 16243680`;
  `15708686 15708685 15708685 15708686 15708688`.
- Frame 3: **exactly the same 25 means and mid-depth counts as frame 2**.

Temporal differences: frame 1->2 changed 16 mean tiles, changed 3
non-extreme coverage tiles, maximum mean delta=462761 D24, 1 increase
and 15 decreases. Frame 2->3 changed 0/25 mean tiles and 0 coverage
tiles; maximum mean delta=0. Identical small summaries can result
from an unmoving camera/static scene, reused depth, or quantization;
do not treat them as evidence of stale GPU contents without an
independent camera/scene-motion witness.

A top band saturated at 0xffffff, a middle partially covered, and a
bottom band of non-extreme depth suggests meaningful camera-facing
raster structure, but geometry, Z convention, camera projection,
pre-HUD stage and motion vectors are NOT verified.

**Next:** read only well-bounded D3D9 View/Projection state in the Host
at each fenced F7 capture, report quality, finite/invertible/identity
and per-frame matrix changes, and correlate it with depth summary
changes. D3D9 fixed-function GetTransform may not reflect shader camera
constants; mark it a *candidate* and fail closed if untrustworthy.
No further GPU probes required for this initial correlation.
