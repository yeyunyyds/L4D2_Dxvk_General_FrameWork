# P8 — Pinned ragdoll correction and adjacent-view identity witness

Uploaded schema-12 (4)(1): 96/96 full, finite Studio Array2 samples;
92/96 client vptr pair positives; 89/96 source-field CBaseHandle
observations. Four are engine CStaticProp and intentionally excluded.
The remaining 3 are all one C_ServerRagdoll: modelRenderable vptr
0x267b0b5c against client base 0x26230000, i.e. RVA 0x580b5c.
The earlier table used 0x580b58, which holds the MSVC CompleteObjectLocator
pointer, not the first method. Actual uploaded client(6).dll RTTI
at COL RVA 0x69476c verifies modelRenderable subobject offset 0x638;
the renderable subobject is offset 4, and primary subobject offset 0.
The observed pointers are separated by 0x634, consistent with one
complete C_BaseEntity. All pinned class tables inspected expose these
same two subobject offsets. Correct the one RVA and fail closed if
+72/+76 pointers cannot belong to the same object, even if each
points to a known class vtable.

Among the 89 successful handle witnesses, 41 distinct raw EHANDLEs
appear, of which 37 recur in sparse samples with stable pointer and
checksum. Ten repeated handles show full-palette changes and one
shows root translation. However sparse SAMPLE views are many frames
apart. Existing COHORTs cover up to six groups of eight consecutive
outer RenderView scopes, with at most 32 Array2 records per scope.
Use the same already installed Studio Array2 detour and existing
read-only, bounded, exact-binary verification to add client class and
serialized ref_handle/slot/serial by VALUE to COHORT records.
No deferred engine pointer references, no new dispatch, no new hook,
no GPU shader, no added resource allocation.

These are adjacent *RenderView* scopes, NOT authenticated native
Present frames. The previously developed geometry_submission proof
still requires exact entity incarnation, same-asset version, native
scene depth visibility and proper GPU timeline resource lease.
Until proven, old GF remains the runtime fallback.
