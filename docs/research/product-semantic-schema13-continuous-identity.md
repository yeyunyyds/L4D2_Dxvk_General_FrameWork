# Schema 13: actual verified-handle pose continuity

Analyzed prior user-uploaded LDGF-Studio-Observer (5).zip as an offline
research artifact; the raw user log is not committed. Log SHA-256:
d3f1969512281dabee0b6e0b0fbcd8b64d99b964b52f32c218f641a034ac0542.
It records observer schema=13, client_handle_code_match=1, 40 COHORT_VIEWs,
176 COHORT kind2 (96-byte grouped Studio Array2) records. Among them:
status 6 = 128 independently version-gated client EHANDLE field reads,
status 7 = 24 rejected mismatched client interface pointers (their
observed raw pointer delta is 8 rather than verified C_BaseEntity +0x634),
status 1 = 24 class not covered by the seven-client-class whitelist.
There were 17 distinct qualifying raw handles.

Across truly consecutive *outer RenderView serials* on the same thread,
with matching raw EHANDLE incl serial, same client class, checksum, MDL
header address, hardware address, LOD/body/skin/bone count and name:
108 adjacent identity pairs involving 13 distinct entities. Full 3x4
palette changes for 73 of these pairs, and root translation above
1e-4 scene units for 7. All successful pairs kept identical
geometry-signature fields; zero same-view duplicate identities and zero
identity revision conflicts in this dataset. At least one dynamic
prop translated over seven consecutive views.

Critical limitation: 116/128 valid records are class C_DynamicProp,
12/128 class C_WeaponSpawn. This is a **static/world-prop-oriented**
Array2 render path, not the single-model kind0 route that carries
the bulk of active infected/survivor skeletal drawings: 784 full
kind0 COHORT palettes currently have no verified EHANDLE observation.
The missing DONE trailer (log ends at t=135, while observer is configured
for 180 seconds) must not be misreported as a crash.

scripts/semantic_handle_cohort.py now reproduces this evidence
deterministically from any Schema 13 archive. It explicitly fails
closed on malformed palettes, stale/reused serials, duplicate
same-view identities, changed model signature, non-adjacent views or
wrong render thread. Passing is *not* authority to feed the GF:
source MDL/VVD/VTX bytes, actual native Present interval, depth
occlusion and GPU resource leases remain unverified.

Next priority: source-backed identity witness on kind0 single-model
draws using ModelRenderInfo_t::pRenderable at byte +24 (pinned mirror:
src/public/engine/ivmodelrender.h). Reuse proven class/primary-vtable
verification and bounded EHANDLE field read inside existing Studio
single draw hook, WITHOUT adding a hook. Every non-whitelisted
class/view or nonmatching loaded binary must stay untrusted.
