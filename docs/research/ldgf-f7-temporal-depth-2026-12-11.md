# LDGF independent F7: tiny D24 spatial grid across 3 frames

## Last field baseline (2026-12-11)
The prior research run had one GPU submission captured and returned:
- `LDGF_F7_GPU_COPY` private GPU fence=1, source returned=1,
  RGBA16F=97 and D24S8=129, 1920x1200, 2.361ms one-shot time.
- `LDGF_F7_DEPTH_PIXELS` read 25x8x8 private D24 samples:
  1600 words, min24=15767939, max24=16777215, zero=0,
  full=680, mid=920, 15 varied tiles, two coarse 5-bit buckets.
- F7 to Present stage pairing remained 24/24.
This is non-flat raster depth content, not a verified world-only depth map.

## Narrow follow-up implementation
- Exactly three **nonoverlapping** one-shot native command submissions,
  spaced by independent x86 F7 witness serials >=45, no other renderer
  hooks and no DangoMusic research dependency. No persistent per-frame
  GPU captures or shader pipeline changes.
- Each fenced GPU copy releases original DXVK sources, reads just 6400
  bytes from the private D24 image, emits a 5x5 per-tile mean24 and
  non-clear count, and fully retires its GPU owner before returning.
- Compare consecutive summaries: mean changes exceeding 16,384/2^24
  (~0.098% of normalized range), changed tile clear coverage, and
  absolute greatest mean depth change.
- On any submission/fence/source-return/readback error, refuse all
  further GPU attempts and retain uncertain ownership in quarantine.
- Reset does not reset the session-wide GPU attempt cap; it discards
  across-generation spatial-history comparisons.
- No CPU raw image dump, FSR3 dispatch, or user-visible pixels.
- Expected GPU cost is 3 isolated stalls; benchmark of a single
  preceding copy was 2.361ms, not a general prediction.

These checks characterize pixel variation and scene timing but do not
authenticate world-only geometry, projection convention, camera matrix
agreement, motion vectors or FSR3-quality temporal history.
