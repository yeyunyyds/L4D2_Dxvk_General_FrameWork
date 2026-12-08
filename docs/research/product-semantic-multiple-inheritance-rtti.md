Actual client(6).dll uses two MSVC RTTI CompleteObjectLocators for
CModelRenderSystem: a primary CAutoGameSystem subobject COL at RVA
0x6922e4 (subobject offset 0; vtable RVA 0x577c0c) and a secondary
IModelRenderSystem subobject COL at RVA 0x692358 (offset 12; vtable
RVA 0x577bf4, first entry DrawModels RVA 0x144ac0). The first
preflight resolver incorrectly demanded exactly one class vtable and
therefore would reject the real DLL despite passing synthetic PE tests.
Select only secondary offset 12 whose first function references the
DrawModels diagnostic label; fail closed on zero/multiple hits.
Test a realistic two-vtable synthetic image. No runtime Hook, no game
binary changes, no claim of true entity/depth/pose authority.
