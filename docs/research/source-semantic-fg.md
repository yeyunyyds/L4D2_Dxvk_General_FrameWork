# Source semantic FG — foundation (S0)
Status: portable coordinator, marker observer and motion-reference implementation. No live Source hook or GPU velocity path enabled. Existing FSR3 provider remains unchanged.
## Architecture decision
Use existing LDB device command ordering and Host Vulkan input leases. Source-side semantics identify main view and snapshot boundaries; never send game pointers or full images across IPC. Treat candidate addresses as unverified until independently matched against installed DLL hashes, instruction boundaries, ABI, call coverage and render-thread behavior. No third-party leaked implementation is included.
- One authoritative real-frame key: device, generation, native render frame. Present attempts and generated frames are separate.
- Phase sequence: main camera -> world depth snapshot -> HUD-less scene snapshot -> native pre-Present -> native result. Viewmodel/HUD sub-markers will be added when their exact ordered boundaries are observed. Extra main views are rejected, not conflated with auxiliary views.
- The coordinator selects native / warmup / interpolate, and only commits history after retained GPU inputs AND successful native Present. Invalid identity, order, camera, resource, cut, gap, or reset must not reuse stale history.
- CPU-side metadata only; GPU texture and fence ownership remain in the existing InputRing / provider. No cross-thread TLS identity assumption. The coordinator is intentionally single-owner, not a multi-producer queue.
- Resource IDs are verified snapshot tokens, not original reusable surface addresses. The adapter must independently verify format, encoding, viewport, samples, lifetime and fence. The version-1 marker codec is explicit little-endian (48-byte boundaries, 132-byte camera); it carries no resource IDs. Host resolves and retains its own snapshots at ordered markers. Codec is not yet connected to the Bridge command stream.
## Fast path
1. Establish ordered marker transport on the pinned Bridge and validate with disabled output / observer only. Explicitly map Source frame to Present; do not assume UID or WSI frame ID equivalence. Reset/discard if unsupported, including unknown multi-view or MSAA. Keep old FG untouched outside opt-in.
2. Read main-view matrices already produced by game; compare with existing CTAB reconstruction. Capture world depth before viewmodel or auxiliary clears and scene after postprocessing before HUD. Compare exact images and frame IDs; no new GPU waits.
3. Record real rendered instance identity and owned palette at validated Studio consumer boundaries, covering single and batch paths. No per-draw GetRenderContext, no CPU posed vertex rebuild. Use existing RT bind-pose/weights resource ideas only, not its full replay pipeline.
4. Reuse resident geometry, compute current/previous positions on GPU, rasterize current-visible object velocities with depth tests; static world reprojection remains baseline. Use current-to-previous pixel convention. Missing palette/geometry/LOD change/occlusion uses existing conservative protection, not zero-as-valid motion.
5. Feed verified depth/motion/color to existing FSR3 provider; keep HUD/weapon exact-pixel fallback until parity. Do not migrate OptiScaler or RT until input quality is measured.
## Acceptance
- Foundation tests: first frame, adjacent/gap, wrong key, wrong order, missing data, invalid matrix, failed Present, lost GPU input, resize, generation, cut, duplicate Present, reset and long sequence.
- Live gates: exact frame and sequence agreement, camera residual, depth reconstruction, screenshot comparison; native output identical with semantics disabled; 30-minute stable game test including map changes, Alt-Tab, spectator/freecamera, weapon switches and mods.
- Proposed budgets (not measured): P95 semantic CPU <=0.5 ms/frame, added GPU velocity <=2 ms/frame at 1080p. No new per-draw waits, no per-frame CPU vertex reconstruction, no full image IPC. If missed, reduce coverage and retain fallback before expanding.
- Deployment: opt-in research branch only; no release, no main modification. Unknown runtime ABI remains a blocker for real-game integration.

## S1a: ordered observer transport
The isolated semantic preparation script adds a separate device QueryInterface and explicit command IDs 0x1e30/0x1e31 to the pinned GF Bridge fixture. Activate acknowledges version once; marker publication is asynchronous with respect to the Host reply (C32 publication boundary). No marker traffic before explicit activation. The Host validates device/frame/generation/stage order on the existing dispatcher, observes native primary Present, Reset and destroy, and reports aggregate counts. It does not turn marker observations into fake snapshot tokens, modify any FSR input, or install engine hooks. The producer must call on the actual render command thread; production-side calls that are merely queued elsewhere are not proof of order. Windows build and live observations are separate acceptance gates. Unknown Source binary ABI and actual GPU snapshot placement remain unresolved.

## Architecture boundary: independent LDGF, optional LDB adapter
LDGF owns engine semantics, frame validation, camera and motion math, resource lifetime contracts, interpolation inputs and backend selection. LDB owns its own proxy, IPC, compatibility and releases. The pinned v1.3.4 Bridge is a reproducible laboratory adapter, not a new LDGF-maintained Bridge distribution or a production dependency version promise. Do not track LDB main or backport its fixes in LDGF. The portable semantic core must compile without LDB headers, SDK, Vulkan, or Windows. Future transport integration is through a versioned negotiated adapter: use LDB's supported interface when available, otherwise keep developing and testing against the pinned fixture or an in-process adapter. Never treat mismatched adapter versions as compatible. Engine-side entry verification, semantic traces, history, rigid and skinned motion reference math and backend-independent tests can progress without waiting for LDB releases. Direct D3D9/DXVK interop is a separate feasibility investigation, not a claim that the current x64 Vulkan backend can operate in a 32-bit process. Keep existing release main unchanged. CI failures in the experimental adapter do not block the portable core track; adapter and core are distinct verification gates.

## Parallel core track: motion reference
The portable motion oracle establishes current-to-previous pixel convention, rigid local-to-world transforms, weighted bind-to-world skinning, clip validity and explicit failure. It is for analytical fixtures and future GPU parity, not runtime CPU vertex reconstruction. Source matrix conversion, inverse-bind palette construction, stable instance/LOD identity, triangle rasterization, depth/occlusion coverage and actual FSR handoff remain separate gates. It contains no LDB dependency and can advance while the experimental adapter builds or LDB evolves.

## Current execution priority: LDGF only (supersedes the earlier transport-first order)
The immediate objective is the shortest route to measured engine data and correct GPU motion. Freeze all LDB-specific development, compatibility investigations, rebasing, packaging and Bridge CI on this branch. Preserve the experimental adapter as historical work; do not build or maintain it now. Do not spend time creating a universal adapter framework or migrating to another backend merely to avoid LDB. Use local/native fixtures and engine-side diagnostics to verify the next steps. Priority: (1) independently verify live x86 render entries and observe real main-view and render-consumer data; (2) obtain stable instance identity and owned current/previous palettes; (3) implement and verify GPU rigid/skinned motion using isolated fixtures; (4) validate input quality against the existing FG backend where feasible. A live end-to-end x64 game integration may still need a compatible transport, but selection and integration are deferred until the LDGF-specific results justify it. Default CI tests only the portable core and future engine/GPU-specific modules, not the Bridge. No new dependency changes to LDB and no release impact.

## Independent pose history and GPU motion raster pass
Added a bounded two-arena pose history, with stable instance/incarnation/model/revision/topology/view and LOD/body/skin keys. Capture copies owned bind-to-world palettes, coalesces byte-identical duplicate observations, invalidates conflicting per-instance observations, rejects stale/gapped/reset history and drops entire frame on capacity or invalid input. Pairing is only after seal; commit only after accepted real frame. CPU memory allocated once at setup; defaults reserve two 65,536-matrix arenas (6 MiB palettes total), plus hash tables. Borrowed pairs must be uploaded before the next mutation. GPU vertices are not reconstructed on CPU.
The new Vulkan GLSL vertex/fragment pass accepts original bind-pose geometry and current/previous affine palettes, projects both, rasterizes current geometry, uses perspective-correct previous clip interpolation, checks current and previous depth and writes current-to-previous pixel vectors. RG32F motion + R8_UINT mask distinguish uncovered, invalid history and validated motion. Use positive viewport height, single-sampled attachments and native-equivalent topology, culling, material coverage and viewport. Until exact alpha-test/material coverage and depth tolerances are verified, restrict to opaque validated geometry. No resource capture or runtime pipeline scheduling yet; compile/link/SPIR-V validation is not GPU execution. Next: independent GPU fixture and engine-side capture proof. LDB remains frozen.

