# HEV2 GPU capture and FFX edge checks (C56–C69)

These are private Windows test-window runs on software Vulkan. The game plugin remains passive. The Windows DXVK job uses LDB header revision `17fcd68d` and the existing HEV2 x64 kit from `db77abbb`. It does not rebuild the bridge. No game installation or client logs are required. Rebuild with `.github/workflows/c53-native.yml` for fresh backend and shader artifacts. The shorter `c55-join.yml` references a matching short-lived SDK artifact and should only be used while that artifact exists and its inputs still match.

## Reproduction and interpretation

Use the isolated test environment created by `.github/workflows/c51-hev2.yml`. The following arguments follow `c51.exe bound`. The harness renders D3D9 color and depth, submits fixture metadata, and reads the actual current bindings in BeforePresent. All variants make 16 original Present calls. Only the worker variants schedules additional test-window output.

| Arguments | Evidence | Limit |
| --- | --- | --- |
| `paced` | One input slot with one forced skipped poll | No FFX |
| `dual` | Two independent command pools, read buffers and tokens, ordered retirement | No FFX |
| `paced sdk54` | One serialized FFX context, reset on source gaps | Can complete with no adjacent pair |
| `steady sdk54`, `stable sdk54` | Continuous input with changing or fixed background | Driver waits between frames |
| `split sdk54` | Direct input using serials 1, 2, 6, 7, 11, 12, 16 | Fixed control, compare only when serials match |
| `recover sdk54`, `recover-fixed sdk54` | Independent second GPU copy while first FFX read is pending | Bounded pair recovery, no worker |
| `output sdk54` | Worker input surfaces and independent SDK outputs read back after token retirement | Driver waits, artificial scheduling, no scanout proof |

The paced and recovery loops poll without sleeping. Their teardown drains outside the loop. GPU tokens control lifetime. The deferred record preserves the original serial and render identity, with a separate submit identity for the final GPU read. Unknown completion must prevent reuse. Keep one FFX recording in flight per context. No source serial is a presentation ticket.

| `handoff sdk54` | Two completed deferred FFX outputs kept private until worker copy and retirement | Fixture controls worker revisions and waits for worker observations |

For both worker tests, target 15 and revisions 0 and 2 are predetermined. The handoff test holds two earlier sources to check lifetime and exact surface contents. This deliberate delay is not a production scheduling policy. The observed worker image is the pre-WSI blit surface. Additional WSI calls can include repeats. Never count them as unique generated frames or as physical scanout.

## Pixel check

A 64×64 scene is enlarged to 320×192. A 10-pixel-wide green rectangle moves one source pixel right per frame. The fixture uses previous-minus-current motion of −5 display pixels for adjacent foreground and zero at history breaks. The measured row is y=36. Compare actual previous and current GPU input rows, then integrate green-channel change across both five-pixel edge strips. The expected halfway sum is 425 (5 × 170 ÷ 2). Both edges must fall within one display pixel of halfway. A changing checksum alone does not qualify. This single row does not certify other pixels, real Studio visibility, HUD exclusion, physical display cadence or game performance.

The window-test-only C66 probe reads the low four bits of optical-flow SCD texel (1,0) after dispatch. Treat these bits as scene-change history, separate from the application's reset request. Preserve scene-cut handling. The standard stream API has no new export.

## Reference runs

* [C58](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/53107370500) observed 8 single-slot reads and 16 dual-slot reads with 15 adjacent pairs. Neither result includes FFX.
* [C66](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/53108175954) measured 15 of 15 scene-change flags with the full-field color ramp and zero midpoint hits. With the same moving foreground and a constant background, all 15 were clear and at midpoint. Fixed gaps and the deferred ramp each had one midpoint out of three. The color ramp remains an intentional negative control.
* [C67](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/53108233765) recovered 3 adjacent pairs among 7 SDK completions and 3 resets on the stable scene. All 3 sampled rows reached midpoint. Native Present succeeded 16 times. No worker was armed in that mode.
* [C68](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/53108433642) measured both edges at midpoint after the two worker copies. For SDK source ticks 13 and 14 the pre-blit images matched both private outputs after channel conversion. The 24 successful WSI calls include repeats. The profile waits outside the SDK callback.
* [C69](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/53108510949) joined deferred FFX to the worker. The held outputs ended at source ticks 2 and 7. Both worker targets retained halfway edges and both leases retired. The original 16 presents plus worker repeats produced 24 successful WSI calls. Holding these images to test target 15 deliberately creates a large age gap. Do not reuse that mapping in a live plugin.

These counts describe individual traces. Real-time scheduling can change the number and identity of accepted pairs. Report resets, accepted inputs, adjacent pairs, measured midpoint rows and native presentation counts separately.
