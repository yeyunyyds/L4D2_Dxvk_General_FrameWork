# P9 — Single-model entity identity from existing Studio DrawModel

Source (pinned mirror): src/public/engine/ivmodelrender.h defines
ModelRenderInfo_t with Vector origin (12 bytes), QAngle angles (12),
IClientRenderable* pRenderable at offset 24. Existing exact
studiorender(10).dll single DrawModel detour return RVA 0x6A35D
already copies the first 36 bytes and stores s.entity from +24.
Uploaded schema13 log: 784 COHORT kind0 single-model full palettes
for survivors, infected and common infected, versus only 176
Array2 COHORT records mostly C_DynamicProp/C_WeaponSpawn.
Current kind0 identity=0: this is the correct next bottleneck.

Reuse **existing** sparse and COHORT Studio single path, not a new
hook. Only on caller RVA=0x6A35D, verified outer RenderView,
complete 36-byte source prefix, and aligned nonzero pRenderable:
read one client IClientRenderable vptr via bounded ReadProcessMemory
and exact resident SHA-locked client .rdata; match one of seven
independently RTTI-verified client classes (by renderable vptr).
Then require its primary complete-object vtable at pRenderable-4,
and exact pinned in-memory virtual bodies
GetIClientUnknown (RVA 0x194c0) / GetRefEHandle (RVA 0x42110)
before reading candidate +0x178 CBaseHandle field as by-value
slot (12 bits) and serial (20 bits). This is the **same** trusted
witness used for Array2; only Array2 requires a second
IClientModelRenderable pointer coherence and vtable pair.

Both paths continue to fail closed on unknown client classes,
foreign engine static props, invalid EHANDLE and suspicious pointers.
No virtual function calls, data retained across render callbacks,
new rendering hook, shader, GPU buffers or GF activation.
Schema 14/Observer 0.2.4 logs kind0 SAMPLE/COHORT
handle_status, client_class, ref_handle/slot/serial, enabling the
first same-entity adjacent-view test for individual infected actors.
This does NOT prove native Present, complete actual model asset
version, scene-depth pixel coverage, or borrowed GPU matrix lifetime.
Only the next actual game session can validate which special infected
and survivors satisfy the exact whitelist.