## Independent game-entry evidence (no Bridge)
Run the read-only `scripts/semantic_game_probe.py` against a loaded x86 left4dead2.exe using WindowsProcess VM_READ only. The probe snapshots client.dll, engine.dll, studiorender.dll and materialsystem.dll, records file hashes/mapped section hashes, gathers targeted RTTI and interface registry candidates (including VStudioRender and VEngineModel), cross-module executable slot targets, and diagnostic literal/raw operand windows. No interface is called, no hook installed, and no engine state changed. Raw operands are not instruction-decoded calls; a slot is not an ABI proof. Missing labels/RTTI are not evidence of absent functions. CI provides a portable probe ZIP with two Python sources and a PowerShell runner; on a real loaded map, return the generated JSON for further instruction-boundary/ABI analysis. A real game's report is required before deciding hook addresses or claiming live consumer coverage. Tests exercise synthetic PE layout, rejected targets and bounded evidence; no game runtime is available in CI. LDB remains frozen.

## First live evidence: static candidates only
The first user-run probe captured all four target modules with no read errors and a stable module list. Record the non-personal module fingerprints and RVA candidates in `research/semantic-live-candidates.json`. RenderView (client +0x1d6e00) and DrawModels (client +0x144ac0) have matching vtable and overlapping label-reference windows. SetupBones (+0x3c380) has matching evidence but an E9 entry, so do not assume original bytes or chain an unidentified detour. Studio has two DrawModelArray label references; +0x6a3e0 is a plausible first-overload entry, not the actual queued consumer. The second overload and CStudioRender::DrawModelArray2 remain unresolved. VEngineModel016 primary slot 19 and VStudioRender026 slots after 24 are not resolved by this snapshot. Next compare original on-disk client.dll and studiorender.dll (engine.dll optional for ordinary model path), decode actual call graph and distinguish existing detours, without altering LDB or requiring a clean running game. Only publish addresses as candidates until ABI and runtime execution are proven.

## Disk-matched Studio consumer proof
All three supplied original PE32 DLL SHA-256 values equal the first live probe. The disk VStudioRender026 table at RVA 0x7f03c resolves slots 25 (single 0x6a150), 44 (first array 0x6a3e0), 43 (second array 0x6a5e0). Immediate calls and queued target operands converge to internal consumers 0x63080, 0x647a0, 0x64a60 respectively. For second array, the queue object write at 0x6a6db stores 0x64a60 at +0x10; invocation at 0x681a0 loads target and this from +0x10/+0x14, pushes six arguments and calls at 0x681cc. Consumer returns with ret 0x18. First array likewise ret 0x18, single ret 0x14. These are static machine-code findings, not observed calls. No new GetRenderContext calls, queue insertion or producer TLS scope is necessary for observing the consumers. Original engine model slot 19 resolves 0xe0600 but live slot does not resolve in-module; SetupBones differs in first six bytes after relocation, so do not install over it. Client RenderView and DrawModels first 32 bytes match disk after relocation. The three internal Studio consumer addresses were not sampled directly in the previous live report. Next diagnostic should first check pinned file identity, relocated entry bytes, existing detours, then observe native calls/thread/argument counts; do not force a queue mode or infer palette/identity from the consumer name alone. The new evidence supersedes candidate-only status, and no runtime hook is authorized by this file. LDB remains frozen.

## Dynamic consumer observation, first diagnostic
Independent Win32 ASI module built with pinned MinHook v1.3.4 commit. Requires an existing trusted x86 plugin loader, not bundled; local offline testing only. Exact SHA-256 and 24-byte relocated entry comparison gate all three internal Studio consumers. Each typed x86 thiscall trampoline forwards the original five/six 32-bit arguments unchanged; wrappers use fastcall ECX/EDX shim. Consumer-only counters observe call thread, return RVA, count/stride/flags; no reads from argument pointers, no capture payload, no game queue calls. The second-array known queued return RVA is 0x681ce; direct returns are 0x6a35d/0x6a5d1/0x6a7a1. Other callers are not classified by assumption. Module is pinned until game exit and stops recording after 180 seconds; no midgame unload. Failed apply may leave a pinned pass-through hook; restart required. CI compilation is not live ABI verification. Existing plugins may conflict; refuse mismatched entries rather than chaining them. No LDB changes.

## Diagnostic delivery: L4N only
Reuse existing L4N v2 MSVC x86 plugin ABI, named GetL4NPluginInstance export and bin/neko/plugins install path. No ASI loader or new proxy. One-time worker starts on factory discovery or launch/module callback; no hook initialization from DllMain. L4N is a diagnostic loader only. Core and LDB are unchanged. Live hook entry and ABI checks remain mandatory.

## First successful consumer run and bounded record sampling
User's schema-1 L4N log reached READY and DONE: 56,380 single calls, 71,305 first-array calls/instances, 5,347 second-array calls with 89,475 submitted instances (total 133,032 calls / 217,160 submissions); invalid and overflow zero. Array strides exactly 72/96, max batch 1/62. All observed calls on one thread and all matched direct return RVAs, no queued consumer evidence. First 150 seconds had no calls, so active sample was only roughly 25–30 seconds. Do not interpret counts as unique entities or complete visibility coverage. Version 0.1.2 waits up to 900 seconds for first hit, then records 180 seconds; also copies at most 24 first-instance records per array kind, only for exact observed strides, with bounded ReadProcessMemory and release-published immutable samples. No embedded pointer dereference, no raw bytes uploaded to repository; future log analysis will test candidate layouts. Does not change rendering mode or LDB. This version is not yet live tested.

## Corrected nested Array2 ABI and first pose diagnostic (0.1.3)
Offline disassembly of pinned studiorender.dll corrects earlier counting and raw-copy assumptions: helper 0x60d90 advances outer descriptors by 0x10 at 0x60ebb and inner instance records by caller stride at 0x60eac; 0x643d0 similarly reads outer +0/+4/+8/+12 and advances +0x10 at 0x64612. Kind 2 count=groups, not instances. Prior 89,475 = group submissions, not individual models; 217,160 is a mixed-unit item sum, not total model instances. The 0.1.2 raw 96-byte read from outer pointer is replaced and must not be used. Array1 header/hardware at info +8/+12 (0x641bc/0x6420a); 0x61414 reads bone count at header +0x9c. Source-interface field order provides pose pointer candidate at instance +0xc; 0x617ca copies it into a draw record. Single consumer reads header/hardware from first arg and third arg is a matrix pointer candidate (0x630a1/0x630b3/0x63140). Header prefix checks IDST, supported version, checksum, length, bone count 1..256. Up to 24 samples per path, one group/first instance only; validate pointer range/alignment and read one finite 3x4 matrix synchronously. Do not assume full allocation from header bone count; this proves readable first matrix, not complete pose palette, bind-space convention, stable identity or actual GPU motion. No new hooks, LDB, or game state writes. Live direct path verified previously; queued still untested.

## Full schema-3 live result and bounded palette probe (0.1.4)
Complete 180-second run: 784561 single calls, 48658 array1 calls, 16040 array2 calls (849259 total); 121110 positive array2 group submissions; 302 invalid counter increments on array2 only, cause unresolved; all direct on a single thread, no overflow. All 72 unique samples reached status 4, headers version 49, max sampled bone count 128. Single path used the same pose buffer address across 13 distinct headers and 22 distinct entity values, so pose-buffer identity is invalid. Array2 +72 matched single entity for checksum c8859586, while record/pose addresses alternated and root transform changed. Source structural reference modelrendersystem.cpp RenderModelInfo_t and modelrendersystem.h ModelRenderSystemData_t support candidate renderable +72, modelRenderable +76, model instance handle low bits +84; runtime lifetime/generation and handle semantics not yet verified. Source SetupBones allocates header-count matrices and concatenates boneToWorld with poseToBone for the batch; single input is a boneToWorld candidate, not directly interchangeable with array poseToWorld. 0.1.4 samples at most 24 records per kind spaced 250ms, selects bounded group/instance index, copies at most 256 matrices synchronously using RPM, reports status 5 only when full header-sized range is readable and finite (not proof allocation or used bones); flags invalid matrices and separately counts empty count / bad count / bad stride. Does not dereference identity candidates. Logs sample once, no new hooks or LDB changes. Raw logs, addresses and DLLs not committed.

