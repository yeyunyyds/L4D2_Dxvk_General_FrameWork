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
