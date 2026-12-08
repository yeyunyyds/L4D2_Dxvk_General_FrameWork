# Correct actual MSVC RTTI TypeDescriptor section, prove with DLL

The earlier offline preflight script checked the CModelRenderSystem RTTI
TypeDescriptor name in .rdata. That was wrong for actual uploaded
client(6).dll: the name is at RVA 0x6D7A90 in .data, TypeDescriptor
RVA 0x6D7A88. Its COL remains in .rdata at RVA 0x692358,
and the secondary IModelRenderSystem vtable in .rdata at RVA
0x577BF4. Verified from the actual PE32 section headers and raw
4-byte references: COL pTypeDescriptor VA 0x106D7A88,
offset 12, first vfunc VA 0x10144AC0. The literal
'CModelRenderSystem::DrawModels' is in .rdata RVA 0x577D44,
referenced by the real first function.

The previous synthetic PE fixture placed all RTTI in .rdata, so
it could pass while the actual DLL could never. Fix the preflight
to require a TypeDescriptor in .data and COL/vtables in .rdata;
do the same for the pinned StudioRender context RTTI.
Update synthetic fixture to a real 3-section layout and negative
tests. Keep the exact SHA, PE32 machine, timestamp, vtable RVA and
function RVA checks; no offsets are relaxed. Never interpret this
offline result as actual live entity handle/queue/visibility proof.

No DLLs included in CI or committed. The CI tests the synthetic
layout; separately run the preflight on previously uploaded genuine
binary files to confirm it accepts exactly those revisions and still
refuses corrupted inputs. No new hooks or runtime rendering changes.
