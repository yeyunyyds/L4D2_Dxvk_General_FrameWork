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

## Genuine Windows Host/DXVK runtime integration (Dec 10)

The isolated test now loads the **Windows MSVC-built experimental Host DLL**
under Wine + pinned DXVK 2.6.1, sends real D3D9 Create/Clear/BeforePresent/
Present/AfterPresent/Destroy callbacks and uses Vulkan validation.
The synthetic test submits 24 native-source captures followed by additional
Presents to allow nonblocking resource retirement. This does **not** run the
game and does not attest any main-world/UI render phase.

[CI 48510787014](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48510787014)
completed 24 native copies with **23 retired and one outstanding at Destroy**.
The Host quarantined the final slot, correctly refusing a premature free.
This is an important integration finding, not successful 24-frame admission.

### Why a valid native source can still report busy

Pinned DXVK D3D9 `WaitForResource(...,D3DLOCK_DONOTWAIT)` tests whether
DXVK's internal resource is *currently in use*; it is not a receipt that
only our external Vulkan copy remains outstanding. A continuously reused
backbuffer may have later rendering operations pending even after our
original layout has already been restored.

The same pinned DXVK source shows that `lockSubmission()` first calls
`m_submissionQueue.synchronize()` and then locks the device queue.
Combined with `TransitionTextureLayout` -> `FlushRenderingCommands`,
this gives the external empty return-marker submit explicit queue-order
semantics. It is **not** interchangeable with the producer-copy fence:
the return marker is a separate queue submit after DXVK has flushed the
layout restore and synchronized its internal submission queue.

### Experimental alternative: marker-return retirement

The conservative Host source-retirement rule remains the default and still
requires nonblocking DXVK `WaitForResource` success. A second, explicitly
isolated build enables `LDGF_HOST_FSR_ASYNC_MARKER_RETIRE=ON`; that build is
**also inert** unless the exact process environment variable
`LDGF_HOST_FSR_ASYNC_MARKER_RETIRE=1` is set alongside
`LDGF_HOST_FSR_ASYNC_PRESENT=1`.

With both flags enabled, the owner still waits nonblockingly for **both**
private copy and independent DXVK-return marker fences; it may then release
its own COM pin even if the resource is busy with *later DXVK rendering*.
It logs `marker_retire=1` and `retired_while_dxvk_busy` to make this
assumption visible. This experiment is pinned to the inspected DXVK 2.6.1
implementation: another DXVK version, queue family, wrapper, driver or
invalidated native device is **not** automatically authorized.

A separate `HostPluginsMarker` research DLL is built only in CI, alongside
the unchanged conservative `HostPlugins` experiment; neither is a release
artifact. The synthetic actual-Host DXVK job tests the marker-retire variant
with its own strict 24-frame accounting and Vulkan validation. **Do not
interpret these tests as real-game or SDK input semantic certification.**

## Validation: actual Windows Host, DXVK return marker policy

[CI 48512495418](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48512495418)
successfully executed the independent `host-dxvk-async-runtime` job,
using the **actual Windows-built marker-retirement experimental Host DLL**
with pinned DXVK 2.6.1, Wine, Mesa llvmpipe and Vulkan validation.

The strict runtime verifier reported:

```json
{
  "result": "real Windows Host async source owner verified on DXVK fixture",
  "captured": 24,
  "skipped": 0,
  "presents": 36,
  "marker_retire": true,
  "retired_while_dxvk_busy": 11,
  "authoritative_world_source": false,
  "fsr3_dispatch": false,
  "game": "unrun"
}
```

All **24/24** source copies were fully retired. Eleven external
source-owner releases occurred while DXVK `WaitForResource(DONOTWAIT)`
still regarded the source as being used. The test program did not hang,
the Host completed its strict resource-lifetime accounting, the
Vulkan validation layer was positively detected and the verifier
rejected any VUID/Validation Error.

