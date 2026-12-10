# LDGF: real DXVK native-source return pilot (isolated D3D9 app)

**Research branch only; no L4D2 injection or FSR3 dispatch.**

## Why a new test was necessary

The existing `fsr_source_borrow_vulkan_smoke.cpp` proved correct
native-image borrow/return for a Vulkan-owned emulated render target,
but not a target created and scheduled by DXVK's D3D9 renderer.
Therefore it did not prove queue ownership across DXVK's internal CS
thread and external Vulkan commands.

The pinned upstream DXVK **2.6.1** interop source explicitly explains:

- `TransitionTextureLayout()` queues `ctx->transformImage` on the
  DXVK command stream. The interface says synchronization is left to
  the caller.
- `FlushRenderingCommands()` executes both `Flush()` and
  `SynchronizeCsThread(SynchronizeAll)`: synchronization of the
  command-stream thread is **not** the same as waiting for a GPU fence.
- `LockSubmissionQueue()` / `ReleaseSubmissionQueue()` lock the
  Vulkan queue for the *short duration of an external vkQueueSubmit*.
  D3D9 methods must not be called with this lock held.
- `WaitForResource(...,D3DLOCK_DONOTWAIT)` may return false with an
  implicit weak flush, but its result **cannot replace an external
  Vulkan copy fence**.

