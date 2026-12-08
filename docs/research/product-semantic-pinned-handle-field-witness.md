# P7 — Native model handle field witness without new detours

The new uploaded user log (3)(2), schema 11: 96 full kind2 samples,
96 direct Array2 source callers / outer RenderView, 92 client DLL
.rdata vptr-pair positives, 4 negatives. The other four samples are magazine rack/snack machine models.
Independent RTTI resolution against the previously supplied exact
engine(5).dll (SHA256 d4518007...ecc1db3) identified a unique
engine load base of 0x0E470000. Their two vptrs 0x0E806D2C and
0x0E806CD0 correspond to engine CStaticProp at respectively
RVA 0x396D2C (RTTI subobject offset 4) and RVA 0x396CD0 (offset 12).
They are legitimate engine-owned static-prop objects, not broken
client pointers, and must NOT be decoded as C_BaseEntity or EHANDLE.

Offline reverse mapping the 92 positive client IClientRenderable vptrs
to the EXACT uploaded client(6).dll PE RTTI tables identifies a single
ASLR load base of 0x27320000, with 7 observed classes:

1 C_DynamicProp, IClientRenderable RVA 0x559DD4, primary RVA 0x559E8C
2 C_BaseCombatCharacter, 0x5436DC, primary 0x543794
3 C_WeaponSpawn, 0x5B22A4, primary 0x5B235C
4 C_Infected, 0x60BB7C, primary 0x60BC34
5 C_ServerRagdoll, 0x580BAC, primary 0x580C64
6 C_BaseAnimating, 0x54197C, primary 0x541A34
7 C_Witch, 0x60C574, primary 0x60C62C

For all 7, the class's MSVC RTTI COL marks IClientRenderable
subobject offset 4 and primary IClientUnknown subobject offset 0.
The primary vtable slot 2 points to exact shared function
client RVA 0x42110: bytes 8d 81 78 01 00 00 c3
(lea eax,[ecx+0x178];ret), matching source
C_BaseEntity::GetRefEHandle. IClientRenderable slot 0 points to
client RVA 0x194c0: bytes 8d 41 fc c3
(lea eax,[ecx-4];ret), matching source GetIClientUnknown.
Therefore a *candidate* handle field resides at
(renderablePointer-4)+0x178, independent of pointer-hash identity.

This updates only the already-existing sparse Studio Observer
sampling hook: after the exact pinned client file SHA is checked,
verify the in-memory method code bytes once, require both observed
client vptrs match the exact pinned per-class pair, then read the
candidate complete object's primary vptr and verify its pinned
primary-class table and the two virtual method addresses.
Only then read one aligned bounded DWORD at the candidate CBaseHandle
field; reject invalid 0xffffffff and entry slot zero. Log both
serialized slot (low 12 bits) and incarnation serial (high 20 bits)
as candidate proof. Never invoke the virtual functions.
Existing class outsiders are rejected; the probe cannot infer their
identity. This avoids new Hook, native dispatch, shader changes,
additional GPU resources or global frame caches.

This is a positive *static-layout plus synchronous field witness*,
not an authoritative native lifetime lease: game code could recycle
objects or modify handles after observation; user logs are sparse.
A CBaseHandle alone cannot assert that the model draw covered
any scene depth pixels. Keep identity_verified=0 (full semantic
model motion still untrusted) and continue legacy GF fallback.
At next sample only: compare repeating handle raw/serial across
views, check class and model revision continuity, then bind to the
already-existing pose history as observed evidence. Stage depth
visibility and GPU leases are still independent gates.

## Log completeness

The archive contains schema 11 sampled data through t=120 seconds, not a DONE trailer. Its view and bridge counters cease advancing by t=115, so its logging duration is less than the requested 180 seconds. Nevertheless all three sparse sample categories reached their 96-row cap, 96/96 Array2 palette reads were finite, and the client/engine class split above covers all observed Array2 samples. No game crash or accepted native Present can be inferred from this log's missing trailer alone.
