# Schema 14 real log and source-aligned actor RTTI

Uploaded log: LDGF-Studio-Observer(5).zip; extracted raw log SHA256
10d391d92200faed794cac53f0923319015015aa99f591a1e7c921cb35f89df5.
Observer schema14 0.2.4; contains a DONE trailer after 180-second observation.
40 captured RenderView scopes grouped as 5 bursts of 8.

COHORT kind0: 960 records, 772 handle_status=6, 188 class rejects,
28 distinct observed EHANDLE values. Across consecutive same-thread
outer RenderView scopes, 667 identity pairs after excluding ambiguous
same-view duplicates; 494 full-bone-palette changes, zero root translation
greater than 1e-4, zero model-signature conflicts. Exactly one raw handle
has a same-view duplicate in a sampled view; that view-identity is
conservatively excluded from pairing.
COHORT kind2: 320 records, 264 handle_status=6, 56 object-pointer
incoherence rejects, 7 different valid handles, 231 identity pairs,
196 full-palette changes and zero model-signature conflicts.
These are adjacent RenderView observations, NOT accepted Present frames.

SAMPLE kind0 has 96 observations, 35 successes and 61 class rejects.
The uploaded verified client(6).dll SHA
4d01ed9fb856d57ce549b8587c386f361083ee581b001295fac0eff4c835d52d
has ASLR load base 0x281D0000 according to these samples.
The 61 class rejections resolve by EXACT binary MSVC RTTI to:
- 50: C_SurvivorBot IClientRenderable vptr RVA 0x5D88EC
-  7: C_TerrorPlayer vptr RVA 0x5B63E4
-  2: C_CombatWeaponClone vptr RVA 0x54B81C
-  2: C_ViewmodelAttachmentModel vptr RVA 0x5C0A94
For C_SurvivorBot, RTTI complete-object locators give primary +0,
renderable +4, modelRenderable +0x638; primary vptr RVA 0x5D89A4
(slot2 GetRefEHandle exact RVA 0x42110); modelRenderable vptr
0x5D889C and renderable method slot0 exact RVA 0x194C0.
C_TerrorPlayer: primary RVA 0x5B649C, renderable RVA 0x5B63E4,
modelRenderable RVA 0x5B6390, same instance offsets and method bodies.
Therefore add only these two actor classes to the existing strict
source-verification whitelist. Do NOT whitelist weapon clones or
viewmodel attachments: their render category/scene coverage is not
equivalent to the native world-actor class.

All 183 NATIVE_SCENE rows show device_status=4 because the
existing bridgeCamera() was successfully sent via LDB optional Host
stream. The same implementation deliberately SKIPS local D3D9 depth
readback when the Host owns GPU resources. Accordingly, depth_hr
80004005 is a DEFAULT sentinel in this path, NOT evidence of a
failed native depth query. The Host must separately attest actual
depth ownership, native Present acceptance, and pixel coverage.

Current native_scene.inc bridgePose() still uses the 32-bit identity()
hash of entity pointer, instance word and checksum for the Host wire,
not the now-verified serialized EHANDLE (12-bit slot + 20-bit serial).
The 503 successful bridge sends with zero failures do not prove an
authoritative entity incarnation at Host. A safe next step is a
backward-compatible, versioned raw EHANDLE identity field and a Host
fail-closed validator; only after real same-frame resource-depth/Present
evidence could generated model motion be enabled. No runtime GF
or GPU algorithm changes are justified by this log alone.
