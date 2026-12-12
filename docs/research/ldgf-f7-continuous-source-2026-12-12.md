# LDGF FSR3: continuous source-to-Host Present metadata stream
Research branch: `research/ldgf-fsr3-f7-continuous-source`.
Date: 2026-12-12 UTC. No main, stable LDB, DXVK or DangoMusic changes.

## Why this is a separate branch

The previous F7 test captured only 24 source stage witnesses and three
synchronous GPU snapshots, retaining two converted outputs for exactly
two official SDK Dispatches. Expanding that experiment blindly to
per-frame GPU work risks stalls, missing image retirement and
incorrect native Present attribution. A real-time GPU capture stream
requires continuous stage-to-Host pairing before queue owners can be
attached. This change implements that pairing WITHOUT increasing the
legacy GPU attempt count.

## Actual implemented x86 F7 producer

`tools/f7_stage/f7_stage.cpp` retains exact existing pinned
compatibility checks, same hook and same typed Bridge channel.
The default is **24 legacy source observations**. Explicit process
environment opt-in `LDGF_F7_CONTINUOUS=1` increases the
producer's bounded source-only observation limit to **16,384**.
It still records at most 24 fixed-function camera candidates; after
that only the 36-byte F7 source metadata packet is emitted. No GPU
copy, FFX dispatch, HUD or swapchain mutation occurs on x86.
The compact by-value wire message remains unchanged and transports
no game pointers, COM objects or GPU images.

The shared `F7ContinuousCap` constant lives in
`integration/host_extension/f7_stage_witness.h`, ensuring the x86
producer and x64 Host independently use the same maximum.

## Actual implemented x64 Host

`tools/host_extension/fsr_f7_continuous_source.h` is a portable,
three-slot bounded ledger. It accepts monotonic source observations
and records the exact Host Stage UID, generation and thread/extent
identities. Its native Host integration in `host.cpp`:

1. Opts in only via `hostplugin.ini` **F7ContinuousWire=1** AND
   the existing F7 stage pilot. If disabled, all original behavior
   remains unchanged. Producer and Host opt-ins must both be enabled
   for live continuous wire observation.
2. Observes received F7 Stage messages, rejects duplicates and
   reversed source serials, and retains the FIRST candidate when
   multiple claimed stages precede the next primary Present.
3. On authoritative **primary** BeforePresent and AfterPresent,
   matches the Host's own UID and successful D3D9 result; a bad or
   interrupted Present never advances interpolation history.
4. Computes the monotonic **Host Present interval**, not an invented
   x86 source timer or a manufactured fixed 16.666-ms GPU interval.
   A serial discontinuity or interval outside 1-250 ms forces
   history reset. Source epoch/thread/extent changes also reset.
5. Places matched metadata in one of three CPU-only slots; acquiring
   and retiring a metadata slot requires a matching generation/serial.
   Exhausted slots fail closed and warm up history again after
   capacity returns. The current Host immediately releases each
   metadata slot after logging; no GPU image is considered acquired.
6. Bounds logs to the first eight source serials, periodic snapshots
   and history-reset events, plus aggregate counters on teardown.
   Device Reset disarms old history before source reuse; newly created
   frames cannot inherit stale serial or Present identity.

The historical F7 stage-identity gate remains capped at 24 and the
historical converter at **three GPU copies**. The continuous metadata
ledger is a separate API and NEVER calls the old GPU capture/snapshot
or generated Present path. Its outputs explicitly state
`gpu_lease=0 world_verified=0 prehud_verified=0
dynamic_motion_verified=0 native_acquire=0 generated_present=0`.

## Offline proof

The exact x86 producer DLL and x64 Host extension DLL both compiled
from this research branch on the pinned Windows toolchains. The
Host's module-entry test was run with F7ContinuousWire explicitly
enabled; the legacy GPU compilation and native callback ABI also
built successfully.

C++17 ledger tests cover adjacent accepted source+Present pairs,
real Present interval capture, warmup after skipped serial,
failed/unpaired Present, concurrent duplicate stage messages,
serial replay, source epoch change, 3-slot backpressure, generation
reset, stale/unauthorized retire and the permanent stopped state.

**CI PASS:**
https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48955070899

The uploaded binaries in the CI artifact are **build proof, not a
game installation ZIP**. Real-game continuous producer correctness and
safe native rendering are NOT established by that compilation.

## Next most useful work and one-game-test policy

A. **Continuous GPU producer (not yet done).** Replace the legacy
three-copy blocking F7 snapshots with an opt-in callback-local GPU
source ring that has independent image owners, queue locks, actual
fence/timeline completion, a measured source frame time and
backpressure/reset. Do not change game rendering or enable generated
Present based solely on the F7 wire metadata.

B. **Verified semantic source stages (not yet done).** Authenticate
world-to-HUD boundary, final display correct color and true UI
overlay. F7 post-scene HDR16F color, current camera reprojection
and alpha normalization are insufficient proofs of final user-visible
HUD-composed frames. Opaque/rigid dynamic model motion remains
uncertified.

C. **Actual Vulkan Layer runtime (not yet done).** Load the pinned
Asteria Layer as the ONE active FFX display backend, obtain a genuine
Acquire ticket, pass valid R32F+RG32F separately copied
SHADER_READ_ONLY GPU image leases and an authenticated frame
identity, hold them through real retain/release callbacks,
and allow generated Present only after all SourceProof gates pass.

D. **One consolidated game test.** First finish (A)-(C) as far as
possible with CI and synthetic Vulkan tests. Only then issue one
opt-in research experiment with unified source/queue/semantic/HUD,
Asteria Query/Submit/retire and performance logs. Do not ask for
separate alpha, GPU layout, source pairing or SDK smoke tests again.

**Important:** even a perfectly continuous metadata stream is not
proof of per-frame source image ownership, authentic pre-HUD stage
or a drop-in generated Present.
