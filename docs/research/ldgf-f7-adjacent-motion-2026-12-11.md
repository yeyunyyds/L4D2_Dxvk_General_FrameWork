# Closing the temporal-gap problem for FSR3 input research

The previous three successful HDR/Depth snapshots were at F7 source
serials 1, 46 and 91. They proved snapshots could change and native
engine matrices were synchronized, but they were not consecutive frames.
FSR3 cannot consume such images as an adjacent frame pair.

This variant emits the first 24 verified postscene callbacks in the x86
producer instead of spacing them every 45 valid callbacks. The Host
still copies at most three times. A bounded Gate enforces:
- exact source serial +1, same host generation, monotonic Host UID;
- previous successful HDR+Depth GPU copy, native F7 engine matrix and
  full source return / private retirement;
- receipt of the corresponding successful, ordered PRIMARY Present,
  with postscene/Present depth identity and compatible extent;
- no extra successful primary Present before the next F7 sample.
- reset or source discontinuity poisons the experiment.

A failure is explicit and does not retry, even if it could recover,
because forcing adjacency by silently skipping views would invalidate
motion vectors. Dense or full-resolution motion remains unavailable.

The same 1600 D24 CPU samples and worldToScreen candidates are used
to compute a sparse rigid-camera-only current->previous velocity in
pixels after depth agreement. No new GPU submission beyond the three
already available, no shader pipeline or SDK dispatch.

FSR3 still requires contiguous FULL image sources, temporal ownership,
dynamic geometry motion, HUD/UI treatment, FSR3 integration, and a
generated-Present schedule. This experiment cannot be certified by CI
alone; inspect real logs for adjacency and sparse pixel overlap.

## Field result (2026-12-11 09:31:33 LDGFHost log) and repair

Full log shows **24/24 consecutive** postscene F7 -> primary Present
pairs, `source_serial=1..24`, consistent source thread 18492, same
1920x1200 extent, same native D24 depth identity and no metadata
preflight refusal. At the *first* F7 UID 8089027:
`LDGF_F7_ADJACENT_REFUSED reason=7 attempted=0`. There are **zero**
`LDGF_F7_GPU_COPY` / `LDGF_F7_SPARSE_MOTION` receipts. The menu-to-game
D3D9 Reset at UID 30324 (generation 1 -> 2) ran BeforeReset's
`f7Adjacent.stop()` before any capture, while AfterReset previously
only logged, leaving the Gate permanently stopped. This is a policy
bug, **not** a GPU copy or camera/depth identity failure.

Fix: after an explicit successful AfterReset only, restore a fresh
Gate when there were zero attempted F7 GPU copies, no fault, no pending
owner and no pending captured frame. A Reset after any actual attempt
or quarantine remains terminal. An `LDGF_F7_ADJACENT_RESET` line logs
this rearm decision, and unit tests cover the normal startup Reset
and the prohibited post-capture Reset. Producer remains unchanged.

The next field run must show `rearmed=1 attempted=0` in the early
AfterReset, and first GPU Copy with source serial=1, followed by a
qualified paired primary Present; only then attempt strict adjacent
serial=2 and 3. It is NOT yet evidence of 3 consecutive GPU captures.