This directly addresses the previous **23 retired / one quarantined**
conservative Host trial in the same synthetic D3D9/DXVK environment.
A successful isolated GPU-owner return protocol must not be confused
with certified in-game scene provenance. In particular this test does
not exercise L4D2, true main-world depth, pre-HUD color, camera motion,
GPU motion vectors, D3D9 Reset on live in-flight slots, multiple
wrappers/driver versions, or official FSR3 Dispatch.

### Next technical gate

Measure CPU time in DXVK `FlushRenderingCommands`,
`LockSubmissionQueue`, copy submission and return-marker submission
without removing queue-order guarantees. Then validate an opt-in
same-frame **depth** owner using the same independent fences and
device-generation quarantine; derive neither a world phase boundary
nor an FSR3-ready flag solely from GPU completion.

## Bounded CPU-stage timing instrumentation

New research-only `LDGF_ASYNC_COLOR_CPU` logs report cumulative
**CPU-side microseconds** for six distinct intervals:

- `source_flush_us`: source layout transition request and DXVK CS Flush;
- `copy_lock_us`: waiting to acquire DXVK's external graphics-queue lock;
- `copy_submit_us`: Vulkan copy submission and queue lock release;
- `return_flush_us`: original image-layout restoration and DXVK CS Flush;
- `marker_lock_us`: waiting for the return marker's queue lock;
- `marker_submit_us`: empty return-marker submit and lock release.

Values are accumulated over the bounded captures and are never
interpreted as GPU execution times. The runtime trace verifier now
requires a matching CPU receipt with nonnegative values, the same
device/generation and the same captured-frame count. This will
distinguish residual DXVK command-stream or queue-lock serialization
from actual image transfer work **without** weakening the ordering
protocol. No performance conclusion is claimed before the updated
CI log is observed; the controlled software GPU numbers are not
L4D2 frame-time measurements.

## Further optional comparison: bypass DXVK busy query

A fourth **research-only** DLL variant is compiled with
`LDGF_HOST_FSR_ASYNC_FAST_MARKER=ON`, which additionally requires
`LDGF_HOST_FSR_ASYNC_MARKER_RETIRE=ON`. At runtime it needs **all three**
environment variables set exactly to `1`:

```text
LDGF_HOST_FSR_ASYNC_PRESENT=1
LDGF_HOST_FSR_ASYNC_MARKER_RETIRE=1
LDGF_HOST_FSR_ASYNC_FAST_MARKER=1
```

Once *both* native GPU fences signal, this variant does **not** invoke
`WaitForResource(D3DLOCK_DONOTWAIT)`. The original marker experiment
still invokes that query for comparison; conservative mode still
refuses source release while DXVK marks the backbuffer busy. This
is an explicit trade-off informed by the pinned DXVK 2.6.1 queue
ordering, not authorization to reuse a GPU image before its fences
retire or to assume arbitrary DXVK forks behave identically.

The `HostPluginsFastMarker` DLL is a separately labeled, short-lived
CI artifact. The synthetic Host/DXVK CI runs both marker modes with
the same 36 Presents and independent Wine prefixes, demanding 24
source observations with all owners retired, no Vulkan validation
errors, and matching policy identity. The fast mode must report
`busy_probe_skipped == captured` and `dxvk_busy_query_calls == 0`;
the standard marker mode must have a nonzero busy-query record for
each fully retired capture. It is a protocol A/B test, **not**
reproducible hardware performance benchmarking.

For fair profiling, the `LDGF_ASYNC_COLOR_CPU` receipt now also
reports cumulative `dxvk_busy_query_us`, `dxvk_busy_query_calls`
and `poll_cpu_us`. Per-frame averages are printed by
`scripts/verify_host_async_dxvk.py`; timestamps are CPU-side only.
There is intentionally no benchmark PASS threshold based on
elapsed time because Wine/llvmpipe scheduler variance is large.
No result should be interpreted as a measured L4D2 FPS uplift
without genuine in-game instrumentation and A/B runs.