## Schema-4 palette evidence and view-boundary probe (0.1.5)
User log schema 4, first hit after 343s, ends at t=55 without DONE. 268266 single + 23677 array1 + 4320 array2 = 296263 calls, all direct on thread 9104, zero invalid/empty/bad stride/overflow at last snapshot. All 72 unique samples status 5; 2009 + 625 + 860 = 3494 matrices. Offline parsed floats: 222 exact/near identity matrices in single, 1 in array2; 222 near-singular single matrices (abs det <1e-6) across three samples of same checksum 393bd094, 74 each. No near-singular in arrays. These are finite but not necessarily all used bones; do not globally normalize or reject an entire model without geometry weights. Single path repeats five entity/checksum keys; three entity/checksum matches across single and Array2. Array2 24 distinct candidate entity/handle values, not proof of adjacent-frame stability. No queued evidence. 0.1.5 adds optional client RenderView at RVA 0x1d6e00, disk SHA-256 matched supplied DLL and exact 24-byte prefix verified with no HIGHLOW relocations within it. Typed four-argument thiscall wrapper tags same-thread nested view scopes, counters inside/outside and samples' view serial/depth. Outer view serial is not native frame or Present ID; recursive/subview and queued work must not be treated as primary frame history. Refused binding leaves Studio observation intact. No extra engine calls, no LDB edits. Next validate main view identity and repeat same entity across adjacent scopes before submitting to pose history.

## Combined diagnostic schema 6 (0.1.6)
Verified prior CI green and rechecked actual supplied client PE SHA and 24-byte entry bytes, ret 0x10 at 0x1d6f4e. Increase independent full palette samples from 24 to 96/path, minimum 750 ms spacing; each captures bounded 240-byte MDL header, 216-byte first-bone candidate, 16-byte first-bodypart candidate via checked header-relative offsets, 16-byte hardware prefix. These are raw layout candidates, not extracted vertex/index resources. Three bursts of eight consecutive outer view scopes at first in-view model submission plus 120/600 view serials, up to 24 single, 16 first-array, 32 second-array samples/view. Each compact row retains candidate identity, checksum, LOD/body/skin, full readable palette FNV-1a hash and root matrix, not full geometry or proof of stable IDs. First-array and second-array selection bounded; second array covers first eight groups in at most four calls, first instance only. View/HUD argument 112-byte prefixes and raw clear/draw words recorded once per captured view. No game pointers followed except existing validated reads and new bounded resource prefixes, no resource API calls, no queue forcing, no LDB work. Fixed memory, no hot-path allocation or logging, burst overhead not measured. Optional RenderView conflict leaves periodic samples active, cohort may be absent. Scope IDs are not Present IDs. 

## Schema-6 live result and offline geometry probe
85-second log (no DONE), all 288 complete palette samples status 5, 8243 matrices, 288 readable resource prefixes, 56 unique checksums. VIEW_BIND enabled, 7788 completed outer scopes, zero nested; all 345901 Studio calls inside same-thread view scope, all direct, no invalid/overflow. 24/24 cohort views, 781/781 compact records status 5. Adjacent views with exact kind/entity/handle/checksum/LOD/body/skin/bone count key, and unique per-view palette hash: single 282 pairs (113 hash changes, 1 ambiguous key excluded), array2 219 (0 changes); all periodic Array2 samples one bone, no dynamic batch proof. View argument prefix decodes plausible viewport 1920x1200, FOV/origin/angles, but HUD prefix contains uninitialized-looking fields and no actual final projection/depth identity. No Present ID. Next step is local asset geometry evidence, not another Studio hook. Script resolves logged name/checksum against same-source MDL/VVD/DX90.VTX from loose files or VPKs, checks CRC and three identities, parses packed v7 LOD0 topology, original vertex mapping, weights, bone binds and observed selected body variants; summarizes only, does not export assets. LOD0 only, no mount precedence assumption, unsupported formats fail closed, ambiguity reported. Fixture tests; actual game archives still required. No LDB work.

## Geometry cache and draw preparation prototype
Local report 52/56 validated LOD0, no VPK scan errors, 267 LOD0 pose samples, 4 other LOD samples skipped among matched assets; 5720 single bind compositions and 945 near-singular/nonfinite-used counter events (threshold is not evidence of corruption). Preserve finite scale including deliberate near-zero scale. Four unresolved models remain fallback. Optional --cache-dir writes local content-addressed LDG1 blobs with source triple SHA labels, bind matrices, normalized bind vertices (only tiny weight tolerance), triangle indices, and bodypart/model ranges; flex/eye/teeth candidates flagged conservatively. Do not distribute generated game assets. Bounded native immutable cache parser and CPU-side draw plan added; no per-plan allocations, no inverse/determinant gate for finite palettes. Unsupported LOD, missing history, flagged mesh or unverified render coverage refuse draw. This is GPU-ready layout and draw preparation, not Vulkan buffer creation, native frame association, or actual GPU output. Tests use synthetic geometry; actual game cache export remains unverified. No LDB changes.

Offline sparse CPU replay now pairs same-path nonzero candidate entity/handle/model state keys across periodic samples, normalizes full palettes and evaluates up to 128 vertices for selected non-special bodypart geometry. Reports actual world displacement and adjacent-view pair count separately. Periodic samples are generally nonadjacent; neither frame identity nor screen-space motion is proven. No assets uploaded; JSON report only.

## Schema 7: Necola aliases, weight diagnostics and adjacent palettes
User confirmed _nclN suffix is Necola coexistence model-name alias. Exact runtime name and suffix-stripped original are both searched; source MDL/VVD/VTX checksum and bone count must agree, divergent valid revisions remain ambiguous. Preserve observed alias in report and do not merge runtime identities. No assumption that checksum survives renaming; unresolved remains fallback. Latest report 40/50 resources, 34 caches, six strict weight rejections, zero adjacent full-palette replays; eight unresolved aliases. Weight deviations now reported; bounded diagnostic normalization is allowed for CPU replay only, strict cache rejection remains. Six bursts of eight consecutive outer view scopes, fixed 4096-matrix arena per view (9 MiB total), immutable slices for kind 0/2 candidates only, full palette and raw name emitted by worker. Replay excludes conflicting same-key same-view matrices and requires consecutive view serials. Not Present proof; no new hooks, no LDB work. Tests include alias and duplicate-conflict fixtures.

## Roundoff acceptance and explicit log provenance
User report: 48/50 matched, 42 caches, 8/8 Necola aliases recovered; Mini14 ncl1 and ncl2 match distinct source archives/revisions. Six models rejected by strict cache gate (1508 referenced vertices total) all have max weight 1.0000001192092896 and max adjustment below 1.5e-7. Retain previous strict acceptance; admit formerly rejected models only when min/max weights, sum error and normalization adjustment all lie within 1e-6 roundoff tolerance. Larger deviations remain diagnostic-only. Existing normalized LDG1 representation unchanged. Report now includes source log SHA256, observer schema, periodic and cohort row counts including full palettes. Prior report had zero adjacent replay pairs; cannot establish whether schema 7 captures were present from that report alone. No Observer binary changes and no LDB changes. Actual export and GPU validation remain pending.

