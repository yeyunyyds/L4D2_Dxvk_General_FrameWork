# Product semantic research — P1 (independent of Host diagnostics)

Baseline frozen by immutable commit: [Host Schema 10](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/tree/8bdd694af28833ca301067aee302e805c480dd12). No new runtime hook, no change to FSR3, LDB, Observer, production settings, or diagnostic Host in P1. This is a portable policy and evidence contract, not a release.

## Source evidence boundary

Public Valve Source SDK 2013 provides architectural analogues, NOT an exact L4D2 binary/ABI match. The previously discussed L4D2 source mirror was not independently revalidated in this step; do not use it as authority for installed entry addresses. No copied third-party implementation.

- [Client view renderer](https://github.com/ValveSoftware/source-sdk-2013/blob/master/src/game/client/viewrender.cpp) and [RenderView contract](https://github.com/ValveSoftware/source-sdk-2013/blob/master/src/public/cdll_int.h): main view, independent viewmodel and HUD draw semantics are research targets. Need exact L4D2 ordering and auxiliary-view exclusions; neither the outer view scope nor a Studio pre-call is proof of world-depth completion.
- [Viewmodel render groups](https://github.com/ValveSoftware/source-sdk-2013/blob/master/src/game/client/c_baseviewmodel.cpp): verify native viewmodel category rather than infer from weapon model name.
- [Model render descriptors](https://github.com/ValveSoftware/source-sdk-2013/blob/master/src/public/engine/ivmodelrender.h), [Studio geometry structures](https://github.com/ValveSoftware/source-sdk-2013/blob/master/src/public/studio.h), [model metadata interface](https://github.com/ValveSoftware/source-sdk-2013/blob/master/src/public/engine/ivmodelinfo.h): engine-owned geometry and model revision are candidate research boundaries. Need lifetime and actual draw/LOD/body/material coverage proof. Do not introduce unverified calls or treat local MDL/VVD/VTX cache as the actual draw.
- Existing LDGF evidence: candidate Studio camera/palettes + ordered IPC and Present association; late depth changes show early depth is incomplete, not which later phase is authoritative. Schema 10 did not execute model A/B because cache misses. Current candidate raster is not a certified visible mask.

## First product deliverable

Improve the current protection behavior before requiring full motion. Existing controls hud, viewmodel, fpb_protect, dynamic_models remain user-owned. Map their resolved settings to four separate category bits. The independent policy oracle has three modes: Legacy (default), Augment (verified positive adds protection, never removes existing protection), ReplaceVerified (only complete, verified category coverage may replace its legacy mask). Unknown/partial coverage cannot erase existing protection. Same exact device/generation/frame, extent, single-sample snapshot ID, ordered boundary, pixel alignment, visible coverage, retained resource required. No CPU per-pixel evaluation in production; truth table is the reference for a future GPU implementation. This is not a mask producer, resource lease or provider adapter.

## Ordered gates, not more diagnostics

1. Establish exact main-view / complete world depth / pre-HUD / viewmodel boundaries on the installed L4D2 build, with source-to-runtime evidence. Include auxiliary views, resets, spectator and mods. Do not promote existing Studio phase IDs to authoritative boundaries.
2. Choose the smallest native resource path for actual visible category coverage. HUD and viewmodel first if a reliable stage is established; dynamic/FPB remain legacy until positive coverage is proven. No manual cache in the product; existing cache is research fallback only. Geometry identity must reflect actual selected draw and lifetime; avoid reimplementing material system.
3. Establish GPU mask parity in a local offline fixture against the truth table. Measure pixel alignment and false negatives with reference captures. Incomplete category coverage cannot replace legacy. Preserve settings and independently disable each new category.
4. One isolated depth compute ablation (no statistics / conversion only / reprojection only / sparse statistics) with GPU timings before any async work; stop once core cost is known. Do not grow Host diagnostic framework.
5. Only after quality and P95 budget gates, consider a real adapter and provider comparison. FSR3 integration explicitly deferred.

Budgets from original plan: CPU P95 <=0.5 ms/frame; added GPU motion <=2 ms/frame at 1080p, measured against the existing product, not diagnostic timing. No new per-draw waits or full-image IPC. Runtime test is not requested by this commit, since policy tests are independent and no DLL behavior is changed.

## Acceptance

C++17 strict and ASan/UBSan tests for exact frame, resource identity, extent, sample count, unknown stage, visibility, alignment, missing retention, contradictory evidence, overlapping categories, partial coverage, disabled settings and exhaustive valid bit combinations. Synthetic policy only, does not establish native semantics or GPU performance.