## Measured DXVK busy-query CPU cost: validated two-mode run

[CI 48519487679](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48519487679)
fully passed both real-Host synthetic D3D9/DXVK variants on
Wine/Mesa llvmpipe, including 24/24 source owners retired and Vulkan
validation. The CPU-stage receipt measured:

| 24 captured frames, synthetic llvmpipe | Marker | Fast marker |
| --- | ---: | ---: |
| `dxvk_busy_query_calls` | 24 | 0 |
| `dxvk_busy_query_us` | 7,444 | 0 |
| `poll_cpu_us` | 7,998 | 553 |
| `copy_lock_us` | 103,960 | 5,514 |
| `copy_submit_us` | 414 | 438 |
| `source_flush_us` | 3,032 | 2,859 |
| `return_flush_us` | 1,085 | 1,354 |
| `marker_lock_us` | 326 | 339 |
| `marker_submit_us` | 156 | 163 |

The query removal is directly proven by **24 vs 0 calls**, not inferred
from queue-lock timing. Under these synthetic conditions, the
`WaitForResource(D3DLOCK_DONOTWAIT)` calls consumed 7.444 ms total,
approximately **0.310 ms per captured frame**, and total CPU polling
fell from 7.998 ms to 0.553 ms. No explicit GPU wait was added, and
the source owners retired in each mode.

However, `copy_lock_us` varied by an order of magnitude across
different processes even in earlier CI A/B runs. This cannot be
attributed to fast marker without accounting for DXVK/Wine cache,
startup state, llvmpipe scheduler and source availability. We are
therefore extending CI to an **ABBA crossover** (marker, fast, fast,
marker), each with a fresh Wine prefix and same 36 Present workload.
It retains the four audited Host trace files for limited-time
research comparison. No percentage FPS uplift or production perf
claim is justified from this synthetic experiment.

The independent next blocker remains genuine in-game same-frame
Color+Depth semantics and native Motion Vector quality, **not**
another form of Vulkan Fence waiting.

## First ABBA crossover outcome — confirmed CPU query cost, ambiguous queue lock

[CI 48520132992](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48520132992)
completed successfully (all workflow jobs). The synthetic actual-Host/DXVK
runs were **marker-a → fast-a → fast-b → marker-b**, each with its own
Wine prefix and 36 Presents, 24/24 source owners captured and retired,
no Vulkan validation errors. Results, cumulative CPU microseconds:

| Stage (us across 24 captures) | Marker A | Fast A | Fast B | Marker B |
| --- | ---: | ---: | ---: | ---: |
| DXVK busy-query count | 24 | **0** | **0** | 24 |
| DXVK busy query CPU | 8,189 | **0** | **0** | 8,367 |
| All retirement polling CPU | 8,579 | 637 | 376 | 8,788 |
| Native copy queue lock CPU | 95,075 | 5,536 | 5,722 | 971 |
| Original source layout/CS flush CPU | 3,093 | 3,415 | 2,496 | 3,489 |
| Restore layout/CS flush CPU | 1,290 | 1,229 | 1,097 | 1,165 |

The direct benefit is reproducible **within this software GPU
environment**: removing `WaitForResource(DONOTWAIT)` eliminated all
24 redundant DXVK queries, each consuming roughly **341–349 us** in
the marker runs. It also reduced bounded polling CPU time by ~8 ms
across 24 frames, without sacrificing owner retirement.

**No copy-lock optimization has been established.** The ordinary marker
run had copy-lock totals of 95,075 us and 971 us, a 98x difference
despite identical capture policy and test. The 5,536/5,722 us fast
totals lie between these extremes. Queue-lock costs are therefore
sensitive to workload/scheduling or cold-start effects and **cannot**
be causally attributed to fast marker from this ABBA run.

