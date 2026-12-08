# P4 real-resource pilot (Host schema 11)

Prior 78ff9ca CI 47962498939: 4921 pixel tuples, seven cases, no mismatches
or validation errors, only core jobs ran. Hardware B580 no-stat evidence
already archived in product-semantic-camera-core.md.

The next missing result is real DXVK depth-copy and private compute cost.
This pilot uses the existing previously tested Host interop and ordered
Studio camera marker, exact phase 2,1,1, bounded existing cohorts. It binds
the actual tested four-descriptor camera core; removes stats SSBO,
readback, phase comparison and raster from this build, without changing
the diagnostic wire. Source image change also invalidates temporal history.
Existing copy/restore/fence protocol remains synchronous. Neither actual
world-depth completeness nor camera-only pixel accuracy is certified by
successful execution; no generated frame is presented. The intended
source-aligned stage still needs runtime evidence. No new hook, producer,
bridge, provider, FSR, geometry cache, or full product release.

CI builds only the Host for this change (plus routing and Host prerequisites).
No unrelated downloadable replay, Observer or game/geometry tools. The
Host build inputs are internal SPIR-V. Preserve frozen Schema 10 for
research comparisons. User installs one DLL and returns one log. Stop after
real-resource timing validation; do not turn this into a new series of
diagnostic schemas.
