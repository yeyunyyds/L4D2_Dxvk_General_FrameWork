LDGF Studio observer 0.2.5 (L4N x86 plugin)
================================================
Extract bin/ into the Left 4 Dead 2 game root, the folder containing
left4dead2.exe. Install path: bin/neko/plugins/LDGFStudioObserver.dll.
Requires existing Left4Neko; no ASI loader, no proxy replacement, no LDB changes.
Restart game, enter a local offline/non-VAC map and play for 180 seconds after FIRST_HIT.
Waits up to 15 minutes for the first model call. Captures up to 96 records per path, spaced at least 750 ms apart. Copies up to 256 header-count matrices per sample
with bounded memory reads and finite checks. Status 5 is readable/finite, not
proof all matrices are used by the draw. Logs candidate renderable and instance
fields for Array2; no entity-pointer dereference. Samples are written once.
Array2 counts groups, not individual instances. The log contains local addresses.
Send bin/neko/plugins/LDGF-Studio-Observer.log, including REFUSED if present.
If log is missing, check L4N plugin load logs. Close the game before removing DLL.
Never unload the observer in a running game. The DLL is pinned until process exit.
READY = hooks installed, not ABI correctness verified. No rendering-data changes or queue insertion; only bounded memory reads. kind 0=single, 1=first array,
2=second array; instance counts are submissions, not unique entities.

Optional guarded client RenderView hook tags samples with same-thread view
serial/depth and logs in/out-of-view counts. A refused view hook does not
stop Studio diagnostics. View serial is not a native frame or Present ID.

Schema 7: RESOURCE rows contain bounded raw MDL/header/bone/bodypart/hardware prefixes.
COHORT rows sample 6 bursts of 8 consecutive outer view scopes, starting at
first in-view model call and +120/+600/+1800/+3600/+7200 views. Up to 72 compact records/view.
View/HUD raw prefixes, candidate IDs, full palette hashes, root matrices, and bounded full palettes for single/Array2 identity candidates (4096 matrices per view).
No forced render mode, no game resource calls; view serial is not Present ID.
Normal local play for 180 seconds; move, turn, and encounter moving models.
If view binding refuses, periodic Studio/RESOURCE samples still work.

Schema 8 adds NATIVE_SCENE rows at first and last bounded Studio sample per path in each cohort. Engine camera requires exact disk SHA and known VEngineClient013 slots. L4N device metadata is queried only on device creation thread, during existing Studio callback; depth/target descriptors, viewport and fixed-function transform candidates only. No GPU depth content, no Present hook, no new detours. If device_status=1 the callback thread differs; no D3D calls made. camera=4 means readable finite matrices, not main-view classification. Keep local offline test only. Send original log (zip if large).
Additional evidence in Schema 8: whether the bound depth surface has a texture container, current vertex shader and first 32 vertex constant registers (pre-Studio-call state; may belong to preceding draw), swapchain 0 and optional D3D9Ex GetLastPresentCount. No Present hook, count may be unsupported or unrelated to accepted native source frames. All queried COM refs released immediately.

Schema 9 optionally calls the standalone LDGF DXVK explicit depth marker once per eligible cohort view, only if the backend export is uniquely found on L4N device creation and the guarded camera/device checks pass. It does not replace DXVK or install Present hooks. Send observer and DXVK logs. With stock DXVK there is no marker call.

Observer 0.2.0 schema 10: on matching LDB bridge proxy, sends bounded camera and full ordinary bone palettes to x64 Host using optional extension QI. Same producer thread only; activation once per device, borrowed COM ref released each call. BRIDGE mode: 0 unknown, 1 accepted, 2 interface absent, 3 refused/failed; sent means IPC publication. Host plugin required. Stock/standalone DXVK path retained if extension absent. No FSR or extra game hooks. See LDGF Host package README.

0.2.1 / schema 11: camera wire V2 adds exact Studio call and flags. Host schema 3 required for GPU capture. Pose wire V1 unchanged; no additional hooks. Match LDB extension built from latest final v1.3.6.

Schema 12 (0.2.2) research branch: SAMPLE kind=2 now also logs handle_status, client_class, primary_vptr, ref_handle, ref_entry and ref_serial. handle_status=6 means a bounded CBaseHandle DWORD was read at C_BaseEntity complete object+0x178 after exact SHA+in-memory method bytes and pinned primary/renderable vtable pairs were checked; it is NOT independent verification of the entity-list registry, native Present, model resource revision or visible depth pixels. Unrecognized foreign class pointers are rejected. Do not enable GF model motion from this diagnostic alone.

Schema 13 (0.2.3): fixes the pinned C_ServerRagdoll model-renderable vtable RVA to 0x580b5c (0x580b58 is the COL pointer). Requires paired client interface pointers at complete-object offsets 4 and 0x638. Reuses the existing bounded, verified, read-only client CBaseHandle field witness for COHORT kind2 records across consecutive outer RenderView scopes. Reports ref_handle, ref_entry, ref_serial, client_class and handle_status. This is not accepted Present or depth visibility proof. No new hooks, virtual calls, GPU work or frame generator changes.

Schema 14 (0.2.4): in the existing Studio single-model DrawModel hook, the first 36 bytes of source ModelRenderInfo_t expose pRenderable at offset +24. When exact pinned caller RVA 0x6a35d, outer RenderView, client DLL SHA and resident method bytes all match, perform the SAME bounded read-only primary-class vtable and +0x178 CBaseHandle verification as Array2. This is enabled for sparse SAMPLE and consecutive COHORT kind0 snapshots. Client class types not on the exact whitelist, other game render passes, engine static props or unknown modules fail closed; record only by-value ref_handle/slot/serial and client_class. It is NOT Present certification, actual depth visibility, model asset revision or automatic GF motion. No added Hook, virtual call, GPU work or new shader.

Schema 14 actor follow-up: exact client(6).dll RTTI extends the read-only whitelist to C_SurvivorBot (8; renderable RVA 0x5d88ec, primary 0x5d89a4) and C_TerrorPlayer (9; 0x5b63e4, primary 0x5b649c). Both primary vtable slot 2 methods use the already validated +0x178 CBaseHandle source layout. All existing SHA, in-memory code, same-view and primary-vptr checks remain mandatory. C_CombatWeaponClone and C_ViewmodelAttachmentModel stay untrusted. No new hook, shader or GF motion activation.

Schema 15 (0.2.5) transmits a source-verified serialized CBaseHandle
via LDGF bridge Pose Type 3/Version 2 for each already-bounded kind0/2
palette with handle_status=6. Otherwise it sends the old Type 2
pointer-hash diagnostic (never authenticated Host history). Same L4N
hooks, same pose budget, no new graphics effects, no added messages.
Install only with matching experimental Host schema 12, and restart
the local/offline game after replacement.
