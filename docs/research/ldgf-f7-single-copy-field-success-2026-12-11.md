# LDGF independent F7: first real HDR+Depth GPU copy succeeded

Research-only field evidence dated 2026-12-11 (uploaded test logs
`LDGFHost(20261211-061044).log` and `LDGFF7Stage(1).log`).
Based on branch `research/ldgf-f7-single-copy`; one-copy Host build
GitHub Actions run 48718976707, artifact `LDGF-F7-GPU-Snapshot-ONE-ZIP`.

## Positive GPU evidence

The Host starts with
`LDGF_F7_GPU_CONFIG schema=1 compiled=1 enabled=1 maximum=1`.

Exactly ONE `LDGF_F7_GPU_COPY` receipt:

```text
LDGF_F7_GPU_COPY schema=1 device=2 generation=2 uid=115613595 captured=1 private_gpu_fenced=1 source_returned=1 extent=1920,1200 color_format=97 depth_format=129 elapsed_ms=3.348 world_pixels_verified=0 sdk_dispatch=0
```

This establishes a **single successful Vulkan-private GPU copy** of
R16G16B16A16_SFLOAT color + D24_UNORM_S8_UINT depth according to the
implemented DXVK source wait, queue submission, fence, and source-return
contract. It is **not** pixel validation, no proof that the copied data
represents correct world depth, and no FSR3 dispatch.

At the copied F7 UID, the D3D9 post-scene source was
A16B16G16R16F + D24S8 at 1920x1200, samples=1, Vulkan
usages 0x13/0x23 (TRANSFER_SRC present).
The next matching Present UID was 115616340.

- 24/24 valid F7 stage receipts, 24/24 Present pairs.
- 48/48 metadata-only preflights reported `metadata_candidate=1`,
  `refuse_mask=00000000`.
- All stage pair receipts `ordered=1 backend_ok=1 stage_complete=1
  present_complete=1 same_color=0 same_depth=1 same_extent=1
  same_formats=0`.
- No `LDGF_F7_GPU_COPY_REFUSED` or `LDGF_F7_GPU_QUARANTINE` recorded.
- The absence of `GPU_RETIRED` cannot prove a leak because the
  provided Host log does not include device destruction at its end.
- The elapsed 3.348ms is a one-shot CPU-wall observation including
  waits; **not** a per-frame cost or async performance estimate.

## Diagnostic logging discrepancy

`LDGFF7Stage(1).log` reports `INTERNAL_READY` and then zero
callbacks/sends through sec=360, finally `INTERNAL_DONE`. This
does not disprove the Host receipts. The producer source's diagnostic
worker stops writing after a 72 x 5-second window (360 seconds),
but the installed hook and producer remain active; Host later reports
serials 1,46,91,...1036 and x86 thread 10124. The Host's first F7
occurs only after 438,600 recorded Presents. This is consistent with
gameplay starting after the producer's logging window; separate-run
or mismatched-log provenance is also possible without a session nonce.

Improve producer diagnostics in a future focused change by keeping
event-driven counters and an end-of-capture summary, not by
introducing a hot-path or per-frame I/O tax.

## Next targeted work

The highest-value missing proof is **actual private depth pixel
content**: add bounded GPU-side depth reduction/checks (or one
strictly offline, fenced, tiny sample transfer) from the independently
owned copied depth image. The verifier must distinguish clear/far
values, nontrivial geometry depth, screen coverage and temporal
stability without assuming a view-space near/far convention.

Do not enable FSR3: camera matrices, depth reprojection semantics,
motion vectors, near/viewmodel/HUD treatment, frame-to-frame copy
ownership and asynchronous performance remain unverified.
Keep DangoMusic untouched; run only a targeted LDGF Host CI.
