# LDGF FSR3 private Vulkan image lease — asynchronous ring proof

## Purpose and code

The previous opt-in Host `fsr_gpu_snapshot.h` and
`fsr_gpu_convert.h` each synchronously call
`vkWaitForFences(...,250000000ull)`; the original DXVK source
transitions and `WaitForResource` calls also synchronize against the
renderer. Their per-frame cost is incompatible with a low-overhead
released FG path. **This experiment does not silently remove those
waits**, because doing so without establishing source image ownership,
transition ordering and fence retirement risks DWM/driver hangs.

New code:
- `tools/host_extension/fsr_async_fences.h`: fixed three-slot,
  allocation-free, queue/device/generation-scoped owner state machine.
  Every slot tracks a unique monotonically increasing ticket and goes
  through `Reserved -> CopyPending -> CopyReady -> ConsumerPending ->
  ConsumerReady -> Free`.
- Only a signaled copy fence makes an image visible to a downstream
  Vulkan consumer. Once a consumer command is submitted, **only its
  own signaled fence** authorizes release and memory recycling.
- A slot cannot be reused on a slow GPU; the fourth frame is refused
  as **backpressure**, never as permission to overwrite an in-flight
  image. Incorrect frame order, UID rollback, device/queue/generation
  change, fence/device failure and early Reset poison the stream and
  quarantine every non-free slot.
- A model `Ticket` carries a unique serial to prevent stale references
  from retiring a newly allocated slot with the same slot index.
- `tools/fsr_async_ring_vulkan_smoke.cpp` executes **real Vulkan
  image transfers** into three distinct privately owned 128x96 RGBA8
  images (three source buffers, image copies and producer fences).
  After nonblocking `vkGetFenceStatus` polling it separately submits
  three image-to-buffer consumers with distinct fences. Per-pixel
  byte-for-byte equality is checked only after the relevant consumer
  fence retires. Vulkan synchronization validation is enabled.
  This does not touch DXVK/L4D2 or invoke FSR3.
- `tests/semantic_fsr_async_fence_cases.cpp` tests backpressure,
  producer and consumer fence independence, refusal to recycle pending
  images, clean Reset, unsafe Reset quarantine, stale tickets, gaps,
  generation changes, queue/device switches and error statuses.
- Targeted CI gates are routed to headless Vulkan and strict
  C++17 native tests. The GPU smoke uses **bounded polling in CI**;
  a timeout exits the test process without destructing possible
  in-flight images. This is not a proposed busy-wait loop for the game.

## Explicit unverified runtime obligations

The existing Host's two-frame synchronous snapshot pilot remains
unchanged. It is still safe-by-refusal and still too costly for
continuous gameplay sampling. The asynchronous ring's correctness on
private Vulkan resources **does not prove** the DXVK D3D9 source
transition, pre-UI color, main-world depth, same-frame native Present,
consumer command queue lease, or real-world motion coverage.

The next actual integration needs:
1. Native producer to expose a stable, independently verified render
   boundary and the currently held GPU source image lease;
2. Correct queue-order source transition / return, with retained
   external DXVK owners and no D3D9 thread wait;
3. Persistent three-slot image and command owners using this ring,
   with `vkGetFenceStatus` polling at later frames and all resources
   pinned until both producer and consumer fences signal;
4. Full world/UI, depth and model-motion semantic gates before any
   FSR3 command is recorded.

No changes to official LDB, released GF, game files, or FSR3 dispatch.

## Host failure cleanup follow-up

A separate conservative improvement modifies the **existing opt-in
Host-only** `Snapshot` and `Converter` objects. They still use the
original bounded **250 ms synchronous fence wait** during first
submission; no source image transition/copy ordering or FSR3 dispatch
was changed.

On a fence timeout, the Host no longer immediately nulls out the
whole dependent resource graph. It retains the owner pointers,
disables all further trial snapshots for this device generation and,
only on a live-device `AfterPresent` or `BeforeReset` callback,
queries each failed producer/consumer fence with
`vkGetFenceStatus`. If **every submitted fence has signaled**, it
can destroy the owner objects and their private images without another
blocking call. Otherwise the graph remains quarantined. DeviceDestroy
does not poll because the VkDevice may already be invalid; any
unretired allocation is deliberately leaked rather than use-after-free
or an unbounded D3D9 stall.

This is a failure-path ownership improvement, **not** an asynchronous
capture implementation. The independent real Vulkan three-slot fixture
is the necessary validation step before replacing the existing
per-frame WaitForResource / WaitForFences workflow with a real
rolling DXVK-aware image queue.

## CI empirical result

The first headless Vulkan run failed real synchronization validation
at `VUID-VkImageViewCreateInfo-image-04441`: the shared test `Image`
wrapper always creates an image view, but its transfer-only image
usage did not include any legal image-view usage flag. This was fixed
by adding `VK_IMAGE_USAGE_SAMPLED_BIT` in the standalone test only;
production Host image usage was unchanged.

The corrected run **48496448480** passed:
- strict three-slot async lifetime and failure contract;
- three real private RGBA8 Vulkan images, one copy producer command
  and independent readback consumer per image, with separately polled
  copy/consumer fences;
- byte-for-byte GPU-to-CPU pixel equality;
- zero Vulkan validation errors.
The feature-off Host build is unaffected. Experimental Host compile
and cleanup behavior are tracked separately from the isolated Vulkan
result; do not infer real-game asynchronous capture or SDK dispatch.