## Schema-7 live result and exact-name replay accounting
User report with observer schema 7: 275 periodic rows, 1454 cohort rows, 1214 full cohort palettes, 74/77 LOD0 assets and 74/74 cache exports, no cache failures or scan errors. 72 unique blobs, 35,296,656 bytes, 591489 vertices, 2304870 indices. Report summed 831 adjacent pairs, 100118 vertex evaluations, 28360 moving, zero nonfinite. Two identical checksum/cache aliases duplicated 49 pairs, 6272 vertex evaluations/moving; deduplicating identical blobs gives 782 pairs, 93846 evaluations, 22088 moving (not a proof of global unique entity IDs). Five aliases resolved. Common infected dynamic samples show adjacent displacements below one world unit; first-person models also move, but cannot be assumed to share world projection. Helicopter 179-unit maximum requires camera/pass/identity continuity checks before accepting motion. Nick/Ellis selected special ranges excluded previous replay; three unresolved models Coach/Rochelle MDL identity and fireaxe bodypart count. Parser now associates periodic SAMPLE with RESOURCE by kind/index/checksum, cohorts by exact runtime name/checksum; unmatched periodic samples excluded and counted, no checksum-only alias duplication. Separate optional partial geometry CPU diagnostic admits only non-special selected ranges, never changes native draw eligibility. Special-skip counts restricted to actually eligible adjacent pairs. No new observer hooks, no LDB changes; native depth/projection alignment and actual GPU pass remain unvalidated.

## Headless semantic raster execution
Independent graphics pipeline smoke test uses the production semantic_motion vertex/fragment SPIR-V, 44-byte LDG1 vertex layout, indexed draws, two palette SSBOs, uniform camera pair, sampled R32F fixture depth, RG32F pixel motion and R8_UINT coverage. Seven synthetic cases independently check every pixel: stationary, weighted translation, camera motion, missing history, previous/current occlusion, and weighted scale deformation. Produces PPM visualization and JSONL counts/errors. CI executes on headless Vulkan (software driver expected), validation enabled. Synthetic depth is not native scene depth; no real model replay, GPU-resident runtime cache or game Present integration yet. No game hooks or LDB edits.

## Local real-mesh offline raster replay
Standalone Windows/Linux renderer consumes LDG1 and exact adjacent-view LDP1 palette pair (source revision checked, raw matrix-space composition in C++). Python selects exact runtime name/checksum/identity/flags pairs from matching Schema 7 log and report, checks SHA256 of local cache and source revision, selects up to six moving infected/survivor models. Fixed orthographic diagnostic view fits both poses; CPU model-only self-depth and interior barycentric motion reference compare real Vulkan output. Special ranges excluded; no native camera/depth/material coverage or Present identity claimed. PPM motion/self-depth and JSON metrics generated locally, no model assets sent. Windows build uses pinned Vulkan headers and generated import library for installed driver; validation optional for local replay, CI validation required. Synthetic LDG1/LDP1 fixture adds executable-path regression; real game meshes still require local execution. No Observer or LDB edits.

## Native scene metadata 0.1.8
Real model-only Vulkan report: 4/4 completed, 47656 interior comparisons and 47652 within 0.05 pixels, one Nick outlier 17.0043 px; no enabled local validation or performance timing. Begin native scene evidence rather than widening mesh research. Visual's VEngineClient013 verified slots 5,26,28,37,38 at engine RVAs 60680,5f1a0,5d350,5d620,5d630; use exact installed engine SHA and exact live slot targets, dispatch only inside existing Studio cohort. L4N OnD3DDeviceCreated is IDirect3DDevice9 per Visual; retain borrowed address only, query on device creation thread within active Studio submission, immediate surface Release. Sample first/last bounded calls of each path: actual engine clip/world-view matrices, viewport, depth/RT descriptors, fixed-function matrix candidates. No new hooks or shader changes, no depth pixels captured, no native main-view/Present claim. Existing Present Broker V1 has only Visual/Dango slots, do not attach as competing client. Native scene summary helper reports extent and per-view matrix/depth changes. Next gate is actual GPU depth and accepted Present association, not metadata equivalence. No LDB edits.

Merged extra read-only D3D9 evidence into same 0.1.8 build: GetContainer texture identity for bound depth, current vertex shader and 32 vertex constant registers (pre-call candidate only, not guaranteed current draw), swapchain-0 and optional D3D9Ex GetLastPresentCount. Count unavailable on non-Ex or unsupported drivers; no frame acceptance inferred. Immediate COM release, same-thread gate. No depth readback or additional hooks. Diagnostic report includes availability counts.

## Standalone DXVK x86 first integration (0.1.9)
User selected custom x86 DXVK + L4N, no LDB. Pinned upstream DXVK 2.6.1 (2b1a284...) has GetLastPresentCount stub; use internal implicit swapchain acquisition admission as a diagnostic counter instead. New independent cross-build patches only D3D9 sources with exact source anchors. Explicit cdecl capability/mark/query API validates device QI and rejects wrapper identity, returns fixed-width metadata only. Marker queues a same-format single-sample depth copy into a private reusable DxvkImage through existing EmitCs and DxvkContext::copyImage, no CPU pixel readback or external queue. Reset/ResetEx invalidate resource. CS log reports recorded copy, not GPU completion. Observer 0.1.9 detects unique export once on L4N device creation, marks only eligible bounded cohorts. Candidate depth at Studio pre-call, not certified world-depth boundary. Present admission not accepted WSI completion. No live shader dispatch, no FSR SDK x86 compile result, no generated frames. Separate CI builds PE32 and verifies exports, no LDB/Visual/Dango edits.

## LDB ordered extension integration (0.2.0)
User authorized renewed LDB route on frozen 1.3.6. LDB extension branch commit 192f7cc27e50f6abb628dd0c1b1b4c38a026928b exports generic IStream via bridge-device QI, mandatory once/device activation, bounded ordered messages. Vendor exact ABI headers, no LDGF-specific logic in bridge. Observer schema10 sends existing sampled camera and at most four ordinary full palettes per supported kind/view through temporary COM leases on device creation thread; wire uses candidate opaque identity hashes, not pointers, kind distinguishes matrix space. x64 Host logs ordered messages/UID and primary Present/Reset lifecycles, queries bound depth description at camera marker. Bounded 8-device state; no native history promotion, depth pixels, or FG yet. Separate host DLL load and malformed-wire fixture. No LDB source compiled by LDGF CI. Standalone DXVK experiment retained but not required for this test.

## Host GPU candidate depth and camera motion (schema 2)
Keep LDB 1.3.6 extension and Observer 0.2.0 unchanged. Reuse pinned DXVK 2.6.1 public interop, no custom DXVK. At most 12 synchronous diagnostics in first two adjacent sampled views, same camera ordinal for temporal candidate; skip absent or mismatched depth. Private same-format GPU copy, depth-aspect sample to full R32F, RGBA32F camera-only displacement/validity image, 32-byte sparse GPU statistics, no full-frame CPU readback. Uses existing DXVK submission queue with transition/flush/resource wait, queue lock solely around submit, fence, restore, cleanup. Outputs are diagnostic and not retained across frames; no GPU-ready lease, actual world depth certification, occlusion testing or native bone raster yet. Real-world success and performance not asserted. CPU matrix transform unit and GLSL/SPIR-V validation in shader job, native DLL fixture unchanged.

## Final LDB 1.3.6 migration + temporal native GPU inputs
LDB main 8e6629e471fe7c2eca5c99fd80367a873940be86 includes R3 dedup/R4 inline shader batching, and intentionally excludes Host extension. Experimental branch 9d2e1a62bf336a5a12a039bfcc43c89b4fe8b089 restores tested ABI and adds R4 extension-boundary packet ordering fixture. No official main modification. Observer 0.2.1 camera wire V2 adds call/flags, old camera wire accepted metadata-only. Host schema3 selects full viewport kind1 exact call+flags after first cohort; retains two R32F GPU depths over at most eight sampled views; projection P=VP*inverse(V) consistency, contiguous accepted Present, and previous depth test gate camera-only vectors. 40-byte stats; no full image readback. Synchronous GPU diagnostic; no raster/FSR integration claimed yet. Host collects actual adjacent accepted pose candidates with exact identity/checksum/name/lod/body/skin/flags/bone count and conflict rejection. No claim of incarnation or material/pass equivalence; future raster uses verified LDG1 geometry and these candidates, not raw bone-to-world as skinning. No process-wide resource shutdown in DLL detach.


