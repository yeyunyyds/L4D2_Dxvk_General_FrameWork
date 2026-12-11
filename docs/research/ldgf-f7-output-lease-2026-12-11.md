# F7 source-detached GPU output ownership window (research-only)

## Confirmed predecessor: real host log 2026-12-11 10:27:48

`LDGFHost(20261211-102748).log` achieved **24/24** ordered Stage->Primary
Present pairs, **3/3** fenced private HDR16F + D24S8 copies (3.021,
2.573 and 2.012 ms), **3/3** successful adjacent capture Presents,
**2/2** GPU depth+motion conversion passes and GPU pixel-readbacks,
**1,900/1,900** sampled non-clear D24/R32F depth agreements with zero
mismatch, 0 invalid motion samples, 556 and 960 nonzero motion samples,
and complete owner retirement. These are camera-rigid motion candidates,
**not** authoritative dynamic-entity motion vectors. CPU sparse
reprojection had 0 overlapping patch pixels on both pairs; this does
not negate the full-frame GPU shader sampling but does prevent sparse
independent validation of the GPU displacement direction in this run.

## Why another architecture change is necessary

The predecessor generated private full-size R32F depth + RG32F motion
but immediately deleted its Converter after the compute fence and tiny
readback. No future consumer could safely use those image handles.
Blindly retaining the Converter was **also invalid**: it kept source
VkImageViews of input snapshots even though the snapshots were destroyed
on subsequent frames. That would create a stale source-image ownership
relationship despite already completed compute commands.

## New implementation

This isolated branch modifies only the research Host and analyzer:

- `Converter::detachCompletedSceneSources()` may destroy its two borrowed
  Vulkan source-image views **only after** the converter, image sampling
  and corresponding fences complete. Converted private images remain
  allocated and independently owned.
- Two bounded `f7PinnedOutput[2]` Converter owners retain depth and motion
  images from consecutive 1->2 and 2->3 pairs. No pointer crosses IPC,
  no input lease is granted, and no SDK or Present path is overridden.
- The original private source snapshots can then be retired without
  breaking converter source-view lifetime. After capture #3, both
  converted outputs remain pinned across exactly two additional
  successful ordered Stage->Primary Presents with source serials #4 and #5.
- Each later Present checks the exact source serial, generation,
  device, queue, extent, source-view detachment and GPU fence state.
  After the fifth Present both converted owners are retired.
- Reset, Destroy, failed copy, incomplete fence, and invalid source
  identity fail closed; an unfinished GPU submission is detached and
  quarantined rather than freed through a potentially dead VkDevice.
- New receipt sequence: `LDGF_F7_OUTPUT_PIN seq=2,3`, then
  `LDGF_F7_OUTPUT_WINDOW_READY`, `LDGF_F7_OUTPUT_WINDOW serial=4,5`,
  finally `LDGF_F7_OUTPUT_RETIRE owners_before=2 owners_after=0`.
  An incomplete log is never accepted as a successful lifetime test.

## One real test / multiple nodes

One normal offline map entry with camera movement, without any F7
keypress, suffices. Packaged analyzer combines the previous eleven
critical gates with four **new** output-owner, later-Present,
source-detachment and post-window retirement gates.

The CI build is only a compiler/CPU-regression check. The new owner
window still requires real Vulkan field evidence before it can be
considered validated. This **does not** yet implement SDK handoff,
UI/HUD separation, authentic world-only depth, true object motion,
latency-optimized asynchronous dispatch, or generated Present.

The output ownership pilot deliberately does NOT permit external
consumers: a genuine SDK lease needs explicit consumer completion,
not a guessed two-Present interval. The purpose is to prove two
persistent native GPU images can safely outlive their source snapshots.
