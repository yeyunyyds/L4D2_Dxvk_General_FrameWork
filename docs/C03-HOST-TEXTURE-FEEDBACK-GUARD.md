# LDGF C03: native Host texture feedback / binding identity gate

**Research only.** Defaults OFF, not an independent HUD Alpha certificate,
not a generated FSR3 input, and not a working Layer Present path.

## A real correctness gap after PR #22

Previous black/white shadow Draws hash the same original Draw function and
arguments three times. That hash does not prove the *D3D9 textures read by
those Draws* actually remain identical, nor that none of the bound mip/face
surfaces aliases the original backbuffer. A pixel shader may read different
data on the black and white private targets; a deterministic function
argument hash cannot diagnose that.

A native GPU VkFence only guarantees the incorrect draws completed, not
that the source color pair corresponds to the same UI.

## Concrete implementation

In `fsr_c03_texture_feedback.h` the Host uses public D3D9 COM methods
only, after its original RT/backbuffer identity has already been checked.

1. Inspect all 16 pixel texture slots and four vertex texture slots
   (`D3DVERTEXTEXTURESAMPLER0..3`) via `GetTexture`. Each returned COM
   interface reference is owned for the duration of exactly one original
   Draw triple.
2. Compare canonical `IID_IUnknown` identities for each bound resource.
   For every 2D texture mip or cube-map face/mip, obtain its actual D3D9
   surface and compare it to the *original backbuffer surface*.
   A matching resource, missing surface, invalid API result, unrecognized
   texture type or exceeded **128-surface maximum** rejects shadow
   replay, before either extra GPU Draw can begin.
3. Record a bounded per-Draw fingerprint of the actual bound texture
   identities, not merely Draw arguments.
4. Before and after **each private Draw** check that the actual native
   texture bindings match the captured originals. A change invalidates
   the whole candidate; original texture sources are restored with
   SetTexture before the original game Draw. Failure to restore prevents
   calling the original Draw into an unverified D3D9 state.
5. The existing same-device ordering gate now wraps the actual original
   `IDirect3DDevice9::SetTexture` (public slot 65), in addition to four
   Draws, six invalidating non-Draw operations and query Create/Issue.
   A normal SetTexture **between Draws** is permitted: UI atlas switching
   is not itself a side effect and should not disqualify the entire UI
   tail. A foreign-thread SetTexture cannot interleave between black,
   white and original Draw.

All probes are deliberately bounded, with 20 stages, at most 16 levels per
texture and 128 surfaces total per Draw. The extra D3D9 API/COM calls
may be expensive; they are **research-only opt-in** and require a combined
in-game profiling run to measure overhead. The previous 3-slot native
GPU copy and resource-fence policy is unchanged.

## Offline validation

Native Win64 synthetic-COM tests exercise the actual public
`Device9::GetTexture` vtable, `Device9::SetTexture`, texture GetType,
GetLevelCount, GetSurfaceLevel and cube-map GetCubeMapSurface methods.
They verify an independent texture is accepted; a genuine original-RT
alias in a 2D mip, **cube face 5**, or the fourth vertex texture stage
is rejected; a failed GetTexture / excessive mip count / unsupported
resource is rejected; changed source bindings are detected and restored
through the real typed original SetTexture call exactly once.

The existing native Win64 MinHook fixture now installs **seven**
non-Draw hooks (six invalidating render mutations, one allowed
SetTexture state transition) and verifies the original SetTexture
is forwarded once during an active UI tail without invalidating the
candidate. Real Host DLL compile and loader regression are also run.

## Limits not disguised by the new check

- Public D3D9 COM identity cannot establish that two different wrapper
  objects do not share the same underlying native Vulkan image or memory.
- Shader-dependent sampling outside the bound D3D9 texture list,
  GPU side effects, driver-dependent state changes, and original/white
  blending semantics are not fully verified.
- CPU/COM cross-thread gate cannot certify arbitrary Vulkan queue
  execution or harmless effects on other native APIs.
- The first alpha-blended Draw is still merely a heuristic HUD boundary.
- The third GPU input remains the ORIGINAL pre-HUD scene candidate, **not
  an FSR3-generated frame**.

Consequently C03 retains `researchOnlyUnproven=true`,
`replayProven=0`, `alphaAuthorized=false`, and a **zero independent
UI alpha eligibility mask**. No FFX/Layer Submit, no generated Present.

Do not request a separate real-game test for this one subnode. Include
this optional proof and its performance counters in the one coordinated
LDGF field run only after the rest of the FSR3 mainline is ready.