## P8-A: independent official FSR3 opt-in dispatch seam (December 8, 2026)

The pinned SDK FI/Optical Flow Vulkan components and legacy
`LdbFsrGetInterface` remain unchanged in normal builds. An isolated
`LDGF_FSR_TRIAL_ENABLED` build now optionally exposes
`LdgfFsrGetTrialInterface(V1)`, passing an accepted LDGF evidence frame to
the **real existing** SDK-backed `Backend::dispatch`. This is not a stub
frame generator. Build it separately after the existing pinned SDK toolchain:

    python scripts/build_fsr_backend.py --target windows --ldgf-trial

The output is `.research/fsr-backend/windows-ldgf-trial/LDGFFsrTrial64.dll`,
so it cannot overwrite the ordinary LDB FSR backend. A source-built research
Host must explicitly query the extra API to opt in. No new hooks, LDB ABI
change, game DLL, installer or replacement output path was added.

`tools/ldgf_fsr_trial_gate.h` requires one generation and one frame ID for
color/depth/motion, exact producer/consumer queue and command identifiers,
unique increasing ticket, and caller-provided same-RenderView/qualified
source/owned-lease/recorded-producer assertions. A new generation resets
SDK history. Repeated, out-of-order or missing frames **reject** rather than
invent an eligible previous frame. A successful SDK command recording
commits the admission history; failures do not promote it. The caller must
discard partially recorded command buffers on failure.

These are **caller assertions**, not independent proof of real native scene
phase, queue ownership, completed GPU fences, accepted Present or image
visibility. The real game-side producer and ordered queue/fence/Present
handoff remain to be implemented and measured; the function only records
commands in a caller-owned command buffer and cannot present by itself.
The trial is disabled in ordinary builds and does not replace old FG.

The earlier P7 log/cache integration CI found pose tuple unpacking and
malformed-cache skip errors; both were corrected before treating P7 as
reliable. Test and trial CI must be green before further integration.


## P8-A follow-up: resource lifetime and Host source receipts

The opt-in FSR3 entry refuses cross-generation backend reuse even after an
explicit history reset: borrowed Vulkan image views and FFX resources require
context recreation after GPU retirement. An SDK dispatch exception poisons
the experimental context permanently; the caller must abandon the command
buffer and recreate the backend. Standard FSR exports remain unchanged.

Opt-in Host builds with LDGF_HOST_FSR_SOURCE_RECEIPT=ON record matched
observed camera message and successfully ordered primary Present UID as
LDGF_FSR_RECEIPT. This is read-only, deliberately advertises gpu_inputs=0,
world_depth_certified=0, source_qualified=0, sdk_dispatch=0, and must
never be used by itself to authorize official FSR3 dispatch.

A separate GitHub workflow builds a pinned FidelityFX x64 trial DLL and
checks both legacy and trial export symbols. Its first run failed on the
Ubuntu runner's missing Debian apt signing keys before SDK compilation;
the workflow now uses the runner's signed Ubuntu compiler repositories.
Build and game validation remain pending until actual CI success.


## P8-A verified DLL build and bounded Host surface preflight

GitHub Actions run 48162120576 **passed** for the isolated official
FidelityFX Windows x64 trial DLL at commit 1947f407. The run pins the
SDK and Vulkan-Headers sources, compiles the shader blobs and FI/OF Host
components, cross-links a PE64 DLL and checks the separate experimental
`LdgfFsrGetTrialInterface` alongside the legacy export. The first
import-library build failed on the host assembler; using an explicit
MinGW x64 assembler fixed the PE64 relocation failure. This CI is
compile/link/export evidence, **not** a game-side FSR3 execution result.

The Host receipt experiment now includes a separate, bounded (maximum
12 observations per device lifetime) Present-time Vulkan surface
preflight: fetch bound D3D9 RT0 and depth surfaces, QI the DXVK texture
interop, read only VkImageInfo and validate matching full viewport,
extent, sample count, image shape, non-undefined layout, depth format,
transfer-source usage, and that two native VkImage handles differ.
Each `LDGF_FSR_SURFACE` log explicitly marks `source_qualified=0`,
`gpu_owned=0`, `color_pixels=0`, and
`world_depth_certified=0`. The preflight samples currently bound
surfaces after scene draws, which can contain HUD, or non-authoritative
depth. It does not provide safe FSR inputs or an image lease.

The experiment remains isolated, opt-in, bounded and read-only. The
next actual runtime step is to establish an engine-authoritative scene
boundary, retain a GPU-owned RT/depth history with proper Vulkan
transitions and fences, generate real camera motion on the same
ordered queue, and only then set source-qualified trial admission.
No game installable FSR3 build or native FG replacement is claimed.


## P8-A exact borrowed-image phase correspondence (December 8, 2026)

Read-only opt-in Host now takes **bounded** Vulkan interop image metadata
at the candidate scene camera marker (`kind=2,call=1,flags=1`) and
immediately before primary Present. `fsr_surface_identity.h` correlates
opaque image identities, exact viewport extent, image formats and
layouts, requires same generation/view and increasing event UID, and
invalidates the observation on Reset, later nonmatching camera,
invalid surfaces, or after a single comparison. A total of 24 metadata
inspections per Host device is the bound. It does not log borrowed image
addresses or retain an interop COM pointer. Synthetic C++ tests cover
cross-generation, multiple Presents, camera/Present mismatches and
resource/layout changes.

The `LDGF_FSR_PHASE_MATCH` fields `same_color` and `same_depth`
identify whether the *same native images* are still bound, not whether
their pixel content or rendering phase has semantic continuity.
`compared=1` merely means two eligible metadata observations exist.
Even `same_color=1,same_depth=1` does not certify image contents, a
completed GPU copy, scene-world depth, HUD separation, safe FSR input,
native Present ownership or generated FG output.
No new image lease, GPU submission, image transfer or FSR dispatch
is performed by this work; the executable normal Host remains unmodified.


## P8-A one-shot GPU-owned color/depth snapshot (experimental)

In `tools/host_extension/fsr_gpu_snapshot.h` the Host has an **optional**
single-shot, same-Vulkan-device color+depth GPU copy at the previously
observed camera phase (`kind=2,call=1,flags=1`). This is the first actual
GPU image-copy producer attempt in the new FSR3 Host route, not merely a
read-only resource-identity inspection. The candidate phase is **not yet**
an authoritative final scene boundary.

This feature requires BOTH an experimental Host compilation with:

    -DLDGF_HOST_FSR_SOURCE_RECEIPT=ON -DLDGF_HOST_FSR_GPU_SNAPSHOT=ON

and explicit runtime environment opt-in:

    LDGF_HOST_FSR_GPU_SNAPSHOT=1

It remains disabled in all ordinary Host builds. The optional preexisting
synchronous depth pilot and this snapshot are mutually exclusive at
runtime. A single attempt is made per device generation; exceptions disable
retry until Reset. The source color format must be RGBA8/BGRA8 UNORM, the
source depth D24S8/D32S8/D32, 1 sample, full viewport, with transfer-source
usage, non-undefined layout, max 2560x1440. The two sources must not alias.

The implementation obtains Vulkan handles through DXVK interop, allocates
separate device-local images, records both `vkCmdCopyImage` operations,
transitions and flushes both original D3D9 textures through DXVK,
waits on the source resource dependencies, submits on DXVK's locked queue,
waits for its 5-second GPU fence, then restores original source layouts
and flushes the restoration. It never reads pixels into CPU memory.
The private snapshots remain owned by the Host until Reset/DeviceDestroy.
The entire experimental path is bounded but **synchronous**, therefore
it is for controlled diagnosis only, not gameplay/performance operation.

