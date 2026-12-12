# LDGF FSR3: continuous F7 async private GPU color + depth source ring

Branch: `research/ldgf-fsr3-f7-async-gpu`.
Research-only, 2026-12-12 UTC. No change to main, stable LDB,
DXVK distribution, DangoMusic or actual game Present.

## This branch's exact advancement

The previous branch `research/ldgf-fsr3-f7-continuous-source`
established a real x86 -> x64 metadata stream that matched source
observations with the Host's **primary successful Present** events.
It did not keep any continuous GPU resource alive.

This branch extends the already real-game-tested **Snapshot**'s DXVK
interop to a *second, nonblocking* entrypoint:

- `Snapshot::beginAsync` pins both current D3D9 RT0 color and depth
  COM/interop owners, validates the underlying native VkImage properties
  and copies them into separate, owned, single-sampled Vulkan images.
  The D3D9/DXVK source layouts are restored via the original interop;
  a second ordered native marker signals the return to those layouts.
- The Host does not call `vkWaitForFences` in its async capture
  callback. `Snapshot::pollAsync` verifies the CURRENT interop
  device/queue and then polls both the native copy Fence and DXVK
  source-return Fence. One Fence is **not** sufficient. Only after
  both finish are original COM source pins released and both private
  images exposed as source candidates.
- `fsr_f7_async_gpu_capture.h` manages **three persistent GPU output
  owners**. Ready output is NOT reused until its dependent previous/
  current source pair is examined and the older frame is explicitly
  retired. A free, fully completed slot resets and reuses the same
  VkImages, command pool/buffer, copy Fence and return Fence; it does
  not reallocate them every frame.
- A second portable `fsr_f7_gpu_pair_contract.h` verifies that
  adjacent ready candidates have exact source epoch/generation,
  monotonic Stage and Present identities, correct format and extent,
  the identical Vulkan device+queue, **four** unique private image
  handles, and both GPU and DXVK source-return completion receipts.
  Serial gaps, switched devices, format/extent changes or aliasing
  cause a refused pair/history reset, not a manufactured frame.
- An opt-in actual Host `LDGF_F7_ASYNC_GPU_PAIR` receipt measures
  pairs in the real Present stream. For now the older source is
  released after diagnostic qualification and the younger source is
  retained for the next pair. There is NO SDK consumer in this
  particular branch and the pair is NEVER display-authorized.

The actual x86 producer/Host continuous metadata settings remain
`LDGF_F7_CONTINUOUS=1` and `F7ContinuousWire=1`.
New **separate** research-only Host `hostplugin.ini` key:
`F7AsyncGpu=1`. All default to off; enabling new async GPU capture
disables the earlier three-snapshot F7 pilot for that Host build.
The original SDK Output/Quality/Alpha pilot remains unchanged on
its own research configuration. No new game install ZIP is published.

## GPU completion and dangerous cases

Each output slot transitions through
Free -> AwaitPresent -> CopyPending -> Ready -> Free, or
Quarantined on unknown state. Borrowed D3D sources are retained until
BOTH independent source-use and return markers have signaled.
A swapped native VkDevice/queue, missing Primary Present, Reset
during a pending GPU submission, or a failed/unknown source return
cannot cause early VkImage destruction or COM release.

All three old owners must be explicitly closed on a verified live
device. `BeforeReset` first attempts to reclaim only fully
completed and device-identity-matched owners; pending or unknown GPU
work stays quarantined. The object destructor intentionally does NOT
call Vulkan on a potentially destroyed device. On an ambiguous
failure it may leak a small number of allocations and original COM
owners until process retirement instead of risking use-after-free.

**Performance caveat:** this path avoids explicit GPU completion waits
and reuses allocations, but `FlushRenderingCommands`,
`LockSubmissionQueue`, fresh stage-bound COM queries and both
ordered DXVK/Vulkan queue submissions remain. Their CPU latency and
throughput on the user's Arc B580 have not been measured. This is not
yet a production 120-FPS stream.

## CI and precise proof boundaries

The added Vulkan software driver test executes **nine** true Vulkan
frames in **three** simultaneously submitted, dual-image slots.
It tests six safe slot reuses, nine separate copy submissions, nine
DXVK-return-style native markers, original GENERAL layout restoration,
distinct output image hashes, and zero Khronos synchronization
validation errors. It uses synthetic HDR16F color plus already
converted R32F depth; it DOES NOT execute the x86 D3D9/DXVK interop
path or assert a real HUD boundary.

The exact Windows CI builds the real Win32 F7 producer and the
x64 Host with asynchronous Vulkan entrypoint/callback code compiled.
The portable tests cover adjacent metadata, Present failure, source
loss and backing 3-slot capacity, and independent pair-admission
negative cases. A Windows compile and a native software Vulkan
fixture are not substitutes for the final combined in-game test.

CI workflow:
`.github/workflows/ldgf-f7-async-gpu.yml`.
All results must be checked on the *latest commit* before any package
is issued.

## Remaining technical blockers

1. Continuous **GPU conversion** to actual R32F depth + RG32F
   object/camera motion using a nonblocking, persistent converter.
   The legacy converter and previous two-frame official SDK pilot
   use blocking waits and are not joined to these new persistent
   copies yet.
2. Proven world/pre-HUD/final-color boundaries and true UI overlay
   from the actual game, rather than F7 metadata or opaque output
   alpha. Current dynamic-model motion is not certified.
3. The actual pinned Asteria Vulkan Layer must be loaded as the
   unique interpolation+replacement presenter. A real layer-issued
   Acquire, source SubmissionV2 and asynchronous release callback
   are still required. The previous Layer mock ABI/lease tests
   do not prove these are active in the game.
4. A single CI-gated field ZIP with combined continuous source,
   queue/retire, dynamic motion, HUD and actual native generated
   Present diagnostics. **No separate field test now.**

No generated frame is presented in this branch. The old proven F7
official SDK dispatch 2/2 and newer synthetic official multi-frame
SDK dispatch should not be conflated with active real-game FG.
