# LDGF: transport-only world/depth/before-HUD phase gate (research)

This is a **provenance gap audit**, not a render pipeline or FSR3 Dispatch
implementation. It is designed to make missing evidence explicit rather than
mistake producer-provided phase strings for native engine authority.

## Existing inputs and the missing evidence

The existing optional Host V1 message channel can carry
`FrameEnvelopeType=5` with `FrameMain`, `FrameWorldDepth`, and
`FrameBeforeHud`. A producer can declare these events, but V1 does not
authenticate which engine render pass emitted them, grant access to a
pre-HUD GPU image, or certify that any depth surface contains the scene
depth pixels for that same color frame. The only real Host lifecycle
callbacks available are DeviceCreated/Destroy, Before/AfterPresent and
Before/AfterReset.

A completed **transcript** means only that Host observed the sequence:

```text
Camera message (view V, extent W x H)
  -> FrameMain (producer P, frame F, view V, generation G)
  -> FrameWorldDepth (same P/F/V/G/W/H, increasing sequence/UID)
  -> FrameBeforeHud (same P/F/V/G/W/H, increasing sequence/UID)
  -> native BeforePresent (one matching Present callback)
  -> native AfterPresent (same UID, success)
```

The source/target packet is treated as an untrusted claim, including
its producer identity, frame number, stage name and dimensions. Host
message UIDs are checked only within their own message sequence;
the producer sequence is checked within its producer domain; the native
Present UID is paired only with its corresponding Before/After callback.
**These separate identifier domains must never be equated.**

On a missing/reordered stage, replayed producer sequence or frame,
changed producer/extent/view, missing camera, intervening new camera,
failed Present or Reset, the current transcript is refused and no
source qualification is emitted.

## Actual implementation

`tools/host_extension/fsr_world_phase_audit.h` is a portable, bounded
state machine with no GPU calls, dynamic image owners or SDK reference.
`host.cpp` builds the gate only when both
`LDGF_HOST_FSR_SOURCE_RECEIPT=ON` and
`LDGF_HOST_FSR_WORLD_PHASE_AUDIT=ON` are set; it remains inert unless
`LDGF_HOST_FSR_WORLD_PHASE_AUDIT=1` is explicitly set at runtime.

Logs use `LDGF_WORLD_PHASE_CONFIG`, `_PACKET`,
`_BEFORE_PRESENT` and `_PRESENT`. Even a matched transcript always
includes:

```text
transport_ordered=1
producer_authenticated=0
world_render_verified=0
native_color=0
native_depth=0
sdk_dispatch=0
```

No event in this audit may trigger a source copy, alter existing DXVK
queue locking, or release a borrowed image. The existing async Color
lease owner is a **separate** experiment. A Present backbuffer can
already contain HUD or composition; comparing opaque packet identities
to the backbuffer does not solve that.

## Testing strategy

`tests/semantic_fsr_world_phase_audit_cases.cpp` covers full
transcript pairing and failure of wrong order, missing depth,
producer frame/sequence replay, changed extent/producer, wrong Present,
intervening camera, invalidation and Reset.

A separately built Windows Host DLL exercises the actual optional
`LDBHostExtensionOnMessageV1` API in the existing pinned
DXVK/Wine/Mesa llvmpipe fixture. Synthetic camera and Main/Depth/HUD
packets are deliberately injected into the message API. Exactly three
test frames have a complete transcript; three test frames intentionally
have missing depth, wrong extent, or stale sequence. The strict
`scripts/verify_ldgf_world_phase.py` analyzer rejects any false GPU
or renderer authority and cross-checks this against the separately
validated 24/24 async Color source-retirement test.

**Passing synthetic packets is not evidence that L4D2 actually emits
these events, nor that a Main/Depth/BeforeHUD source is GPU-owned.**

## What real-game evidence is needed next

The next blocker is a game-side or verified D3D9 command-stream
producer that can attest, in order, actual world draw completion,
the specific pre-HUD color resource and depth attachment, and their
GPU ownership/fence semantics. It must preserve same-device/queue,
generation, camera, frame, extent and native Present association,
including game Reset, map switch and secondary views. Only then can
the already validated asynchronous GPU lease machinery be adapted
to a real world Color+Depth pair, followed by motion qualification
and FSR3 SDK dispatch testing.

No game binaries or engine implementations are imported
for the transport-only gate. Production/main,
LDB, and default Host behavior are unchanged.

## Confirmed CI outcome

