# C03 Host non-Draw mutation guard (research)

## Why this fixes a correctness failure

PR #18/19 shadow-rendered only D3D9 Draw* calls, producing independent
black/white offscreen copies before forwarding each original draw. But
the original UI tail may contain D3D9 **non-Draw** operations. Clear,
StretchRect, ColorFill, SetRenderTarget, SetViewport and
SetDepthStencilSurface can change render targets, viewport, or inputs
after the shadow source was armed. Accepting the resulting shadow pair
as though it duplicated the original ordered UI composition would be
incorrect even if all Vulkan queue and return fences completed.

The new explicit source-side mutation gate therefore invalidates **the
entire current source serial** on any ORIGINAL observed operation above.
The operation is forwarded to its original D3D9 implementation with
exactly its original arguments and return code. The black/white shadow
RTs are then released only when no downstream GPU consumer owns them.
A subsequent source serial can arm normally: no 3-slot deadlock.

## Real Host hooks

The native x64 Host build research flag remains
`LDGF_HOST_C03_SHADOW_DRAW=ON`, runtime `F7ShadowDraw=1` (default 0).
The existing four D3D9 Draw vtable slots 81–84 are augmented by six
published D3D9 vtable method slots:

- Clear (43)
- StretchRect (34)
- ColorFill (35)
- SetRenderTarget (37)
- SetViewport (47)
- SetDepthStencilSurface (39)

Hook install validates the Device pointer, vtable slot and executable
method entry using ReadProcessMemory / VirtualQuery. If **any** of the
ten hooks fails to install, the entire Shadow Draw pilot refuses to
activate; the remaining original game draws continue normally.
Private shadow passes use one shared thread-local recursion guard:
internal SetRenderTarget/Viewport/Clear operations do **not** invalidate
their own shadow source. Actual original non-Draw calls still do.
Installed hooks are detached at Reset or Destroy before source cleanup.

`LDGF_C03_SHADOW_MUTATION_REFUSED` logs the source serial and
exact rejected mutation kind (rarely sampled). All logs state the
original game operation remains forwarded and no independent UI alpha
is authorized.

## Offline proof / what is still missing

- Portable semantic tests reject each mutation kind, prove closure and
  subsequent source reuse, and never grant general side-effect
  certification.
- The Windows x64 native test actually builds **ten executable mock
  COM-vtable methods**, installs MinHook on them, invokes all six
  mutator trampolines, verifies that each original function is called
  once with its original arguments, verifies that each mutation
  invalidates the active source, proves that reentrant private
  operations are ignored, and verifies clean unhook.
- Windows CI also compiles/loads the full x64 research Host DLL and
  recompiles all stacked F7/C03 lease, GPU and source proofs.
- There is still **no actual game run** validating the hook targets,
  performance, or complete UI boundary.

IMPORTANT: This does **NOT** prove absence of active D3D9 occlusion
queries, texture/shader feedback, non-D3D9/Vulkan mutations, or
same-source shader target dependencies. The original PR #19
`researchOnlyUnproven` / `replayProven=0` / fully masked Alpha output
policy remains intact. No game Present, FFX SDK or native Layer output
is changed. Do not enable this experiment in normal gameplay. Only
enable in a single coordinated field build with unified logs.
