# LDGF dual-plugin architecture decision — 2026-12-08

Status: adopted for the research branch; **not yet a working end-to-end consumer**.

## Components and ownership

1. **x86 L4N producer plugin, in left4dead2.exe**: observe Source main view, Studio instances, stable EHANDLE with serial, model revision, bone-to-world poses, material/mesh references and exact source draw phase. Emit bounded typed semantic messages. Do not transmit whole images or borrowed game pointers. A successful send means publication, not x64 GPU acceptance.
2. **LDB v1.3.6 Client/IPC + x64 Host**: stable D3D9 proxy and command transport. The official release remains unchanged. A version-pinned experimental adapter may be used for necessary capabilities without modifying the released binaries.
3. **LDGF x64 Host extension loaded in the LDB Host process**: receive typed messages; bind exact frame/generation/sequence to actual D3D9 execution; own geometry cache, previous/current pose history, compute command submission, GPU leases and validity masks. The Host plugin and DXVK reside in the same process; DXVK is *not* a downstream process or a generic plugin loader.
4. **DXVK x64/Vulkan**: execute real D3D9 rendering and own Vulkan image/queue resources. The Host extension may use supported interop only when its exact lifetime, layout and queue semantics are established.
5. **Consumers**: existing official FSR3 + Asteria frame generation consumes valid motion/depth/scene products; a future RT backend consumes the shared model geometry, instance, material and transform data. Neither algorithm belongs inside the x86 producer or the generic scene core.

## LDGF experimental extension interfaces (not part of official LDB)

- The checked-in `integration/host_extension/host_extension_client_api.h` defines a versioned x86 D3D9 device `IStream::Activate/Submit(channel,type,data,size)`, maximum message payload 16,384 bytes.
- The checked-in `host_extension_api.h` declares V1 lifecycle events and a separate `OnMessage` export. `tools/host_extension/host.cpp` implements `LDBHostExtensionGetApiV1` and `LDBHostExtensionOnMessageV1`.
- `diagnostic_wire.h` already defines Type3 Version2 verified EHANDLE/bone pose messages. Preserve and extend these contracts; **do not add another parallel semantic IPC stream** without evidence it is necessary.
- The Host-plugin entry points and typed message transport are **LDGF-specific custom extensions**, not features expected from the official LDB release. Their absence from official LDB v1.3.7 or v1.3.6 is intentional. Before game testing, verify the matching LDGF-custom Client/Host adapter build and exact underlying LDB compatibility.

## Runtime consumer qualification

`integration/semantic/runtime_capabilities.h` is a portable **policy contract**, not an authority or an implementation that automatically sets capability bits. It separately gates:
- Transport: both plugins active, ordered messages, producer packet sequence explicitly echoed at Host receipt.
- Motion: transport plus validated instance/pose, native main-world draw phase, retained geometry revision, aligned visible depth, GPU queue and lifetime.
- FrameGeneration: motion plus a proven presenter. FSR3 must fail closed when its motion input is missing; this does not require disabling legacy GF fallback.
- RayTracingScene: scene geometry, verified identity and transforms, queue/lifetime, independent of scene-depth requirement for a motion buffer. RT still needs texture/material fidelity and real BLAS/TLAS build; passing the basic scene gate is not a complete RT implementation.

**Do not call independent host callback counts, Bridge UIDs, Source frame IDs, or VkImage handles equivalent.** The sequence echo requires a future packet/receipt integration. Until the proper x86 producer + Host code actually checks each predicate, all runtime bits should remain unset.

## Next implementation milestones

1. Maintain a small, version-pinned **LDGF-custom LDB adapter build** and check its Client Submit, Host OnMessage and lifecycle event ordering against an in-game trace. Use official LDB v1.3.7 as the current stable baseline, or v1.3.6 when its existing research adapter is known compatible. The official releases themselves are not required to expose any plugin entry points.
2. Reuse the VerifiedPose producer/Host path and give each semantic packet a stable explicit frame/generation/sequence receipt. Only verified source submissions can enter Scene Core.
3. Move owned geometry/pose into a shared GPU Scene Core; prove current/previous matrix space and visibility, without assuming same render-target identity at world-depth and pre-UI stages.
4. Render real Vulkan motion vectors to a private output and compare against known animation/occlusion before integrating the existing GF FSR3/Asteria leases.
5. Add material/mesh revision data suitable for an eventual BLAS/TLAS consumer. Don't build RT output or a second swapchain/FG provider prematurely.

Default-disabled, research branch only. Official LDB and shipped GF unchanged.

## Current implementation checkpoint

- Confirmed by project owner: **official LDB does not provide the LDGF Host plugin entry point**. The extension is deliberately supplied only in the LDGF custom experimental adapter. Do not spend time trying to discover it in an official release or treat its absence as a compatibility failure.
- The prior CI #280 failed solely in native Strict C++17 test execution: workflow text contained literal backslash-n characters that appended the next command to the g++ arguments. The native workflow script was corrected.
- `integration/host_extension/frame_envelope.h` now defines Type 5 / Version 1, a strict 56-byte claimed producer frame + generation + view + source-local sequence marker using the **existing** LDGF extension channel. Existing Type 3 VerifiedPose is unchanged.
- The L4N Studio Observer now emits Type 5 FrameObservedView (kind=5, flags=1) immediately after a successfully published camera packet on the same producer thread. The field named frame is explicitly its RenderView ordinal, NOT a verified Present frame or main scene render frame; producer token combines the observed device epoch and thread ID, while sequence is a separate monotonically increasing publication counter. The x64 Host parses Type 5 and logs a diagnostic receipt with producer-claimed identifiers alongside independently observed Host device/generation/message UID; this is NOT yet a certified native-frame receipt. Do not set runtime capability flags merely from decoding it. In particular, its source-local sequence must not be compared numerically to unrelated LDB command UIDs. A future Host receipt must explicitly echo the producer's sequence and independently attest ordered command execution before using `runtime_capabilities.h`.

