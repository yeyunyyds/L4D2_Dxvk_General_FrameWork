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