Relevant pinned interfaces:
[DXVK D3D9 interface](https://github.com/doitsujin/dxvk/blob/2b1a284f8453baa2bd193709b67e5183074c74ba/src/d3d9/d3d9_interfaces.h)
and
[DXVK interop implementation](https://github.com/doitsujin/dxvk/blob/2b1a284f8453baa2bd193709b67e5183074c74ba/src/d3d9/d3d9_interop.cpp).

## New test program

`tools/dxvk_async_borrow_probe.cpp` uses the exact DXVK backend
selected by path and renders **six distinct D3D9 frames** to an
actual DXVK-created backbuffer. It separately owns three private
Vulkan RGBA8 images, three readback buffers and two GPU fences per
slot.

Each source frame:

1. Queries the real backbuffer's `ID3D9VkInteropTexture`,
   `VkImage`, immutable image creation properties and expected
   original layout. Its source COM objects are pinned in the slot.
2. Requests `original -> TRANSFER_SRC` via DXVK and calls
   `FlushRenderingCommands`. **This first experiment deliberately
   retains the original synchronous pre-copy
   `WaitForResource(surface,0)`.**
3. Submits Vulkan image-to-image and image-to-buffer copies on the
   locked graphics queue, immediately releasing the submission lock.
   It does **not** call `vkWaitForFences` after this submission.
4. Immediately requests `TRANSFER_SRC -> original` through DXVK
   and flushes the DXVK CS thread; then enqueues a *separate empty
   Vulkan marker submit with its own fence* on the same queue.
5. Presents the D3D9 frame with neither Vulkan fence waited on.
   Only after the batch of three frames does the test poll the two
   fences with `vkGetFenceStatus` plus DXVK
   `WaitForResource(D3DLOCK_DONOTWAIT)`.
6. Compares distinctive source-color readback bytes. Every slot's
   COM references, private GPU memory and command buffer remain
   retained until copy completion **and** source-return evidence
   are received. The three slots are reused for a second batch;
   frame continuity is strictly enforced.

If the GPU/return cannot retire within the **CI-only bounded poll
deadline**, the test process exits without destroying uncertain
GPU owners. FSR3 remains disabled, and there is no claim of true
main-world/UI source provenance.

## CI

The pinned DXVK binary (`v2.6.1`, SHA-256 verified) runs under Wine
and Mesa llvmpipe with the Vulkan validation layer explicitly
enabled. `scripts/verify_dxvk_async_borrow.py` requires exactly one
completion receipt, six copies, three slots, confirmation of the
pre-copy wait being retained and the post-copy wait being absent,
native DXVK source, restored layout, and no FSR3 Dispatch. It rejects
VUID messages in either stdout or stderr.

No public release artifact is produced. This is an isolated CI
executable, not a new LDB/LDGF runtime plugin.

## Known limits and next decisions

A passing run proves the *scoped* source-copy/return protocol for
pinned DXVK + Wine llvmpipe. It does **not** establish correctness
for all DXVK versions, AMD/NVIDIA hardware, swapchain modes, D3D9
Reset, independent queue families, DWM, L4D2 main-world phase, UI,
or depth ownership. An empty return marker can demonstrate queue
ordering only under the explicitly verified DXVK submission contract.
Do not silently replace the proven Host synchronous snapshot yet.

After this succeeds, test a second experimental variant that removes
only the pre-copy `WaitForResource` and verifies queue ordering with
actual DXVK render submissions. Gate it as a *separate test mode*,
not a production optimization.

## CI verification: actual DXVK 2.6.1 async source succeeded

GitHub Actions
[48500495960](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48500495960)
has **completed successfully** across all selected CI jobs. The
`resident-integration` log shows the new standalone program completed
with the exact acceptance summary:

```json
{"captures":6,"fsr3_dispatch":false,"game":"unrun",
 "result":"DXVK source async pilot verified","slots":3}
```

The same run passed the original legacy, control and direct D3D9/DXVK
fixture modes, the host-extension x64 build, shaders, Observer, engine
evidence and Windows motion replay checks. The acceptance verifier
checked **Vulkan validation activation** and refused any `VUID-` or
`Validation Error` markers in either captured stream.

The first real-execution attempt failed before GPU capture because
the standalone probe assumed `vulkan-1.dll` was already loaded;
Wine/DXVK did not preload a Windows module under that name. We
corrected the program to explicitly use `LoadLibraryW`, matching
the established synchronous capture diagnostic. The next run passed.

A final safety correction moved exception handling **inside** the
lifetime of the `Session` resource owner. If a native submit/return
fails, the test now exits the process before C++ stack unwinding can
destroy `Slot::Com` references still owned by an uncertain GPU
submission. That correction is separately CI-validated.

### Interpretation

The post-copy Vulkan Fence wait has been removed **for the six-frame
independent D3D9/DXVK test**, and copy/return GPU completion is
verified later by `vkGetFenceStatus`, a separate return-queue marker
Fence, and DXVK `WaitForResource(D3DLOCK_DONOTWAIT)`. The **pre-copy**
`WaitForResource(surface,0)` is still blocking. This is a valid
partial asynchronous milestone, **not yet a continuously nonblocking
render pipeline**.

The DXVK source is a real D3D9 backbuffer and the test has exercised
its render, native Vulkan copy, return, and Present. Nevertheless
this synthetic D3D9 fixture does not provide L4D2 main-world/GUI
phase identity, real depth, pose-driven motion, or FSR3 output.
There is no evidence that the same protocol is safe on every driver
or when multiple game devices and wrappers interact.

## Follow-up: explicit pre-copy wait removal (2026-12-10)

The independent D3D9/DXVK program now has two separate test modes:
the original control with `WaitForResource(surface,0)` before the
Vulkan copy, and `--no-precopy-wait`, which relies on the verified
same-graphics-queue submission ordering after DXVK
`TransitionTextureLayout` + `FlushRenderingCommands`.
Both still use separate native-copy and DXVK-return marker fences,
pinned COM owners, and nonblocking status polling.

[GitHub Actions 48503059659](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48503059659)
completed successfully. Its `resident-integration` job ran and
verified **six distinct DXVK backbuffer frames in each mode** and
Vulkan validation, including the new no-pre-copy-wait mode.

This is *not* proof of zero CPU/GPU synchronization cost:
`FlushRenderingCommands` still synchronizes the DXVK CS thread.
It also does not prove engine scene source boundary correctness or
all driver/hardware configurations.

## Follow-up: rolling source ownership experiment (2026-12-10)

New optional `--no-precopy-wait --rolling` mode, isolated to the
standalone DXVK executable:

- Operates for 24 actual D3D9 Presents, not two batches of three.
- Checks both copy and DXVK return marker fences without waiting at
  the start of later Present frames.
- Reuses **only an independently retired slot's** two Vulkan fences,
  command buffer, and private destination image. Other slots can
  remain in flight; the command pool is configured for per-command
  reset.
- Reserves in strict observed-frame order, but records a missed source
  frame at **full capacity** without granting a fake capture or
  corrupting a future frame's ordering. This intentionally forces at
  least one dropped capture by holding the first three slots through
  frame four.
- Verifies every captured frame's distinctive readback color and
  asserts `captured + dropped == 24`.
- Keeps the bounded blocking drain only at standalone test **exit**;
  there is still no per-Present blocking wait in the rolling mode.
  Any uncertain GPU owner triggers fail-closed process termination.

FSR3 dispatch remains forbidden. This does not run inside the game
and does not certify main-world/UI scene boundaries, depth, native
motion vectors, GPU/driver diversity, reset, or presentation pacing.
Source drops must invalidate any would-be FSR3 temporal history;
a skipped Present is not an eligible SDK frame.

This experiment must pass CI before any Host migration is considered.

### Rolling CI result and corrected fixture pacing

The first rolling run [48503970712](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48503970712)
failed the final **captured-frame minimum** in the software-renderer
fixture (not a compilation error or a reported Vulkan VUID).
The initial tight CPU loop produced 24 Presents without allowing the
software GPU worker sufficient execution time for rolling reuse.

The revised standalone fixture uses 8 ms Present pacing (roughly
120 FPS) and reports exact capture/retirement/drop counters on failure.
The pacing is independent of GPU fence completion and is **not part
of the shipped/experimental Host**.

[CI 48504387695](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48504387695)
`resident-integration` passed all three modes:
- synchronized pre-copy control: **6/6** copies;
- no-pre-copy-wait nonrolling control: **6/6** copies;
- asynchronous rolling no-precopy test: **23 captured, 1 dropped,
  24 Presents**, three image slots, distinct source color verified,
  copy and return fences retired, Vulkan validation accepted.

This supports **slot recycling and backpressure under the exact CI
configuration**. It does not establish DXVK-internal `FlushRenderingCommands`
is CPU-nonblocking, nor certify depth, authoritative game phases,
hardware driver behavior, Reset, or actual SDK consumer safety.

Before enabling a continuous Host pilot, carry over its pinned native
source lifetime, separate DXVK return fence, device-generation-aware
quarantine on Reset, missing-frame Stream admission, and independent
source/depth provenance. SDK Dispatch stays disabled until all required
semantic and lifetime bits are independently verified.
