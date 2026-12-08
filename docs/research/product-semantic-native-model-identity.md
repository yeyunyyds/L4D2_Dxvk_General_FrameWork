# Model source identity — narrow source-to-motion bridge

Pinned mirror: dreadcraftteam/left4dead2_src at
c6e36f88f0ce10ee115451060d56d3efe0b46c82.
- src/public/const.h has MAX_EDICT_BITS=11, NUM_ENT_ENTRY_BITS=12,
  4096 entry slots, 20-bit serial and invalid 0xffffffff.
- src/public/basehandle.h CBaseHandle::ToInt, GetEntryIndex,
  GetSerialNumber use those exact bits.
- src/game/client/modelrendersystem.cpp AddModelToLists obtains a
  C_BaseEntity via m_pRenderable->GetIClientUnknown()->GetBaseEntity().
  C_BaseEntity::GetRefEHandle returns its m_RefEHandle.
- ModelRenderSystemData_t stores the renderable in the *client*
  high-level producer. The low-level StudioArrayInstanceData_t
  is a different struct; the diagnostics at +72 of the 96-byte fastpath
  record may contain an IClientRenderable POINTER and must never be
  treated as a CBaseHandle or incarnation.
- Model mode MODEL_RENDER_MODE_NORMAL=0 and
  STUDIORENDER_DRAW_OPAQUE_ONLY=0x01. Shadow depth uses render mode 1,
  even when the bitmask also contains opaque-only.
- Source Renderer may queue DrawModelArray2; intercepted lower-level
  ordinal and RenderView diagnostic serial cannot certify native Present.

native_model_identity.h encodes a *verified upstream observation* into
stable pose::Identity: entry+1, serial+1, immutable triple-asset digest
fingerprint, stable main-world view class, and exact LOD/body/skin.
Never use game pointer address, index-only handle, model path, or Studio
diagnostic hash as identity. A change in serial, bound assets, LOD,
body or skin invalidates temporal matching. The 64-bit FNV fingerprint
is only an internal stable lookup key; authoritative full MDL/VVD/VTX
content SHA validation and revision comparison remain mandatory.

prepareNative() uses this source-aligned record to populate only
entity incarnation and model revision inputs to existing
geometry_submission::prepare(). **It does NOT infer** actual visible
coverage, world-depth completeness, native main phase, or GPU lifetime
from opaque draw requests. The existing independently verified proof
fields for those facts remain untouched. The installed game client's
binary ABI for the source chain is not verified; all inputs default
untrusted. No new hook, x86 interface dispatch, engine pointer
dereference, version, Host, Vulkan resource or FSR3 code.

CI uses one strict native test covering 12-bit entity entry, 20-bit
serial, entry reuse, geometry replacement, body/skin, shadow/stencil,
unknown binary ABI, wrong matrix/view class and empty revision;
AddressSanitizer/UBSan runs on the same code. No real game tests until
the high-level model-render producer is connected and its ABI
verified against the installed client.dll.
