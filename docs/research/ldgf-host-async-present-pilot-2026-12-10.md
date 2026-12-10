# LDGF Host native-DXVK asynchronous Present-color pilot (2026-12-10)

**Research branch only. This is not a release build, FSR3 source lease, or
confirmed L4D2 main-world/overlay capture. No SDK dispatch or Present
override is performed.**

## Motivation and prior evidence

The standalone DXVK 2.6.1 D3D9 test proved a 24-frame rolling private
image copy with three slots, 23 captured frames, one intentionally dropped
under backpressure, and valid Vulkan synchronization in Wine/Mesa llvmpipe:
[CI 48504387695](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48504387695).
That test is *not* sufficient evidence to replace a real Host capture.

The previously opt-in Host GPU snapshot remains a **two-frame, synchronous**
color+depth experiment. It waits for the copy and D3D9 return on each capture,
does not issue SDK Dispatch, and is not modified by this branch.

## New independently gated Host path

The separate compile flag is `LDGF_HOST_FSR_ASYNC_PRESENT=ON`, which requires
`LDGF_HOST_FSR_SOURCE_RECEIPT=ON`; CMake rejects simultaneous
`LDGF_HOST_FSR_GPU_SNAPSHOT=ON`. A compatible **experimental** Host DLL is
inert unless the exact process environment variable
`LDGF_HOST_FSR_ASYNC_PRESENT=1` is present at Host startup. Do not enable on a
normal gameplay installation without separate native-device testing.

The new `tools/host_extension/fsr_async_present.h` is a bound,
three-slot private **color-only** Vulkan owner:

1. `BeforePresent` observes only the primary D3D9 swapchain; a single
   monotonically increasing Host Present ordinal is mapped into a generation
   scoped `ldgf_fsr_async::Ring` ticket.
2. Native texture identity, transfer support, single sampling, creation
   properties, dimensions and formats are validated. The actual COM surface
   and interop texture are retained independently from callback-local refs.
3. The DXVK transition and `FlushRenderingCommands` precede an external
   image-to-image copy on its **locked same graphics queue**. The original
   DXVK layout is requested immediately afterward, before checking native
   submission status, and a separate empty queue marker with its own fence
   follows the return request.
4. Neither the pre-copy `WaitForResource(surface,0)` nor a post-copy
   `vkWaitForFences` runs in this new path. Subsequent live-device callbacks
   poll `vkGetFenceStatus` for both fences and use the original D3D9 surface
   with `WaitForResource(D3DLOCK_DONOTWAIT)`. Source refs and GPU private
   slots are released only once **both** proofs hold.
5. A capacity overflow records an explicit dropped capture, not a fake SDK
   frame or slot overwrite. Individual command buffers and fences are reset
   only after that specific source return retires.
6. Sampling is capped at **24 actual Present observations** per device
   generation. An uncertain submit/return poisons the experiment and stops
   further source capture.
7. `BeforeReset` may poll while the native device is known live. If every
   owner has retired, it safely destroys private GPU memory; otherwise the
   entire owner graph is detached/quarantined without freeing any uncertain
   Vulkan or COM resource. `DeviceDestroy` never polls an invalid native
   device. The experiment does not automatically restart after Reset.

Logs include `LDGF_ASYNC_COLOR` (attempt/retirement/drop), a bounded
`LDGF_ASYNC_COLOR_SUMMARY` when all 24 observations retire, and
`LDGF_ASYNC_COLOR_STOP` with `quarantine=1` if teardown is uncertain.
After all 24 observations have retired, the Host releases the private GPU
owner during a live `AfterPresent` callback, without waiting for teardown.

For a single uninterrupted instrumented game session, analyze its log:

```powershell
python scripts/analyze_ldgf_async_color.py "HostPlugins/LDGFHost.log"
```

The analyzer requires 24 consecutive Present observations, at least six
captured images, consistent capture/drop/retire accounting, all three
slots occupied on every dropped capture, fully retired source owners,
no unsafe Reset quarantine and no unsupported world/depth/FSR3 proof.
An analyzer `PASS` establishes **only** Host-side lifetime accounting,
not valid main-world or motion-vector capture.

## Strict limitations

- The backbuffer is **Present-time color**, not independently proven pre-HUD
  world color. `source_preui_verified=0`, `depth_verified=0`, and
  `sdk_dispatch=0` are deliberate.
- No matching depth, motion vectors, UI isolation, model pose, semantic
  world boundary, SDK resource dispatch, or generated frame presentation.
- `FlushRenderingCommands` still synchronizes the DXVK command stream;
  removing two GPU fence waits does **not** prove a zero-cost CPU pipeline.
- Real L4D2 compatibility, AMD/NVIDIA devices, DWM behavior, multiple
  swapchains and Reset are still untested; this code is gated *off by default*.
- Under uncertain device teardown the pilot intentionally leaks at most its
  bounded current session's GPU/COM allocation rather than risk freeing
  in-flight memory. This is not suitable as a production cleanup policy.
- The 24-frame Host result requires actual in-game logs and source/return
  evidence before it may be described as working in L4D2.

## Acceptance sequence

1. Windows CI builds default, receipt, synchronous snapshot and separate
   async-present variants, then loads the latter with the runtime flag off.
2. Review the exact Host DLL opt-in code and state reset/ref lifetime handling.
3. Execute one local instrumented, disposable game session with the flag on,
   check uninterrupted Presents, 24 accounted observations, every copied
   frame retired, zero outstanding images and no Reset quarantine.
4. Only after verified real-game color ownership, extend to a separate
   **depth** native-resource lease and same-frame pair identity. Never infer
   main-world/UI proof from a backbuffer alone.
5. Only after independently verified Color+Depth+Motion, temporal continuity,
   stable source layouts, queue ownership and SDK lease completion can official
   FSR3 Dispatch even be considered.

The normal GF and LDB packages remain untouched.
