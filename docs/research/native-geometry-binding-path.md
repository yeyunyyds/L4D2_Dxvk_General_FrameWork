## Next-stage binding update — same research branch

A fail-closed native mesh/pose binding preflight is now implemented at
`integration/semantic/native_geometry_binding.h` and exercised by
`tests/semantic_native_geometry_binding_cases.cpp`.

Inputs:
- native model-render observation with the *entire* live revision label,
  entity EHANDLE and independent source verification flags;
- Type3 EHANDLE pose with exact raw handle, LOD/body/skin, model checksum,
  finite matrix palette and compatible bone count;
- immutable owned `geometry::Cache` entry keyed by full revision.

The successful Binding records a stable native identity, retained owned
mesh and an **untrusted RenderView ordinal** for later correlation. It is not
a GPU lease, depth/frame proof or complete render-pass attestation.

`submission::prepareNativeBound` now requires that Binding preflight
before asking the existing fully proof-gated `prepareNative` to construct
a CPU-owned draw batch. Recycled EHANDLE serials and mismatched palettes
cannot slip through this entry point. Note that this is a **new** strict
entry point; existing specialized fixture clients of `prepareNative`
are not automatically migrated. Neither entry point is presently
invoked by the live game renderer.

Source acquisition remains the critical next task: verifying installed
client-model-render ABI, extracting exact live asset revision, opaque draw
pass identity and matching bone palette at synchronous draw. After that
actual GPU queue leases, full native frame and depth ownership must be
established independently. No FSR3 dispatch is enabled by this work.