Next milestone is to measure real ordering using a version-pinned **LDGF custom experimental adapter**. Official LDB is expected not to have these exports; never install the plugins against an unmodified official Host and expect them to load.

The Producer now sends two separate typed messages, camera then observed-view, using the **LDGF-custom** Device Submit path. Host message ordering in the corresponding custom build needs a real-game trace. Both are observer-only; no FSR dispatch, GPU image ownership, or RT geometry claim follows from a positive receipt.

## P8-F dual-plugin correlation milestone

The existing L4N Producer publishes a Camera (Type 1) followed by an unverified RenderView envelope (Type 5). The x64 Host now uses the portable `ViewCorrelator` to check the pair on the same Host device stream, compare native Host message UIDs in their *own* domain, require camera view and extent agreement, and reject repeated producer sequence numbers or a changed producer token without reset. The Host emits `correlation` and `camera_view_match` in the existing `LDGF_FRAME_ENVELOPE` diagnostic log.

A successful `correlation=0` proves only that the two observed messages were associated by this Host receiver. It **does not** prove native Present identity, producer truthfulness, true main-view draw coverage, mesh/pose lifetime, actual Vulkan image readiness or FSR3 SDK admission. Only Type 5 `FrameObservedView` is eligible for this correlation; no other declared phase marker can masquerade as RenderView evidence. Reset invalidates the correlator. This path is observational and adds no GPU submissions.

Official LDB v1.3.7 is the current stable release. The LDGF-specific extension must be supplied through a separate matched adapter based on v1.3.7, or the previously tested v1.3.6 adapter. Neither official release is expected to load LDGF Host plugins without customization.

## P8-F VerifiedPose association checkpoint

The x64 Host now records `camera_envelope_associated=0/1` on the existing
`LDGF_POSE_EHANDLE` log line. It is 1 only after a matching Camera + Type5
observed-view envelope on the same Host device, with matching view/extent,
increasing producer sequence and Host delivery UID. A new camera invalidates
the old association; reset destroys it. The pose remains in the original
bounded diagnostics history even if the association fails, so baseline
behavior does not change. This is *association evidence*, not proven engine
draw coverage, bone-to-bind convention or GPU visibility.

CI #294: source-semantic native, Windows observer/Host, shader and engine
tasks passed; resident-integration failed its pre-existing DXVK/Vulkan
fixture, reporting validation issues involving image layouts and invalid image
handles. Track this separately rather than altering the plugin ABI or
silencing validation. Official release extension absence is an intentional
architecture fact, not an unresolved binary-qualification task.

## Baseline clarification — 2026-12-08

Project owner confirms: official LDB **v1.3.7 is current** and official LDB **does not have a Host-plugin entry point**. LDGF adds it only in a separate custom research adapter. Stable v1.3.6 remains an acceptable compatibility baseline. Thus the gating question is no longer *whether official LDB contains the extension*, but *whether the matched LDGF-custom Client/Host adapter passes native ordering, lifecycle and GPU lease tests against its pinned LDB baseline*. Do not modify official LDB main, silently mix Host/Client versions, or treat experimental ABI as a shipped public contract.

## Reused prior plugin-enabled LDB — verified repository provenance

Located the actual prior experimental Bridge branch at
`yeyunyyds/L4D2_Dxvk_32to64_Bridge@84784fada8eebb864a4a63d4cbc8df3e4a1dc2ee`,
branch `research/v136-host-extension` (v1.3.6-derived).
It contains `plugins/host/host_extension_api.h`,
`plugins/host/host_extension_client_api.h`,
`tests/test_host_extension.py` and a patched Bridge with
`Bridge_HostExtensionActivate`, `Bridge_HostExtensionMessage`,
`LDBHostExtensionGetApiV1` and `LDBHostExtensionOnMessageV1`.

Both experimental adapter header **Git blob IDs match byte-for-byte** the
copies in `integration/host_extension` in this LDGF branch. The exact
adapter commit, patch blob and header blobs are pinned in
`integration/ldb/host-extension-adapter.lock.json`.

Repeatable preparation:
```powershell
python scripts/prepare_ldgf_host_adapter.py
python scripts/verify_ldgf_host_adapter.py --source .research/ldgf-v136-host-extension
```
The prepare script checks out only the pinned historical **custom** LDB
repository commit; it neither builds nor installs anything. Build its matched
Client/Host binaries using that checkout's own documented Windows MSVC workflow.
The extension's `server.plugins` configuration is opt-in (default False).
Use only with matching x86 Producer and x64 Host Plugin; never mix official
LDB Client/Host with this experimental custom adapter.

**Important separation:** `scripts/prepare_semantic_bridge.py` makes an
older pinned GF Bridge semantic `IBoundaryStream` fixture using a DIFFERENT
COM GUID and transport protocol. It cannot replace the verified
`ldb_extension::IStream` custom Host-plugin adapter; do not silently mix the
two pathways. This is a provenance/ABI resolution, not proof of live gameplay
with the newest observation packets. Before true GPU motion output, gather
matched experimental in-game messages and a verified Present/frame lease.
