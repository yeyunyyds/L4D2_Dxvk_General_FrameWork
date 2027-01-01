# HEV2 single idle output experiments

These private Windows tests run a real DXVK device, HEV2 Host code, a test-only plugin, the FFX SDK and a software Vulkan implementation. Engine packets, moving geometry and FIFO arrival timing are controlled inputs. The game plugin remains passive. The tests do not require changes in LDB.

## Why a single output

The native call precedes idle work. Showing a midpoint for A and B after displaying B would reverse motion. In this experiment A and B are captured to separate owned RTs. At present 15 the native backbuffer receives A. Only after its successful Present can the idle callback select one intermediate output. At present 16 the native backbuffer receives B. A consumed or missed opportunity cannot be transferred to a later present.

The foreground moves five display pixels. A and B are checked at the final pre-blit pass. The intermediate image must match the private SDK output after channel conversion and both edges must be within one pixel of halfway. Linked output identities are observed at Vulkan queue presentation. These checks stop short of physical scanout.

| Test argument after `c51.exe bound` | Meaning |
| --- | --- |
| `idle sdk54` | Hold ticks 13 and 14. Force one idle interval. Test a second callback to reject repeats. |
| `no-idle sdk54` | Omit the idle interval entirely. Next native Present disarms the callback. |
| `probe sdk54` | Hold ticks 14 and 15. Check the B token once at idle. Earlier frames are prewarmed using waits. |
| `reject sdk54` | Deliberately mismatch the final output revision. Verify that the already-held A remains valid. |
| `burst sdk54` | Submit source frames as fast as possible. Skip busy work without waiting for GPU completion. |
| `budget220`, `budget160` followed by `sdk54` | Test a one-millisecond ordinary timer request within an explicit deadline. |
| `timer220`, `timer160` followed by `sdk54` | Change only the fixture's empty FIFO timer to a high-resolution timer. |
| `rate220`, `rate160`, `rate60` followed by `sdk54` | Independently pace synthetic input arrivals. Do not poll in a loop to make FFX fit. |

All waits for teardown occur outside the measured source loop. The paced producer may wait for its clock. A target rate is an input to this test and cannot be quoted as game FPS. The prewarmed budget starts at BeforePresent. In the paced test it starts at fixture arrival. An admitted output can still reach the WSI callback late. Distinguish no eligible pair, no idle interval, expired deadline, incomplete read, rejected copy and late WSI. Zero timestamps mean unobserved.

The 160 Hz comparison uses the same controlled render targets and final endpoint probes for all three profiles. `native160` skips HEV2 input submissions, `capture160` submits color and depth without FFX, and `rate160` also records the SDK dispatches. The first two do not have a generated candidate. They still exercise the fixture's native endpoint hold, so they are not standalone LDB performance measurements.

## Timing fields

* `C76_TIMER` separates requested idle timeout, actual time inside the synthetic peek, the observed wake and GPU completion status. A peek of zero means the test never entered the idle wait.
* `C78_NS` splits the CPU interval into draw, BeforePresent callback, D3D9 copy calls, native Present and remaining overhead. Submission time is contained in callback time. Command recording time is contained in submission time. Do not add those nested measurements twice. They do not measure GPU duration.
* `C79_NS` uses 15 observed arrival intervals and 16 Host samples. Host duration stops after the native return and AfterPresent callback. The lower middle Host observation is reported. There is no game-level 1% low estimate from such a short trace.
* GPU clock speed, scheduling and compilation differ between CI runs. Never compare two different runners as if they were a paired performance test.

## Runs

* [C70](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/53110972524) recorded A, midpoint, B with 16 native and one idle WSI call.
* [C71](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/53111092705) recorded A then B with no idle read and no extra call.
* [C72](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/53111296746) admitted one midpoint on the first poll in the one-frame test. The same forced opportunity can miss on a different run.
* [C74](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/53111472553) rejected the mismatched revision and observed A, A, B. Count the extra A as a repeat.
* [C75](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/53111582862) completed eight inputs with seven resets in the burst case. There was no eligible adjacent pair. Native output continued.
* [C77](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/53111761138) observed a high-resolution peek of about 1.05 ms in both prewarmed budget cases. Both polls saw incomplete GPU work. None of the three timed-producer runs had an eligible pair for the selected target. The runner missed its requested cadence.
* [C79](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/53111976047) separated native endpoints, capture and FFX in the 160 Hz target case. See the individual trace below.

## Example trace at a 160 Hz target

Values below are milliseconds on the Windows software runner for C79. The Host median is across the run. The last three columns refer only to source tick 15. Command recording is included in the read submission.

| Mode | Host median | Read submission | Command recording | Native call |
| --- | ---: | ---: | ---: | ---: |
| Native endpoints | 0.023 | — | — | 19.285 |
| Capture only | 0.081 | 18.252 | 0.010 | 0.011 |
| FFX | 3.560 | 11.495 | 0.227 | 0.010 |

Different API calls can absorb the cost of queued work. No individual row establishes where the GPU spent time. The FFX run also contained a Host interval over one second. Keep the maximum visible and do not derive an average frame rate from these traces.

## Instrumentation limits

C80 records the CPU duration inside the submission API before entering the command recorder, inside it, and after it returns. The first interval can include resource preparation, service bookkeeping and earlier work. The last interval can include fence allocation, locking and queue submission. Neither interval on its own identifies an individual function as the cause. The phase medians need not add up to the median of end-to-end time.

In the [C80 focused run](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/53112134461), the 160 Hz timed FFX target tick spent 0.084 ms before recording, 0.463 ms inside and 17.013 ms after recording. Across eight admitted reads the post-record median was 0.021 ms. With capture alone, the sampled post-record interval was 33.729 ms. The native endpoint control spent 34.354 ms inside Present on the selected tick. These are host-side outliers on software Vulkan. They do not establish a driver defect or explain a particular user's hardware frame times.

[C81](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/53112261353) cuts the timed SDK staging buffer from 756,236 bytes to 17,672 bytes for this 64×64 to 320×192 fixture. It removes the two full converted depth and motion image downloads while keeping raw depth as a shader input. Native endpoint checks read one row. Worker output equivalence and full converted image checks remain in the dedicated correctness controls. The scheduled modes still perform GPU work and collect observations.

## Decision boundary for a field experiment

The time budget starts before admission. If source pairing, native A success, completion proof or remaining time is missing, continue native rendering. Do not extend the opportunity into another Present. The fixture has an explicit, finite 16-frame lifetime and no live rolling queue. It cannot establish game HUD separation, motion ownership, actual FIFO idle frequency, acceptable latency, or a game-ready scheduling policy. The passive field plugin has not been switched to generated presentation.