To resolve that, the newer Host adds a bounded copy-lock sample per
capture, reporting `copy_lock_first_us`, `copy_lock_rest_us`,
`copy_lock_p50_us`, `copy_lock_p95_us`, `copy_lock_max_us`
and `copy_lock_slow1ms`. The CI verifier requires exactly 24
samples and rejects impossible distributions. A follow-up ABBA
summary utility verifies each whole source-owner lifetime and emits
the same distribution, without pretending that Wine/llvmpipe is
a real game frame-time benchmark.

This still does not establish FSR3-qualified world/depth/motion inputs.

## Source queue lock: the extreme latency is a single later-frame tail

[CI 48521697858](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48521697858)
passed the full Windows Host and DXVK synthetic ABBA experiment,
including 24/24 captured and retired per run. Its first-frame
versus latency-distribution instrumentation reported:

| 24 copy-lock observations | Marker A | Fast A | Fast B | Marker B |
| --- | ---: | ---: | ---: | ---: |
| First lock (us) | 26 | 56 | 27 | 40 |
| Median lock (us) | 28 | 27 | 28 | 30 |
| P95 lock (us) | 39 | 56 | 39 | 40 |
| Maximum lock (us) | **422,810** | 6,046 | 5,646 | 40 |
| Locks of at least 1 ms | 1 | 1 | 1 | 0 |

This disproves the narrow hypothesis that the giant queue-lock
total is caused solely by the **first** copy lock. In the first run,
almost the entire 423 ms aggregate is a **single later** lock event.
The common median and P95 across the four variants are tens of
microseconds, regardless of whether the DXVK busy query is enabled.
Do not claim this is a per-frame constant barrier or that fast marker
removes the lock's long tail.

The subsequent bounded diagnostics attach each lock observation to
its **exact Present ordinal and UID, resource slot, and number of
other GPU-owned slots**. They emit 24 trace rows only *after*
the GPU-owner pilot has drained; no file I/O is added to the
timed Present callback. Acceptance requires exact matching
of those rows to the 24 actual captured Presents, their
in-flight owner ledger, and the aggregate CPU histogram.
The ABBA summary now explicitly lists the worst offending
frame and every lock exceeding 1 ms.

Only after the updated runtime traces pass should we decide
whether a queue scheduling change is worth testing. The
`LockSubmissionQueue` and `FlushRenderingCommands` ordering
must remain intact until an independently validated replacement
guarantees producer completion and borrowed-source return.

## Exact lock-stall attribution and no-Host D3D9 prewarm experiment

The per-Present source-lock identity trace passed the full
Windows Host/DXVK synthetic ABBA CI in
[run 48523138414](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48523138414)
and [run 48523409220](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48523409220).

Of eight synthetic sessions, six had their maximum copy-queue lock
at **Host source frame 2**, with `slot=0` and
`other_owners=0`, ranging from ~4.2 ms to 86 ms. In other words,
these severe lock tails appeared despite no other captured GPU owner
occupying the ring at the instant of queue locking. A full 3-slot
ring or ongoing GPU-owner backpressure is **not** the direct cause
of those six events. Both non-outlier sessions had maxima below
0.1 ms. This is *not* yet evidence of how physical GPUs behave.

The next controlled test runs two separate ABBA sequences:

- **Cold:** Host is loaded immediately after D3D9 device creation,
  with no prior D3D9 Presents.
- **Prewarmed:** exactly six ordinary D3D9 Clear + Present operations
  occur *before* the Host DLL is loaded or any native DXVK source
  borrowed. These are excluded from Host's 36-Present workload,
  which still admits 24 native captures and drains the remaining
  12 Presents.

Every session uses its own Wine prefix; both variants use the exact
same pinned DXVK 2.6.1 DLL and same experimental Host source path.
The fixture and runtime verifier report and validate 0 vs 6
`prewarm_presents`, as well as 36 vs 42 total Presents. Both full
ABBA source logs must independently satisfy native-return fences,
color owner identities, all 24 retirements, and Vulkan Validation.
An additional JSON comparison identifies the exact worst lock frame
and frame-2 cost in every session. CI checks **no performance
threshold** because these times depend strongly on software Vulkan
scheduling. Even an observed difference would be a hypothesis
about D3D9 initialization, not proof for real L4D2 hardware.

