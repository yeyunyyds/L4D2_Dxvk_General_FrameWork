# LDGF live render-producer evidence gate (research, 2026-12-10)

## Research result and remaining blocker

The native DXVK 2.6.1 synthetic phase-surface test passed:
[CI #48538368884](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48538368884)
reported nine Color/Depth-bound observations, two unchanged native
image-pair controls and one detected depth-attachment switch.
The test still set `world_render_verified=false`,
`pre_hud_verified=false`, `depth_pixels_verified=false`, and
`fsr3_dispatch=false`. It does not establish actual game evidence.

The *real* LDB Client has existing Direct3D9 command entry points,
including draw calls, `SetRenderTarget`, `SetDepthStencilSurface`,
and `EndScene`. However neither standard LDB nor the pinned LDGF
custom Host adapter produces authoritative `FrameWorldDepth` or
`FrameBeforeHud` messages. The custom adapter **transports** extension
messages; it does not create renderer-stage claims. The Host itself
cannot infer a pre-HUD world boundary merely from `Present`,
an `EndScene` call or RT/DS identity equivalence.

The next critical research task is an independently verified
producer on the actual game render command path, with trustworthy
ordering and provenance. That work must NOT be replaced with more
synthetic `FrameEnvelope` messages or GPU image identity comparisons.

## New offline Host evidence audit

`scripts/audit_ldgf_live_producer.py` reads an existing
`LDGFHost.log`, directory of `.log` files, or ZIP archive without
extracting it. It collects:

- native Host session creation, camera observations and teardown;
- claimed phase packet and successfully paired Present counts;
- final device-generation phase-transport and surface ledgers;
- available Color/Depth interop **at Present** (which can be
  post-HUD or stale), and native images at claimed phase boundaries;
- missing producer, missing Depth/Present association, malformed
  counters or unjustified renderer/GPU authority claims.

It classifies
`phase_audit_not_enabled`,
`no_camera_or_phase_messages`,
`camera_present_no_phase_producer`,
`phase_messages_without_native_present_pair`,
`phase_claims_paired_no_native_depth_proof`, or
`bound_native_color_depth_seen_no_scene_authority`.
Malformed/incomplete evidence is rejected instead of assigned
a GPU-ready classification.

All reports explicitly retain
`producer_authenticated=false`,
`world_render_verified=false`,
`pre_hud_verified=false`,
`depth_pixels_verified=false` and
`fsr3_dispatch_eligible=false`. The optional input origin label
`game-reported` is a human report, **not** code authentication.

For a diagnostic file already acquired:

```powershell
python scripts/audit_ldgf_live_producer.py "D:\LDGF-Research\LDGFHost.log" --origin game-reported > field-audit.json
```

Or inspect a previously saved diagnostic ZIP:

```powershell
python scripts/audit_ldgf_live_producer.py "D:\LDGF-Research\logs.zip" > field-audit.json
```

Run this command from the LDGF research repository root.
For a complete device-generation summary, end the game session
normally before collecting `LDGFHost.log`; otherwise the
`*_STOP` ledgers may be absent, correctly producing FAIL.

## Compatibility and manual field gate

**Do not combine official LDB binaries with the custom adapter
Client/Host pair.** The public production LDB `main` branch does
not implement the optional LDGF Host extension ABI. The standalone
Host/DXVK CI loads the DLL directly and does **not** imply that
the official game installation can load it.

The independently pinned research adapter is described by
`integration/ldb/host-extension-adapter.lock.json`:
LDB branch `research/v136-host-extension`, commit
`84784fada8eebb864a4a63d4cbc8df3e4a1dc2ee`.
Use `python scripts/verify_ldgf_host_adapter.py` to verify the
local shared-ABI contract. The custom adapter and Host must be
built together, and the adapter's Host plugin loader is enabled
only with `server.plugins=True`. It searches for
`HostPlugins\\LDBHostExtension.dll` beside the custom Host executable,
not a system-wide DLL or a generic L4N plugin directory.

Use a separate nonproduction game installation/backup and test
with non-secure gameplay (for example `-insecure`). Do not make
a VAC safety assurance for these experimental binaries. Do not
replace any released LDB or LDGF build in place.

First field experiment is observational ONLY. Use the separate
`HostPluginsPhaseSurface/LDBHostExtension.dll` CI test artifact
paired with the matching research adapter, and set the Host
process environment variables:

```text
LDGF_HOST_FSR_WORLD_PHASE_AUDIT=1
LDGF_HOST_FSR_PHASE_SURFACE=1
LDGF_HOST_FSR_ASYNC_PRESENT=0
LDGF_HOST_FSR_ASYNC_MARKER_RETIRE=0
LDGF_HOST_FSR_ASYNC_FAST_MARKER=0
LDGF_HOST_FSR_ASYNC_OBSERVED_WARMUP=0
```

The artifact is a **research DLL**, not a standalone replacement
for the custom Bridge adapter and not a release package.
Its `LDGFHost.log` is located alongside that research DLL.
A stable baseline (ordinary game without the research plugin)
should be tested separately before attributing a crash or stall.
The first user-facing questions are whether genuine game camera
and stage messages exist and whether Present-bound depth interop
is available; this does not attempt motion or FSR3 dispatch.

## Evidence needed to progress toward FSR3

1. Genuine renderer-producer provenance, not only a message channel:
   prove the main world draw ended and HUD has not started, on the
   actual D3D9 command producer.
2. Exact camera, frame, device/generation, target extent, and a
   stable source identity observed at that boundary, plus depth
   association and a suitable depth-pixel convention.
3. Safe private Color and Depth GPU copies with independent
   full lifecycle/queue ownership and native return barriers; do
   not reuse a borrowed image after Reset or a failed fence.
4. Valid motion vectors and authoritative timing/cadence before
   any FidelityFX SDK Dispatch.

Until all gates pass, FSR3 remains disabled. No changes to LDB
production/main were made.

## First complete Host/DXVK diagnostic audit PASS

[CI #48541245315](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48541245315)
completed all relevant jobs. The field-facing analyzer successfully
processed an **actual Windows-built Host's log** from the pinned
DXVK/Wine/llvmpipe test environment, producing:

```text
devices_created=1
devices_destroyed=1
camera_events=6
phase_packets=17
phase_paired_presents=3
native_complete_rt_ds_observations=9
unqualified_present_rt_ds_observations=24
producer_state=bound_native_color_depth_seen_no_scene_authority
producer_authenticated=false
world_render_verified=false
pre_hud_verified=false
depth_pixels_verified=false
fsr3_dispatch_eligible=false
errors=[]
result=PASS
```

In this test the phase messages were deliberately synthetic even
though the Host and underlying DXVK image identities were real.
`PASS` means **the evidence report is internally consistent**,
not that the graphics inputs qualify for FSR3. The auditor's
`origin` option is a reporter-supplied label and does not turn
a synthetic test into a game renderer attestation.

The final outstanding task remains genuine L4D2 command producer
instrumentation; do not promote this diagnostic to a production
FSR3 path.

## Negative control: native depth with no phase producer

A new bounded fixture option `--audit-no-producer` exercises the
actual Windows Host and D3D9/DXVK depth attachment but **never**
sends Camera, Main, WorldDepth or BeforeHUD packets. The phase
and native surface auditors remain explicitly enabled in the
isolated Host, so their final Stop receipts should report zero
producer messages and zero claimed stage samples. The independently
verified 24/24 asynchronous Color lease path still runs.

The field classifier must report
`producer_state=no_camera_or_phase_messages` even if the
Present-bound D3D9 RT and depth/stencil surface are valid native
images. This is a stricter, more practically relevant negative
control than merely replacing one synthetic stage message with
a malformed payload. Any pipeline that interprets visible depth
alone as a pre-HUD world frame would fail this control.

The test adds no game hooks, renderer classifications, extra game
Presents, leaked implementation fields or official FSR3 dispatch.

## Real D3D9 Client command-attempt instrumentation now implemented

The independently pinned custom Bridge adapter has a **separate**
research branch:
[research/ldgf-d3d9-command-trace](https://github.com/yeyunyyds/L4D2_Dxvk_32to64_Bridge/tree/research/ldgf-d3d9-command-trace).
Its default-off x86 Client observer can be reversibly applied to
the exact pinned Bridge source checkout. The
[Bridge CI #48644993480](https://github.com/yeyunyyds/L4D2_Dxvk_32to64_Bridge/actions/runs/48644993480)
passed a genuine pinned upstream source apply/revert cycle,
Windows x86 observer compilation and log writing, and a portable
command-attempt order test. **No actual L4D2 game command
trace has yet been supplied.**

No production binaries, LDB `main` release, default D3D9 command
stream, or IPC message format were modified.

On the isolated, specially rebuilt x86 Client, setting
`LDGF_BRIDGE_D3D9_COMMAND_TRACE=1` **before game launch**
writes `LDBCommandTrace.log` next to that Client DLL (normally
`bin`). The file is overwritten for the next Client process
session to prevent mixing reused command/thread ordinals.
The observer records only up to 64 Present-attempt aggregates
**per producer thread**, not per-Draw disk writes. It records
Begin/EndScene, RT0/Depth binds, Draw/DrawIndexed and UP variants,
Clear, Present/PresentEx, and Reset/ResetEx ordinals.

Analyze this file separately from the Host:

```powershell
python scripts/audit_ldgf_bridge_command_trace.py "D:\Steam\steamapps\common\Left 4 Dead 2\bin\LDBCommandTrace.log" > d3d9-attempt-audit.json
```

The parser accepts legacy `schema=1` records but explicitly marks
scene-cycle evidence as **unknown**, not zero. With the separate
schema-2 Bridge observer it also verifies bounded completed-scene
cycles, last completed-scene Draw count, peak completed-scene Draw
count and EndScene ordinal against each Present interval. Multiple
scene cycles may help choose future live rendering experiments, but
they do **not** identify world, HUD or viewmodel passes.

The parser fail-closes on command-order regressions, inconsistent
binding/Draw counts, forged authority fields and multiple mixed
Present sessions. Its `PASS` means the **attempt ledger is
internally consistent**, not that any game frame, GPU completion or
pre-HUD world Color/Depth has been established.

A Client attempt sequence and the Host's D3D9 command/Present
UIDs are **separate domains**. The present observer does NOT
transmit or validate an IPC UID. Matching records by clock
time alone would be ungrounded. More work is required on
paired, verified Bridge command transport before the true
world-to-HUD boundary can be identified.

The old `integration/ldb/host-extension-adapter.lock.json`
continues to point to the prior verified adapter commit;
the new command-trace branch is a **separate experiment**,
not a silently updated dependency.

## Research-only published Present UID join (2026-12-10)

The separate Bridge command-trace research branch can now emit schema-3
`client_publish` rows at the **actual successfully published swapchain
Present message**, with the existing Client-side command UID. This
includes direct additional-swapchain publication, unlike the earlier
Device::Present attempt counter. The Host extension has a separately
compiled and runtime-enabled `LDGF_HOST_WIRE_PRESENT=1` receipt, capped
at 64 native primary Present callbacks per device generation. Both
observations are file-only and disabled by default.

Once a matching, nonproduction **single-device, pre-Reset session** has
been collected and exited normally, run:

```powershell
python scripts/audit_ldgf_wire_pair.py "D:\LDGF-Research\LDBCommandTrace.log" "D:\LDGF-Research\LDGFHost.log"
```

The strict audit requires identical ordered Client-published and
Host-dispatched UIDs, one producer thread/swapchain, complete Host
Before/AfterPresent receipts, successful backend HRESULTs, no truncated
or missing final receipt and no claimed GPU/world/HUD/FSR3 authority.
Even a PASS is **only agreement of two untrusted log sources**:
there is not yet a cryptographically authenticated same-session
handshake, engine render-phase producer or same-frame GPU Color+Depth
ownership. Mixed runs or production/experimental binaries are not
supported and must not be used as evidence.

The original `audit_ldgf_bridge_command_trace.py` remains usable
for legacy schema-1/2 attempt-only logs; those logs cannot join
the Host by UID.