[Research CI #48534253455](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48534253455)
fully passed, including separate Windows Host build, runtime activation
gate, actual Host OnMessage callback execution on DXVK 2.6.1,
independent 24/24 native Color resource lifetime validation, and Vulkan
Validation. The final packet-audit report was:

```text
synthetic_claim_frames=6
phase_packets=17
phase_rejected=6
transport_pairs=3
producer_authenticated=false
world_render_verified=false
gpu_color_depth_owned=false
fsr3_dispatch=false
errors=[]
result=PASS
```

The native Host now reports the final camera/packet/paired/rejected
counters at DeviceDestroy and BeforeReset; the verifier rejects
missing or contradictory summaries. These results establish the
instrumentation and fail-closed transport semantics, not actual
L4D2 producer support, pre-HUD GPU ownership, or FSR3 input quality.

**Release decision:** remain exclusively on
`research/source-semantic-fg`; both compile-time and runtime flags
remain disabled by default. The next step requires evidence from a
verified main-world rendering producer rather than further synthetic
packet successes.

## Second-stage read-only native Color/Depth identity observation

A further strictly opt-in experiment introduces
`LDGF_HOST_FSR_PHASE_SURFACE=ON` (which requires
`LDGF_HOST_FSR_WORLD_PHASE_AUDIT=ON` and source receipts), and runtime
`LDGF_HOST_FSR_PHASE_SURFACE=1`. All are disabled by default.

At an *accepted* `FrameWorldDepth` packet, `FrameBeforeHud` packet
and matching native `BeforePresent`, the Windows Host samples the
currently bound D3D9 render target 0 and depth/stencil surface. It
queries DXVK interop image handles, creation format, image extent and
layout using read-only interface methods. Each observation is
correlated with the same device identity, Host generation, producer
view/frame and message/Present UID. This probe is limited to **24
surface checks per device generation** and resets on intervening
cameras, incorrect messages, Reset and teardown.

The log `LDGF_WORLD_SURFACE` reports whether bound Color and
Depth were available and whether the anonymous native GPU image
identities, extents, formats and layouts were unchanged across
Depth → BeforeHUD → Present. Raw handles are **never printed**.
The probe never acquires resource ownership, modifies layouts,
submits Vulkan work, locks GPU queues, or enables FSR3.

A separate synthetic DXVK fixture now binds *real* D3D9 depth
attachments, then replaces the depth surface for one claimed
BeforeHUD frame. This tests that the Host observes resource identity
changes instead of merely trusting text labels. The fail-closed
validator reports genuine image availability independently:
an unavailable depth interop image must remain **unverified**, not
be represented as a successful pair. The original asynchronous
Color source owner still independently requires all 24/24 GPU copy
leases and both return-fence completions.

Critical epistemic limit: an image bound at a *claimed* renderer
marker is a real D3D9/DXVK resource observation but is **not**
automatically world-color or pre-HUD-depth content. The same image
may be reused and overwritten by draws between stages, and
identity/format equality cannot prove unchanged pixel contents.
Authenticated game render-phase provenance, actual pre-HUD source
ownership, and same-frame GPU Color+Depth **copies** are not yet
available. Those are mandatory gates before enabling motion and
FSR3 Dispatch.

## DXVK native RT/DS identity sampling validated

[GitHub CI #48537288094](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48537288094)
completed the actual Windows Host DLL build and separately gated
read-only native D3D9/DXVK phase-resource experiment under pinned
DXVK 2.6.1 and Vulkan Validation. The new real-GPU-handle metadata
observation returned:

```text
bound_surface_samples=9
native_depth_hud_pairs_complete=3
native_identity_observed=true
world_render_verified=false
pre_hud_verified=false
depth_pixels_verified=false
fsr3_dispatch=false
errors=[]
result=PASS
```

Three of the six synthetic-claim frames had a valid transport
sequence and real native Color/Depth image metadata. The test
program deliberately replaced the *actual D3D9 depth/stencil
attachment* just before one `BeforeHud` claim, and the strict
log validator rejected a false same-depth identity in that frame.
The other two unchanged controls also retain exact identity checks.
The 24/24 asynchronous Color copy/return leases passed independently
in the same CI run; there were no Vulkan validation errors.

This is **stronger than textual frame-envelope correlation**:
bound DXVK images were actually queried and their identities
compared in Host memory (no opaque handles persisted to logs).
It is **not** enough to establish a main-world draw boundary
because the messages were intentionally synthetic. The Host did
not copy world Depth into private GPU storage, preserve a
Depth source lease or establish scene-pixel contents.

The next engine-independent diagnostic should observe such
binding transitions under genuine game rendering messages.
If the game supplies no world/depth/before-HUD markers, the existing
`LDGF_WORLD_PHASE_STOP` counters will demonstrate a missing
producer rather than incorrectly enabling FSR3.

## Live-game producer evidence handoff

The bounded source-claim and native-attachment experiments are now
complemented by a field-oriented, file-only diagnostic:
`scripts/audit_ldgf_live_producer.py`. Full compatibility requirements
for the separately pinned custom Bridge Host adapter, real game capture
instructions, explicit no-production/VAC assumptions, and the evidence
thresholds for a genuine pre-HUD Color/Depth boundary are recorded in
[the live producer field gate](ldgf-live-render-producer-field-gate-2026-12-10.md).

This is the research handoff point: further simulated stage packets
cannot establish engine renderer provenance. Until a real command
producer is independently verified, FSR3 Dispatch remains disabled.
