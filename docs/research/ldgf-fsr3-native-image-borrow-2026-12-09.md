# LDGF experimental Source-image borrow and restoration on Vulkan

## Motivation

The independent three-slot Vulkan image queue (validated in
`docs/research/ldgf-fsr3-async-gpu-ring-2026-12-09.md`) originally
uploaded a host buffer **directly to a private image** and read it
back. It proved a dual-fence private owner lifecycle but did not
exercise the missing native image-borrow sequence used by DXVK.

The opt-in Host's actual `Snapshot::once()` still calls
`ID3D9VkInteropDevice::TransitionTextureLayout`,
`FlushRenderingCommands`, `WaitForResource`,
`vkQueueSubmit`, `vkWaitForFences`, restores the two original
layouts, and waits for the restored sources. A naive deletion of the
waiting calls would be a safety regression: neither the D3D9 source
lifetime nor the DXVK/Vulkan queue ordering has been independently
attested.

## Concrete GPU next step

`tools/fsr_source_borrow_vulkan_smoke.cpp` is a new headless
Vulkan-validation fixture that exercises exactly the central
**same-queue image borrow/return logic** with a controlled synthetic
native-image owner:

1. One **single** image is treated as an emulated game render
   target with `COLOR_ATTACHMENT_OPTIMAL` as its resting layout.
   It is **not** an L4D2 or DXVK image.
2. A native-producer command uploads a new frame to that image,
   barriers it into `TRANSFER_SRC_OPTIMAL`, copies into its
   private `VkImage`, barriers the private image into
   `TRANSFER_SRC_OPTIMAL`, and restores the emulated native image
   to `COLOR_ATTACHMENT_OPTIMAL` **inside the same command buffer
   and on the same VkQueue**.
3. Three independently fenced private image slots are held
   simultaneously; the fourth reservation is refused until a
   consumer fence retires a slot.
4. Separate consumer command buffers read private images into
   mapped buffers. Producer and consumer fences are polled with
   `vkGetFenceStatus`, not waited on with
   `vkWaitForFences` or `vkQueueWaitIdle` during submission.
5. The test repeats **12 frames** (four reuse cycles), with new
   image contents each frame, and verifies byte-for-byte equality
   after consumer fence retirement. It includes Vulkan sync
   validation and tests the restored source-image layout on
   subsequent reuse. CI-only polling has a bounded deadline and
   exits without tearing down a potentially live Vulkan graph.

This validates the ordering and image-lifetime logic with actual
Vulkan GPU commands, rather than just C++ transitions.

## What it does NOT verify

The emulated source is created and controlled by this test. This
is **not evidence** that DXVK exposes the correct native
`VkImageLayout`, that `TransitionTextureLayout` and raw
`vkQueueSubmit` execute on the correct ordered queue, that
D3D9 surface objects remain retained across an asynchronous copy,
or that a live game-world/UI phase is captured.

The actual Host remains on the bounded **synchronous** pilot.
Before substituting any async native borrow, a real DXVK source
lease must pin the native image and the D3D9 COM owner, certify the
producer ordering and return layout, and prove that an engine
source cannot be reused before the transition is complete.
In addition, main-world/GUI/depth source semantics and previous
frame geometry motion remain unresolved. There is no FSR3 dispatch.

No official LDB or release branch is changed.

## Source-owner pinning and dual-retirement proof in the actual opt-in Host

The existing **synchronous** `Snapshot::once()` now retains strong
`AddRef` ownership of **both** the borrowed `IDirect3DSurface9`
and `ID3D9VkInteropTexture` for each native source. This ensures a
D3D9 caller's short-lived backbuffer/depth surface reference cannot
disappear while the copied raw `VkImage` is still involved in GPU
work. The owner is released only when it is genuinely safe. No
new asynchronous DXVK submission is enabled here.

Two **independent** proofs are required to destroy the owner:

1. The private Vulkan copy submission fence is retired, and
2. DXVK has confirmed that the original source image layout is
   restored (both color and depth `WaitForResource` checks passed,
   or just color for a color-only copy).

A copy fence alone is insufficient. The `fsr_source_return_gate.h`
contract tracks whether borrowing started before the first DXVK
transition and blocks reclamation until **both** return waits were
successful. An interrupted, ambiguous, or rejected return leaves
the whole object graph and native COM pins quarantined. Opportunistic
later `vkGetFenceStatus` can prove the private copy retired but cannot
manufacture the missing DXVK source-return acknowledgement.

`fsr_source_pin.h` deliberately has no destructor-driven
`Release`; the Snapshot object's safe retirement path explicitly
releases these refs. If the experimental Vulkan queue or DXVK return
is permanently unknown, retaining COM refs until device/process
retirement is preferable to a use-after-free or driver hang. Synthetic
C++17 tests exercise reference counts, ambiguous timeout retention,
both-return proofs, and GPU fence independence; Windows Host opt-in
variants are compiled in CI.

This protects the current pilot; it is **not a measured reduction in
the synchronous 250 ms wait ceiling**. DXVK native queue ordering,
actual main-world/UI source phases, a live rolling image owner and
FSR3 dispatch remain unverified.

## Checked CI evidence

- **Source image reuse and restore:** workflow
  [48497438303](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48497438303)
  passed its actual Vulkan shader/lifetime job. The test log states:
  `12 source-image borrows/restores; 3 private slots reused; 12 producer
  and 12 consumer fences retired; byte-equal readback; zero Vulkan
  validation errors`. The overall workflow was initially red for
  an unrelated resident Wine log-parser expectation.
- **Host binary with strict borrowed source-return gate:**
  [48498284404](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48498284404)
  successfully compiled default, receipt-only and opt-in GPU-pilot
  Host x64 configurations, with the Vulkan regression stages passing.
- **Strict updated source/fence safety policy:**
  [48498616971](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48498616971)
  passed; it requires both a pending-GPU check and an independently
  confirmed native source-layout return, not a weaker pending-only
  check.
- **Resident Wine/DXVK fixture parser:** the original error was
  non-JSON Vulkan informational messages mixed into stdout, followed
  by a brittle expectation for an old validation-loader string.
  The verifier now ignores *only* non-JSON informational lines,
  rejects malformed JSON event lines and VUIDs in either stream,
  and accepts actual Khronos validation shared-library loader
  evidence in stdout or stderr. Resident-control, legacy and direct
  fixtures passed in workflow
  [48498524381](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48498524381).
  This CI maintenance is not proof of native game FSR3 integration.

These scoped passes should not be conflated with **in-game native DXVK
async capture**, true world/UI source certification, actual game depth,
mesh GPU motion, or official FSR3 Dispatch. All remain unproven and
disabled by the experimental gates.
