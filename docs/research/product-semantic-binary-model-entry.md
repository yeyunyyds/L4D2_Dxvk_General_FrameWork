# User-supplied binaries: exact client model dispatch preflight

Reuse of previously uploaded modules, no request to re-upload:
- client(6).dll, SHA256 4d01ed9fb856d57ce549b8587c386f361083ee581b001295fac0eff4c835d52d, PE32 i386.
- studiorender(10).dll, SHA256 a7efe8304d0e0bb5cfa87193d234670ea59ead1323d43a10da60b2fbd6f65d14, PE32 i386.
- engine(5).dll, SHA256 d451800729322f25bfc65d58a408edb4f4243a8ea8c26fabccbba4bc7ecc1db3, PE32 i386.

Binary evidence (client SHA fixed, file-relative RVAs not ASLR runtime VAs):
- MSVC RTTI TypeDescriptor '.?AVCModelRenderSystem@@' at RVA 0x6d7a88.
- CompleteObjectLocator at RVA 0x692358, secondary interface offset 0x0c.
- COL pointer at RVA 0x577bf0, IModelRenderSystem vftable RVA 0x577bf4.
- First four methods RVA 0x144ac0 (DrawModels), 0x144dc0
  (ComputeTranslucentRenderData), 0x1439f0 (CleanupTranslucentTempData),
  0x142440 (GetFastPathColorMaterial). First method has two direct
  absolute references to its exact 'CModelRenderSystem::DrawModels'
  diagnostic label, at RVA 0x144b11 and 0x144b60.
- This supports the pinned source's IModelRenderSystem interface routing
  and DrawModels calling shape, without assuming a fixed module load
  base. It is NOT proof that the installed source mirror is identical
  or that this method already obtains CBaseHandle.

The source client ModelRenderSystemData_t holds IClientRenderable*, and
AddModelToLists() gets C_BaseEntity through
m_pRenderable->GetIClientUnknown()->GetBaseEntity(). The supported source
CBaseHandle provides 12-bit entry plus 20-bit serial via GetRefEHandle;
the high-level producer is the correct place to independently gather it
if/when a safe live data adapter is approved and versioned.
The *lower* StudioRender DrawModelArray path receives opaque instance
data without a stable entity handle, and may be queued. It cannot
invent the high-level identity from its stride or pointer address.

Running python scripts/native_model_pe_attest.py --client [local DLL]
--studiorender [local DLL] --engine [local DLL] checks all exact SHA hashes,
PE32 machine, client MSVC RTTI/COL/vtable/first-method debug anchor,
and Studio array/queue markers. It prints an offline attestation JSON
whose live-entity, palette, depth visibility and render-queue fields
are **all false** by construction. A changed module fails closed.
No proprietary executable is committed to GitHub. GitHub CI runs a
synthetic, constructed PE/RTTI fixture and tampering tests, not the user's
DLLs. This tool never loads or executes DLLs and does not install hooks.

Next task: instrument a minimal safe *high-level native producer*
only after confirming the game's binary interface + ownership lifetime.
Actual entity incarnation, bone allocation lease, material opacity,
frame phase and pixel-level depth evidence still require game/runtime
validation. Never enable model motion solely from this offline report.

## Observed Studio Array2 lower-level record

Existing open-source Studio Observer already reads `kind=2` grouped
instance records only when `stride==96`. Its read-only diagnostic
record extracts raw dword +72 (`m_Entry.m_pRenderable` candidate), +76
(`m_Entry.m_pModelRenderable` candidate) and +84
(`m_hInstance` candidate). Previously uploaded unmodified logs
LDGF-Studio-Observer (2)(6).zip and LDGF-Studio-Observer (4).zip show
real kind-2 records with stride=96, flags=1, consistent with source
RenderModelInfo_t extensions beyond the 72-byte StudioArrayInstanceData_t.
One sample has +72=0x09e3190c, +76=0x09e31914,
+84=0x7. **+72 is an IClientRenderable pointer candidate,
not a serialized CBaseHandle**. Do NOT reuse it as a stable entity handle
or dereference outside the synchronous source-owned call.

This may allow reusing the existing Studio hook rather than adding
another client Hook, but only after proving the exact higher-level
renderable pointer belongs to the same unqueued native draw call and
can be safely resolved using a version-checked client interface.
Queued DrawModelArray2 and direct alternative callers can preserve
the Studio base data while destroying the client-specific tail
identity; the observed stride alone cannot certify ownership.
`CModelRenderSystem::DrawModels` also skips the fastpath when
`cl_skipfastpath` is enabled; it is not whole-scene model coverage.

Important: uploaded client/studiorender/engine binaries have different
COFF build timestamps. A SHA/RTTI match for each module does not prove
they were loaded together in the same game process or correspond
exactly to the pinned source revision.