The log `LDGF_FSR_GPU_COPY` can prove a private GPU copy was fenced and
source restoration attempted, but `source_qualified=0`,
`fsr_inputs_ready=0`, and `sdk_dispatch=0` deliberately remain false.
The source snapshots have native formats and still require depth conversion
to R32F, camera+geometry motion to RG32F, SDK-required input composition,
history persistence and robust ownership/Present scheduling. The generated
interpolated frame is not written or installed. No claim of actual in-game
FG quality is made. Windows opt-in feature-on compile is covered by CI;
game-side execution and GPU validation are **not** yet verified.


## P8-A bounded adjacent GPU snapshot history (experimental)

The optional Vulkan GPU snapshot pilot can now hold **at most two**
independently fenced, fully restored private color/depth snapshots from
consecutive observed `RenderView` identifiers in one device generation.
`fsr_gpu_pair.h` rejects duplicate/skipped views, nonincreasing event
identifiers, mismatched extent or native formats, partial/failed copies,
and generation changes. On failure or exhausted budget the experiment
does not retry. Device destruction and Reset retire both private GPU
snapshots. This is still a synchronous and opt-in test-only path,
not a perpetual FPS runtime.

`LDGF_FSR_GPU_PAIR state=2` means adjacent copies both completed and
their original D3D9 resources were restored. It **does not** mean
scene-world depth was authenticated, converted R32F depth/motion exists,
FSR3 is consuming them, or native Present has been replaced. Both
snapshots remain Host-owned; no borrowed Vulkan image identity is used
as a cross-device lease. Because the original scene boundary remains a
candidate, runtime verification is required before any promotion.

Windows MSVC CI caught Vulkan's `VkImageAspectFlags` initializer
narrowing after adding combined depth/stencil aspect handling. The
copy subresource now uses an explicitly typed aspect flag, retaining
both depth and stencil in DXVK layout transition/restoration while
copying the depth plane only. CI must be green before any game test.


### Tightened adjacent Present gate
A fenced copy now remains a *pending* observation until a successful,
ordered primary `AfterPresent` whose generation, source view and camera
message UID exactly match the pending copy. Only then is it counted as a
qualified adjacent source-history observation. A failed/missing Present,
or a second scene camera arriving while a copy is pending, permanently
terminates this bounded two-frame pilot; no unpresented history is promoted.
This remains **source-copy sequencing evidence**, never a valid FSR3
dispatch token or proof of correct depth/motion.


## P8-A private GPU depth and motion compute conversion (December 8, 2026)

The opt-in two-copy Host pilot now has an independent same-device GPU
conversion stage after the **second matched successful primary Present**.
The Host includes the pinned SPIR-V for shaders/fsr_camera_inputs.comp.
Two consecutive raw depth snapshots are processed by two ordered Vulkan
compute submissions: the previous depth is converted to R32F, then current
depth to R32F while writing RG32F camera-only motion. The second pass uses
ldgf_depth::transform(currentClip,previousClip) when a reprojection exists.
Images and barriers remain private, and submission fences are waited before
reporting LDGF_FSR_GPU_CONVERT. Only the experimental CMake and runtime
opt-ins enable this; ordinary Host builds do not compile it.

The new RG32F shader was checked independently on Vulkan against seven
pixel-level cases, including incorrect depths, history, direction and
invalid projection. The converter is **not yet game-validated** and needs
a successful Windows feature-on build. It does not certify scene-world
depth or HUD segmentation, synthesize bone-aware flow, lease images to
FidelityFX, invoke FSR3, replace Present, or establish an FPS improvement.
Because it uses synchronous GPU fences, it is unsuitable for normal
gameplay even after build success.


## P8-A official SDK input ABI admission and truthful partial handoff

The experimental official FSR3 backend now validates all nine image roles
before recording SDK commands. It rejects null or aliased images, unsupported
raw depth/color formats, unsupported flags, non-finite/empty matrices,
invalid dimensions and frame times. Normal builds retain their prior entry
point; this shape check is part of the separate LDGF trial interface.
Linux Vulkan CI exercises these failure cases. This check cannot prove
Vulkan image layout, GPU fence retirement, memory ownership or correct scene.

The isolated Host maps the two completed GPU snapshots into the legacy
adapter's raw source image roles (0=current depth, 1=previous depth,
2=current final color, 3=previous final color). The separate Host
compute converter now also allocates a private device-local RGBA8 output
target in GENERAL layout and maps it as role 6. The result is a
**partial 5/9 mapping**; role 4 (pre-UI), 5 (HUD mask), and 7/8 (near
before/after history) remain missing. Neither the R32F/RG32F conversion
outputs nor the extra output target substitute for these four roles.
The stage reports LDGF_FSR_HANDOFF known=04f, missing=1b0 after owner,
same-Vulkan-device, extent and fenced-conversion checks. It explicitly
reports sdk_ready=0 and never calls official SDK dispatch.
It is an observation of owned image identity, not a transferable lifetime
lease. The two Snapshot owners and Converter must remain alive while
their handles are referenced. A dedicated Windows x64 test verifies
slot mapping and rejection on aliases, failed fences and device changes.

For actual FSR3 dispatch we still require truthful GPU-owned Pre-UI,
HUD mask and near histories, all input/output layouts, real scene
boundary authentication, consumer queue/command identity and
synchronized generated Present with fallback. Do not install this
experimental Host or claim generated game frames based on CI alone.


## P8-A candidate pre-UI / primary Present source split and GPU HUD-risk mask

The opt-in Host pilot now separates *candidate* scene-phase color from
**primary swapchain backbuffer** color. At each of the two observed
camera frames, it retains the existing fenced color+depth candidate
snapshot. Before that frame's primary Present, it additionally takes
a separately owned, color-only, fence-completed Vulkan snapshot from
D3D9 device swapchain-0 backbuffer-0. Neither is read back to the CPU,
and both images must survive through successful matched AfterPresent.
A mismatch, unsupported native backbuffer transfer usage or failed
copy refuses the trial and never substitutes a camera snapshot as final
color. These are intentionally synchronous, four small diagnostic
captures across two frames, off by default.

This provides real distinct sources for legacy SDK raw color slots
2 (current final), 3 (previous final) and candidate slot 4 (current
pre-UI). The camera marker still cannot prove a true HUD-free final
world pass. The independent Vulkan compute shader
shaders/fsr_overlay_candidate.comp calculates full-resolution
per-pixel differences between privately fenced camera-phase and
backbuffer colors. Differences above a conservative 0.125 normalized
channel threshold are marked yellow in a separately owned RGBA8 mask.
The synthetic Vulkan test verifies exact mask pixels; the Host converter
records a third fenced GPU submission for this output. The mask's
semantic meaning is merely a **candidate overlay risk**, not
authoritative HUD localization; real scene or viewmodel changes can
generate false positives, and HUD appearing in the candidate phase
creates false negatives.

Thus the experiment can now physically source 7/9 non-aliased SDK
image roles: 0/1 raw current/previous depth, 2/3 separately captured
primary Present colors, 4 candidate Pre-UI scene color, 5 candidate
risk mask, and 6 private output. Roles 7/8 still require genuine
near-field before/after history and cannot be fabricated or
filled by aliasing another color image. The source phase,
mask and Present timing are still **not certified**. sdk_ready
remains false unconditionally and no FidelityFX dispatch occurs.
Windows Host CI compilation and real-game runtime validation
must be checked separately; do not distribute this experiment as
a production FG package.


## P8-A near-field HDR16F witness gate and explicit disabled-protection fallback

The existing Host camera/pose channel does not emit an actual
before/after near-field render boundary. The verified pose packets
describe some entities but cannot certify their final GPU color
composition. A new **reserved, opt-in** NearPhaseType=4,
NearPhaseVersion=1 observation packet and standalone Gate now require
distinct BeforeNear and AfterNear phases in the same generation/view,
strictly increasing ordered draw/command identifiers, one claimed
producer and native VK_FORMAT_R16G16B16A16_SFLOAT dimensions. There
is **no known sender currently producing this marker** and the
Host only logs the claim with producer_authenticated=0 and gpu_images=0.
The gate cannot be used to authorize any real SDK dispatch; synthetic
tests cover malformed packets, ordering errors, resets, wrong HDR
format, generation differences and producer changes.