The active production branch, main/release builds, FSR3 Dispatch,
true pre-HUD world source semantics and matched depth remain
unchanged.

## DXVK Host queue warmup — eight validated synthetic sessions

[CI 48524660707](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48524660707)
passed every Windows Host compile and eight independent
Wine/DXVK 2.6.1/llvmpipe synthetic runtime sessions (four ABBA
without warmup, four ABBA with six D3D9 Clears and Presents
**before loading Host**). Each session captured and retired 24/24
native color images, preserved both external copy and DXVK layout-return
fences, and had no Vulkan validation rejection.

| Host copy queue-lock frame 2 | Cold, us | Pre-Host Present-warmed, us |
| --- | ---: | ---: |
| marker-a | 96,663.6 | 28.3 |
| fast-a | 5,787.6 | 31.3 |
| fast-b | 4,965.0 | 32.8 |
| marker-b | 49.2 | 41.2 |

All four prewarmed sessions had **no individual copy-lock exceeding
1 ms**. Median second-frame wait changed from 48,356.4 to
34.75 us in marker mode and 5,376.3 to 32.05 us in fast mode.
In this same run, conservative marker busy queries also fell from
roughly 7–8 ms total over 24 frames to approximately 0.66 ms.
These are only synthetic software-device observations.

This supports startup/initial submission-queue state as an explanation
for the repeated frame-2 tail and argues against GPU source-ring
backpressure (the offending frame-2 observations had
`other_owners=0`). However, six extra D3D9 Presents also advance
time and the driver's scheduling. That does **not** prove the
underlying mechanism or justify injecting extra Presents into L4D2.

### Next negative control: time without GPU work

A separate build-fixture mode `--idle-delay` sleeps for six 8 ms
intervals before the Host DLL is loaded, but performs **no** extra
D3D9 Clear, Present, Vulkan copy or native texture borrowing.
Its fixture receipt records `idle_delay_steps=6`,
`prewarm_presents=0`, `total_presents=36` and
`presents=36`. This can be compared against the 42-Present
prewarm and 36-Present cold controls.

The workflow now performs three independently checked ABBA blocks:
cold, D3D9 prewarmed and idle-only, for 12 separate Host/DXVK
sessions. Every block must pass full 24/24 owner-return, native queue
fence and Vulkan validation gates. The combined comparison reports
frame-2 queue-lock latency by mode, while preserving source
identity/provenance refusal and `sdk_dispatch=0`.

Even if the negative control points to real D3D9 warmup rather than
elapsed time, that is **not** authority to add invisible Presents to
the real game's rendering loop: initialization, swapchain, DWM
and game state must be assessed separately. No production code
or FSR3 SDK dispatch has been changed.

## Three-way startup control: normal D3D9 warmup beats elapsed-time-only

[CI 48525681042](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48525681042)
completed **12/12 independent source-lifetime validation runs** with
all 24 native captures retired per run, full DXVK return markers and
no Vulkan Validation errors. The three ABBA groups used:
cold startup, six D3D9 Present warmup operations before the Host DLL
was loaded, and six 8 ms sleep intervals before Host load with no
extra GPU work. The actual fixture receipts and Host resource logs
were checked independently for every run.

| Copy queue-lock on Host frame 2 (two-run median) | Cold | Idle-only ~48 ms | D3D9 Present prewarm |
| --- | ---: | ---: | ---: |
| Fast marker | 8,489.05 us | 6,972.90 us | **55.35 us** |
| Marker | 152,625.40 us | 82.00 us | **75.10 us** |

