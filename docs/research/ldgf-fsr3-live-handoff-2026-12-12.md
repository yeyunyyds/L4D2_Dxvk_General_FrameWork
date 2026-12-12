# LDGF FSR3: verified one-run integrated quality, then live streaming/presenter ownership

Date: 2026-12-12 UTC. Independent branch:
`research/ldgf-fsr3-live-handoff`, built on the successful
`research/ldgf-fsr3-integrated-gates` research pilot. No stable
LDB, DXVK, DangoMusic, or main branch files replaced.

## Real-game proof: LDGFHost(20261212-055132).log

The last **single integrated game run** had the official SDK consume real
F7 GPU inputs and verified all new offscreen stages:

- F7 stage→primary Present order: 24/24; private source snapshots: 3/3.
- R32F depth/RG32F camera-motion + clamped RGBA8 scene outputs: two owners,
  independent native GPU consumers serials 4 and 5, both accepted and
  color hashes stable across Present.
- Official SDK `stage=ready-for-dispatch create_status=0`,
  Intel Arc B580, both camera candidates compatible, two official
  SDK OF+FI dispatches/two GPU fences.
- Native generated RGBA8 private output: 1600/1600 sparse RGB non-black,
  24/24 nonidentical tile hashes. Original SDK output alpha:
  1591 zero, 9 opaque.
- **Full-resolution private compute compositor**: 1,600 of 1,600
  sampled RGB bytes/pixels equal original generated RGB; every sampled
  Alpha = 255. Does not verify native HUD composition.
- Genuine same-position 1,600 pixel comparisons across all three
  images: 685 changed source RGB pixels; 8-bit RGB absolute sums:
  generated/previous=37,788; generated/current=28,402;
  previous/current=39,408. Per-channel normalized mean distance:
  7.8725 / 5.9171 / 8.21. These are *not* middle-frame quality truth.
- `sdk_frame2_host_wait_us=1924`,
  `sdk_frame3_host_wait_us=3018`,
  `gpu_readback_host_wait_us=13485`,
  `sdk_and_readback_host_wall_us=18428`. These are synchronous Host
  elapsed measurements, **not SDK GPU timestamp or 60 fps performance**.
- `LDGF_FSR_INTEGRATED_GATE generated_pixels=1
  missing_mask=00000fdf required_mask=00000fff
  display_authorized=0 display_attempted=0`. Only generated-pixel
  evidence exists; the other eleven semantic/display authorization bits
  are appropriately missing. All 12 standalone gate regression tests pass.
- Output owner retirement `2->0`, no SDK refusal or quarantines.

The log continues after this pass and ends while still running. It does
NOT establish safe process-exit/Destroy lifetime.

## Actual architectural blocker

The current F7 research path **collects only three native source
snapshots**, then processes two input frames *later* in a Present-5
diagnostic window, with a fixed synthetic 16.6667-ms frame delta;
`LDGFFsrTrial64.dll` directly dispatches only twice, reuses one SDK
private output and destroys it when the Host probe retires.
Even though it runs genuine FSR3 compute, this is *not* a frame-accurate
realtime generator and must not be patched into a game swapchain.

A usable realtime path needs:
1. Continuous engine-frame-accurate color/depth/motion capture,
   presenter-consistent swapchain generation and frame timing.
2. Owned triple-buffered GPU outputs with separate producer GPU fences
   and presenter completion timeline. Do not reuse an output still being
   interpolated or displayed.
3. Verified native Acquire ticket (swapchain generation, image index,
   acquire sequence), queue/ownership transfer, Reset/resize behavior
   and release callback from the actual presenter.
4. Correct final display color and world/HUD/viewmodel boundaries,
   dynamic motion/occlusion input, and explicit user choice for FG.
5. Zero extra CPU-stalling readbacks in the hot path. Sparse sampling and
   wall timers remain **opt-in research**, not always-on FG operation.

The repository already has earlier MIT-pinned experimental Asteria x64
Vulkan Layer, `integration/fg/asteria-x64.patch`,
`integration/fg/async-hud-x64.patch` and frame input/ticket APIs. The
historical design document `docs/research/fsr-host-integration.md`
describes a previous provider-based generated-Present experiment; that
documentation is **not** proof that the present F7 research build is
compatible or currently displays frames. A safer route is to *reuse
and reconcile* this presenter architecture with the newly verified F7
SDK data chain, rather than inventing a second game Present callback.

## Concrete code advanced this branch

`fsr_live_handoff.h` introduces a strict three-slot SOURCE→GPU→native
presenter ownership model. Each frame carries source serial,
generation, GPU device identity and exact input owner tokens. Serial
gaps force history warmup, duplicates/reversed frames fail, and GPU
resource readiness cannot be inferred from a host timestamp. Each
published output has its own producer GPU completion value. A native
presenter must provide a nonzero, generation-correct Acquire ticket
and **independent** presenter retirement value. The two timelines are
never compared against each other.

Handoff requires all twelve existing `ldgf_fsr_gate` conditions
instead of treating generated pixels as world/HUD/native Present proof.
A Reset or resize while any GPU/presenter work is outstanding
quarantines rather than destroys/recycles those resources. One
CI suite tests full ring, late fences, stale tickets, serial gaps,
missing UI protection, generation change, and reset quarantine.

These are CPU ownership contracts, **not an implemented GPU swapchain
replacement**. The next engineering integration is SDK streaming with
per-output VkImage owners, then actual Asteria acquire/release hooks.
No new game test is needed for this standalone contract; CI verifies it
offline. Only after the adapter exists should a new ONE-ZIP combined
field test be issued.
