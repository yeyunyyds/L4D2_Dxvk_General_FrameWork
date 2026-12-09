## 2026-12-09: Native model revision binding preflight

Reused the proven v1.3.6-derived LDGF-specific Host adapter; official LDB
v1.3.7 remains unchanged. Earlier local real-game logs show 192 correlated
view messages, 111 associated EHANDLE observations and 42 diagnostic pose
pair summaries. **These numbers prove neither Source render ownership nor
GPU-usable motion vectors.**

A new portable preflight, `integration/semantic/native_geometry_binding.h`,
joins:

1. a separately **verified** native client-render observation, including raw
   EHANDLE entry+serial, opaque main-pass classification, validated MDL/VVD/VTX
   revision, synchronous world view and palette captured at model draw;
2. a parsed Type 3 verified-EHANDLE pose, requiring the exact same raw handle,
   variant fields (LOD/body/skin), matching provisional model checksum,
   finite palette and nonzero pose view ordinal;
3. the `geometry::Cache` owned mesh, keyed by the entire revision (checksum +
   96 hash bytes), with an equal bone palette length.

Any conflict clears `Binding` and rejects it. The pose RenderView ordinal is
preserved separately from the stable native render-view *class*; comparing
these unrelated units would be erroneous. The proof bits are supplied by an
independently verified Source producer — this preflight cannot manufacture
them. A checksum match is **not** cryptographic asset provenance, nor is the
Host ModelName or a Studio pointer hash sufficient evidence.

Portable regression `semantic_native_geometry_binding_cases.cpp` covers
matching owner, recycled EHANDLE serial, wrong body/skin, changed geometry,
wrong bone count, malformed pose and absent producer proof.

Next implementation target: authenticated native model-draw and revision
evidence from the pinned experimental producer, followed by GPU resource
lease/depth synchronization. Do not dispatch FSR3 or mark motion masks valid
based on this CPU-level binding alone.