In Fast Marker mode, **time alone did not reproduce** the observed
effect: the idle-only experiment still had ~5.9/8.1 ms frame-2
waits, versus just ~42/69 us after real D3D9 Presents. Ordinary
marker exhibited much more run-to-run variance; its idle-only
results were also low. Thus it would be wrong to claim that every
stall can only be fixed by submitting D3D9 work, or to read a
reliable real-game speedup from this software renderer.

The evidence now favors **actual D3D9/DXVK initial rendering or
submission state** as one contributor to the early copy queue-lock
tail, rather than full 3-slot owner backpressure or only elapsed
process time. The next safe candidate is an independent research
Host admission delay that allows **six genuine application Presents**
to occur before beginning GPU borrowing. It must never synthesize,
insert, intercept or replay a Present; it must reject failed/unpaired
callbacks, preserve identity continuity of the first borrowed
source, and still enforce 24 complete copy/return leases. Real
L4D2 hardware, source render phase and Color/Depth/Motion semantics
remain unknown.

**Neither Fast Marker nor any warmup experiment authorizes removing
DXVK submission locks.** FSR3 Dispatch stays disabled, and all
default release paths remain unchanged.

## Native Host admission after six **real** application Presents

This experiment differs from the earlier standalone fixture that
performed six D3D9 Presents **before** loading Host. The Host now has a
separately compiled source gate:

```text
-DLDGF_HOST_FSR_SOURCE_RECEIPT=ON
-DLDGF_HOST_FSR_ASYNC_PRESENT=ON
-DLDGF_HOST_FSR_ASYNC_MARKER_RETIRE=ON
-DLDGF_HOST_FSR_ASYNC_FAST_MARKER=ON
-DLDGF_HOST_FSR_ASYNC_OBSERVED_WARMUP=ON
```

All these are **research-only build switches**. The new gate remains
inert until the exact process environment variable
`LDGF_HOST_FSR_ASYNC_OBSERVED_WARMUP=1` is set; the async and marker
flags remain independently required.

On every genuine primary-swapchain `BeforePresent`/`AfterPresent`
pair the gate requires the same UID and a successful actual D3D9
Present. Only the first **six** verified pairs count as warmup:
the Host records each `LDGF_ASYNC_COLOR_WARMUP` receipt with
`gpu_borrowed=0`. The **async capture path** does not create an
owner, transition a native source image, insert extra Presents or submit
Vulkan copy work during warmup. Existing Host read-only source descriptor
and interop probes still execute independently, as they do in the
immediately capturing control; this is not an entirely probe-free
game rendering experiment.

On the **seventh** original application Present, the Host begins
one native source borrow with **capture frame 1**, retaining the
distinct `physical_present=7` ordinal and original Present UID.
The next 23 captured Presents retain the usual three-slot owner cap
and both copy/return marker fences. After 24 observed captures,
12 further original Presents provide resource-retirement polls.
Missing, failed or misordered warmup callbacks poison this pilot.
BeforeReset also prevents warmup/capture restart in the new device
generation. This diagnostic still **does not** certify the source
is pre-HUD main-world color.

The fail-closed log analyzer enforces:
- exactly six ordered successful native Present receipts before the
  first capture, matched to the same device/generation;
- capture ordinal 1–24 and physical Present ordinal 7–30,
  without overlapping warmup/capture UIDs;
- no borrowed GPU resource during warmup;
- 24 full native source lease admissions and retired resources,
  with no false game/SDK/world/depth authority.

An independently compiled Windows `HostPluginsObserved` experimental
DLL is tested under DXVK 2.6.1/Wine/llvmpipe with 42 *application*
D3D9 Presents, all native queue fences and Vulkan Validation. A
separate four-run ABBA control compares normal Marker/Fast with the
previous cold, pre-Host Present-warmed and elapsed-time-only cases.

**Do not add synthetic or hidden Presents in the actual game.**
Even when software-DXVK regression passes, the effect on real GPUs
and any compatibility impact on the producer, game and platform
Present hooks must still be measured before a production decision.
No FSR3 Dispatch was enabled.