For an **independent, near-protection-disabled compatibility experiment**,
the opt-in Vulkan Host Converter now allocates two separately owned
RGBA16F images, initializes both to transparent black with GPU
vkCmdClearColorImage, synchronizes to SHADER_READ_ONLY_OPTIMAL and
retires only after its fence. They are placeholders *solely* when
near-protection is disabled: legacy SDK frame flag 0x4 stays OFF.
This does not substitute actual near-history evidence or protect weapon
models. Neither neutral resource may alias a real image. Resource
handoff reports two separate dimensions:
- physically present image slots (9/9 after a successful private copy),
- **semantic_uncertified=0x1b0**, including candidate pre-UI,
  HUD-risk mask and disabled/neutral near inputs.

The stage's sdkReady() remains false, and the Host does not load or
invoke the official FSR3 DLL, submit generated frames or interfere
with native Present. A passing CI means the implementation compiles
and synthetic contracts pass, not that native L4D2 has authenticated
near images or that this fallback is visually acceptable. The next
requirement is a genuinely ordered engine render-boundary sender and
two independent GPU snapshots of near-before/after content, plus
scene/HUD semantic certification and safe output scheduling.


## P8-B isolated official FSR3 SDK context-init Host probe

The isolated Windows x64 Host GPU-pilot build now includes
`tools/host_extension/fsr_sdk_context_probe.h`. It is an explicitly
**two-step opt-in**, requiring that the experimental GPU snapshot Host
build be compiled and the user manually configure BOTH:
`LDGF_HOST_FSR_CONTEXT_PROBE=1` and
`LDGF_HOST_FSR_TRIAL_DLL=<absolute local path to separately built
official experimental x64 FSR DLL>`.

The probe runs only after the Host has completed its two-frame
GPU snapshot/compute conversion and inspected the current Vulkan device.
It loads only an explicit absolute local-drive DLL path (no searched
basename or network path), verifies both the legacy V2 and separate
LDGF experimental V1 API exports, then invokes the backend's
`create(VkDevice,VkPhysicalDevice,width,height)` and `destroy`
once. The log `LDGF_FSR_SDK_CONTEXT` reports
`dll,legacy_abi,trial_abi,create,destroy,detail`; it always reports
`sdk_dispatch=0,present_override=0`.

**This is a context initialization experiment, NOT frame generation**:
no `trialDispatch`, Vulkan command-buffer recording/submission,
generated frame Present, or modifications of LDB production modules.
The Host resource admission still reports `sdk_ready=0`. SDK create
may allocate Vulkan resources; never enable this during ordinary
gameplay. The CI test exercises only the default-off/no-device path;
it cannot establish that real-game context creation succeeded or
that the DLL is installed. User game testing is unnecessary until
the native game resource source and command queue conditions are
independently verified.


## P8-B isolated DXVK Vulkan queue/fence submission probe

The context-init-only experiment now has a separately gated
**empty command buffer submission** diagnostic. Compilation remains
limited to the experimental Host GPU snapshot build. At runtime it
requires all of `LDGF_HOST_FSR_GPU_SNAPSHOT=1`,
`LDGF_HOST_FSR_CONTEXT_PROBE=1`, a full local
`LDGF_HOST_FSR_TRIAL_DLL` path, and
`LDGF_HOST_FSR_SUBMISSION_PROBE=1`. The SDK DLL must have passed
both API checks and `create/destroy` successfully.

`tools/host_extension/fsr_empty_queue_probe.h` then checks that
the DXVK interop device/queue/family precisely matches the already
fenced private snapshot owner. It allocates a one-time Vulkan command
pool and command buffer, records an **empty** command buffer, submits
under the DXVK submission queue lock, waits on a 5-second fence,
and destroys the temporary command resources only after GPU retirement.
Timeouts drain the original queue before cleanup. The separate
`fsr_submit_lifecycle.h` rejects invalid state transitions,
reordered submissions, unretired resources and fence failures.
A CI state-machine regression and the default-off Windows probe
are added.

This is **not SDK recording**, not official FSR3 dispatch,
not a new interpolated image and not a generated frame Present.
The experiment intentionally proves only Vulkan command ownership,
queue submission, fence completion and bounded cleanup. The Host's
9/9 image shape report still includes uncertified scene/HUD provenance,
and `sdkReady()` stays false. Passing CI does not prove that the
probe works on an actual L4D2 + DXVK system; the game requires an
explicitly opted-in test before any claim of native success.


## P8-B recorder readiness and bounded failure policy

The empty DXVK submission experiment has **no unbounded**
`vkQueueWaitIdle` in its destructor. The CPU-side
`vkWaitForFences` budget is now 250 ms. If fence completion is not
confirmed, the pilot permanently fails closed and **intentionally
does not destroy any possibly in-flight VkCommandPool or VkFence**.
These resources are leaked until the owning VkDevice is destroyed;
this trades bounded one-shot resource loss for avoiding a main-thread
GPU hang or use-after-free. No automatic retry is attempted, and the
probe must never run during ordinary gameplay.

`fsr_sdk_input_lease.h` is a separate single-use prerequisite to
recording SDK GPU commands. It requires actual evidence for matching
Vulkan device, fenced snapshots, distinct images, monotonically
matched Present, verified world and UI render boundaries, known
source image layouts, consumer queue ownership, writable generated
output and pinned owner lifetimes. The Host logs
`LDGF_FSR_RECORD_PREFLIGHT blockers=... eligible=0` using only
facts already observed; the missing world/UI provenance and GPU
ownership proofs are **never inferred from a complete 9/9 physical
slot shape**. The default Host and production LDB have no change.
The dedicated C++17 regression rejects absent semantic evidence,
consumer queue lease, source layout, writable output and repeated
admissions. SDK Dispatch and synthetic generated Present remain off.

A true first official FSR3 dispatch will require an independently
qualified render phase and an explicit SDK command-buffer ownership
contract; testing an empty queue submission and native SDK context
creation alone are not sufficient.


## P8-C isolated *real* official SDK trial dispatch verified

The dedicated `.github/workflows/ldgf-fsr-trial.yml` now executes, in
addition to the Windows x64 DLL cross-build, the pinned **official
FidelityFX FI+OF 24-frame Vulkan smoke** under llvmpipe and Vulkan
validation. This verifies 24 synthetic source frames, three context
lifetimes, motion midpoint/silhouette, HUD preservation and meaningful
generated output. It is not L4D2 game input, interprocess transmission,
nor a replacement of the normal game's swapchain.

A separate native trial .so is built and dynamically loaded. ABI sizes,
exports and wrong-version rejections are tested. The
`tools/fsr_trial_backend_vulkan_smoke.cpp` fixture then creates **nine
distinct, owned GPU images with the actual raw depth, color, HUD-mask,
near-history and output formats**, makes a test-only source attestation,
calls `LdgfFsrGetTrialInterface(...)->dispatch` on a native Vulkan
command buffer, submits it and waits for a fence. It creates and
destroys the official backend while the borrowed VkImages still exist.
There is no game input or Present: the fixture is explicitly trusted
synthetic data, not proof of actual engine scene/HUD boundaries.
Successful Vulkan CI now proves the previously missing official
experimental ABI command recording and GPU submission path.

### Two discovered pinned FidelityFX Vulkan host-ABI defects

The first optimized native trial .so crashed in
`CreateBackendContextVK` at
`BackendContext_VK::EffectContext`. GDB showed the destination address
had only 8-byte alignment despite the SDK declaring `alignas(32)`.
The shared generator now pads and aligns the internal EffectContext
offset, and `Components` supplies an aligned scratch base plus enough
additional capacity for both alignment pads. This is localized to the
generated research adapter; the pinned upstream SDK files remain
unmodified. Its prior 24-frame standalone smoke did not exercise the
same optimized shared-library ABI and failed to expose the fault.

The original SDK source also declares six global Vulkan
`VkDescriptorPoolSize` entries, including
`VK_DESCRIPTOR_TYPE_STORAGE_BUFFER`, but sets
`poolSizeCount=5`. Validation reported missing STORAGE_BUFFER
capacity during the official 24-frame test. The generated adapter now
uses all six declared entries. The official Vulkan smoke counts both
validation warnings and errors as CI failures, so output correctness
alone does not pass over driver-contract violations.