## First real Host original-Present admission integration PASS

[CI 48529451966](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48529451966)
compiled and exercised the independent Windows
`HostPluginsObserved/LDBHostExtension.dll` through real D3D9/DXVK
callbacks in Wine + DXVK 2.6.1 + llvmpipe. All four additional
observed-only ABBA sessions passed the fail-closed source-owner
verifier and Vulkan Validation:

- exactly **42 real application Presents** in each observed run;
- **six** ordered `LDGF_ASYNC_COLOR_WARMUP` receipts with
  `gpu_borrowed=0`, followed by **24/24** captured and retired
  native color sources and 12 continued Present opportunities;
- source capture ordinals 1–24 mapped to physical Present ordinals
  7–30, with original UIDs unchanged and no SDK Dispatch;
- independent compile and runtime opt-in gates still default off.

| Worst native copy-queue lock in 24 captures | Cold Host | Original-Present observed Host |
| --- | ---: | ---: |
| Marker A | 92,705 us | **168 us** |
| Fast A | 4,705 us | **222 us** |
| Fast B | 4,629 us | **173 us** |
| Marker B | 276 us | **376 us** |

All observed-Host runs had **zero locks >=1 ms**. One non-warmed
Marker control also lacked a severe tail, so this is descriptive
evidence of a recurring startup behavior, **not** a statistical
guarantee or a claim of increased game FPS. The observed integration
is materially stronger than a standalone pre-Host warmup: it tests
the actual Host's callback pairing, physical-to-captured UID mapping,
native DXVK ownership and return-marker fence retirement under the
same bounded 42-Present application workload.

It does **not** establish main-world pre-HUD source authority,
same-frame world depth, native motion vectors, official FSR3 Dispatch,
or GPU performance under L4D2/DWM/driver and anti-cheat conditions.
Those require a separate game-side validation gate. Production
Host/LDB and the main branch remain unchanged.

## Four-way original-Present admission comparison PASS

[CI 48529647207](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48529647207)
passed Windows Host compilation, six-paired-Present gate regressions,
all 16 independent DXVK/Wine/llvmpipe runtime sessions, resource
retirement, Vulkan Validation and strict four-way Host receipt
comparison. The Host observed-Present variant does **not** inject
or repeat any game Present, and the first native lease corresponds
to physical application Present **7**, with 24/24 resources retired.

| Copy-lock frame 2, median of 2 runs | Fast marker | Marker |
| --- | ---: | ---: |
| Cold start | 4,636.3 us | 53,963.75 us |
| Idle only (six 8 ms intervals) | 5,200.95 us | 49.8 us |
| Pre-Host six D3D9 Presents | 29.85 us | 52.7 us |
| **Six verified original Host Presents** | **37.4 us** | **49.65 us** |

For Fast Marker, elapsed-time-only waiting did not remove the
recurring frame-2 multi-millisecond queue-lock outlier, while
both actual D3D9 Present strategies did in this test. Marker
results were more variable, and the small two-run samples plus
software Vulkan environment prohibit causal conclusions about
hardware performance. CPU timings reflect queue-lock wall-clock
durations, not graphics FPS.

**Research decision:** retain the observed-six-original-Presents
gate as a separately compiled, runtime-default-off candidate.
The conservative and Fast Marker owner-return modes, both native
fences, device/queue identity, and Reset quarantine stay intact.
Do not add extra Presents or remove `LockSubmissionQueue`.
Do not merge this into production LDB or treat the acquired
backbuffer as a certified pre-HUD main-world source.

The next independent gating requirement is a genuine game-render
source boundary that can tie an authoritative world Color and
Depth pair to the same camera/Present UID, and then qualify motion
inputs. No official FSR3 Context Dispatch is possible solely on
the back of these synthetic, after-HUD Present color tests.