### Boundaries still in effect

The isolated Host's actual L4D2 world/HUD image provenance is not
certified. Its production runtime does **not** issue SDK Dispatch,
cannot pass `sdkReady()`, and does **not** inject generated images
into the game's Present pipeline. A synthetic native trial submission
is a meaningful integration milestone but does not establish a
release-ready FG path, performance gain, crash safety or real-game
device correctness. No LDB stable production code was changed.


## P8-D measured primary Present cadence and private-image layout admission

The real-game opt-in Host candidate now measures elapsed time between
**two accepted, consecutively viewed, successful primary AfterPresent
events**, using monotonic `std::chrono::steady_clock`. It reports
`LDGF_FSR_HANDOFF frame_ms=... cadence_ok=...` and uses the measured
millisecond delta in `LdbFsrFrame::frameTimeMs`, replacing the SDK
structure's default 16.6667ms assumption. `fsr_present_cadence.h`
refuses invalid/nonadjacent presents, generation changes, repeated or
reordered tickets, and intervals outside [4, 250] ms. These are
**Host-observed AfterPresent timestamps**, not authoritative DXGI/Vulkan
scanout times; CPU stalls in the pilot can lengthen the observed interval.
We do not quietly fall back to a fixed frame rate.

`Snapshot::Resources` now describes the layout of each completed
privately copied image. Color and depth snapshots are separately fenced
and end `VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL` after transfer.
`Converter::PrivateOutputs` declares the actual output, depth, motion,
HUD-risk-mask and neutral-near layouts after its three submissions.
The `fsr_trial_stage` rejects mismatched layouts (scene/color/depth
sampling vs GENERAL mask, motion, depth conversion and output) and
reports `layouts_ok`, `output_writable` in the Host handoff. These
two facts may advance the isolated SDK recording lease's
`CorrectSourceLayouts` and `OutputWritable` bits. The source still
lacks verified world/HUD render boundaries, explicit SDK consumer
queue lease and lifetime pinning, so `sdk_ready` and Dispatch remain
**OFF**.

CI includes deterministic cadence tests and negative Vulkan-layout
contract tests. There is no new installed game binary, no official FG
Present, no performance or visual quality claim.


### P8-D GPU timeout lifetime update (snapshot + converter graph)

The opt-in camera/depth and independent Present Vulkan snapshots, as
well as the GPU depth/motion/HUD converter, now use a **250ms bounded
Vulkan fence wait**, rather than five-second stalls followed by
unbounded `vkQueueWaitIdle` calls on the game's render thread.

A submit may fail after partially accepting GPU work. Each one-shot
owner sets its `pending` state before queue submission, and never
destroys possibly in-flight image, view, descriptor, pipeline, fence or
command pool allocations on error or timeout. The Host's
`retireTrialSnapshot` additionally treats its converter and all four
source image owners as **one dependency graph**. If any submission is
still pending, *all five* owners are quarantined (native resources
intentionally unreclaimed until device teardown); the experiment is
disabled for that attempt. This is deliberate fail-closed safety, not
a general-purpose asynchronous resource collector. A failed session
must be restarted rather than retried immediately.

CI now rejects accidental reintroduction of blocking queue idles,
unbounded five-second fence budgets and partial-graph retirement.
No FPS benefit has been demonstrated: synchronous copies remain an
expensive experimental diagnostic and **not an appropriate per-frame
production FG method**. The next engineering milestone requires
proper asynchronous per-frame lifetime tracking tied to the DXVK
consumer queue and engine-authenticated scene/HUD capture phases.


## P8-E Bridge semantic source boundary → actual D3D9 surface metadata and one-shot GPU pixel copy

The existing `integration/semantic` transport already has ordered
`Main → WorldDepth → SceneBeforeHud → primary Present` marker semantics.
Prior to this change, its Bridge receiver only validated marker syntax and
order; it did **not** touch the D3D9 images bound when the markers arrived.

The isolated `semantic_host.h` now examines the **actual server-side
D3D9 render target 0 and bound depth stencil** at each accepted depth and
pre-HUD marker. It records format, extent, no-MSAA and same-frame,
same-device, increasing-sequence witnesses and rejects surface
mismatches. The `semantic_surface_witness.h` contract and Linux tests
are independent of Direct3D. The modified Bridge header is compiled
against real Windows SDK D3D9 interfaces in the Host CI via a test-only
logger shim. The pinned experimental Bridge preparation now installs
the new header; no production LDB patch changes.

There is also a separate, **default-disabled, one-shot research-only**
GPU pixel-copy probe: set `LDGF_SEMANTIC_GPU_SCENE_PILOT=1` before
loading the opt-in semantic Bridge server build. On the first well-formed
`SceneBeforeHud` marker whose surface metadata matches the prior
`WorldDepth` marker, it creates a separate non-MSAA D3D9 render target
and calls `StretchRect` on the current RT. This records a real GPU-only
copy at the serialized Bridge command boundary. No CPU readback, GPU
fence wait, swapchain substitution or additional Present occurs.
The temporary D3D surface is held through the native Present and
released on Present/Reset/destroy. A failed copy permanently disables
the one-shot probe for that Bridge device; ordinary gameplay does not
enable it.

**Critical remaining gap:** neither the marker producer's engine phase
nor the resulting pixel copy is currently authenticated as an actual
HUD-free final world image. The Bridge-side temporary image has no
fenced Vulkan owner lease and is **not** exported to the Host SDK.
`observer_only=1`, `gpu_copy_fenced=0` and
`hud_phase_certified=0` remain explicit. This is a measurable stage
towards real scene color, not an authorization for FSR3 Dispatch.
A later step must connect an authenticated engine producer to the
Bridge marker, then transfer the exact owned source snapshot and GPU
completion proof into the Host frame graph.

## P8-F one-shot GPU scene copy failure diagnostics

The experimental Bridge server now records GPU pilot result codes and HRESULT in the existing LDGF_SEMANTIC log. The codes are:

- 0: not attempted (including a missing producer or default-disabled setting).
- 1: GetRenderTarget(0) failed or returned null.
- 2: GetDesc failed or source extent, format, or MSAA did not match.
- 3: CreateRenderTarget failed or returned null.
- 4: StretchRect returned failure.
- 5: StretchRect accepted a GPU-only copy into a private D3D9 surface.

The corresponding fields are gpu_pilot_result and gpu_pilot_hr, alongside the original gpu_pilot_attempted and gpu_pilot_copied. A successful StretchRect is not a GPU fence, Vulkan ownership lease, or HUD-free proof.

Only with the explicitly opt-in semantic Bridge build, set LDGF_SEMANTIC_GPU_SCENE_PILOT=1 before launching the game to permit one attempt per device. Capture LDGF_SEMANTIC logs through primary Present. If unmarked grows and surface_samples stays zero, the missing game-side producer remains the blocking dependency.

Current repository integration supplies the IBoundaryStream client transport and Bridge receiver but does not certify an engine render-stage producer for Main, WorldDepth, and SceneBeforeHud. The read-only game probe collects interface and label candidates, not authenticated runtime hook order. Keep observer_only=1, gpu_copy_fenced=0, hud_phase_certified=0 and FSR3 Dispatch disabled until source provenance and Vulkan lifetime ownership are demonstrated.


## P8-F COM identity continuity at observed D3D9 phases

The Bridge receiver now resolves the canonical IUnknown identity for the currently bound render-target and depth-stencil surfaces at each marker. The two observations must agree on both identities, not merely on format and extent. This is a conservative fail-closed condition: legitimate engine switches between two equivalent surfaces will be rejected until authenticated and modeled explicitly. Identity values exist only inside the Bridge process; they are not serialized over the wire, retained as a GPU lease, or emitted to logs. A surviving match still does NOT prove that the engine produced an actual HUD-free final world frame or that the copy completed on Vulkan. No official FSR3 Dispatch is authorized by this condition.
