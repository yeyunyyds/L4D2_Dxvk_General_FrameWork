# LDGF: F7 independent GPU consumer after source retirement

## Scope

The previous real-game run `LDGFHost(20261211-102748).log` proved three
native private HDR16F/D24S8 captures and two camera-motion R32F/RG32F
conversions with 1600 tile-pixel samples each. The previous source-detached
output lifetime branch compiled on Windows (Actions run 48764547604) but
has not yet been field-tested. This branch adds actual downstream native
GPU work; it is **not** official SDK dispatch or frame generation.

## Producer-to-consumer bridge

1. On conversion #2 and #3, sample the two independently converted GPU
   image pairs and retain an exact FNV-1a 64-bit fingerprint of each
   19,200-byte D24-compared depth + motion sample. A checksum is only
   continuity evidence on selected pixels; not a proof of full image
   semantics or native world/HUD boundaries.
2. Fence the producer and destroy both source Vulkan image views, then
   destroy both original snapshots. **The two converted GPU output image
   allocations remain owned**.
3. On exact subsequent stage/present serials #4 and #5, create a separate
   `ldgf_f7_consumer::Consumer`. It checks the current DXVK device/queue
   identity, owns a distinct Vulkan command pool, buffer, memory and fence,
   and submits a new Vulkan copy on that queue.
4. The consumer reads four pinned images per run: both R32F depths and
   both RG32F motions. It copies only the same 25 x 8x8 grid per image,
   totaling 38,400 bytes, so it can compare exact output fingerprints to
   the producer samples **after the original D3D9 source images died**.
   A second independent command submission on Present #5 repeats the
   check, then the consumer releases its own GPU resources BEFORE either
   converted output is destroyed.
5. A timeout never frees in-flight pool/staging/producer GPU owners.
   Reset/Destroy refuse to reuse unknown GPU submissions. Existing
   game Presents are unmodified; no FFX SDK images or command buffers
   are borrowed.

## One-run expected field receipts

- `LDGF_F7_GPU_COPY seq=1,2,3`, `LDGF_F7_SCENE_GPU_CONVERT seq=2,3`.
- `LDGF_F7_OUTPUT_PIN seq=2,3 source_views_detached=1`.
- `LDGF_F7_OUTPUT_WINDOW_READY seq=3 pinned_outputs=2 sources_retired=1`.
- `LDGF_F7_GPU_CONSUME serial=4,5 outputs=2 gpu_reads=4 bytes=38400
  fingerprints_matched=2 motion_invalid=0 gpu_submitted=1 gpu_fence=1
  sources_retired=1`.
- `LDGF_F7_OUTPUT_RETIRE owners_before=2 owners_after=0`.
- **No** `LDGF_F7_GPU_CONSUMER_REFUSED` and no GPU quarantine.

The one-run analyzer requires all existing input, Present, depth,
conversion and lifetime gates plus the independent consumer receipts.
CI validates x64 Host compilation, analyzer synthetic regression and ZIP
packaging. Only real Vulkan/game evidence can validate this new consumer.

## Next functional blockers for the full FSR3 chain

The current F7 scene is HDR16F pre-final scene, whereas the current
Presentation color resource is BGRA8. They must never be aliased as the
same HDR source. The existing legacy FSR trial ABI expects distinct
D24-native depth, final color, pre-UI color, mask, near-region and output
images (nine image roles) and derives its own motion from depth/camera;
it does not currently accept the already-computed RG32F as a direct
input. Consequently the next step is to develop **source-qualified
HDR->display color and HUD boundary ownership** plus a dedicated
FSR3 consumer adapter which accepts this precise GPU lease, not to set
false admission bits or dispatch the old ABI with mismatched formats.

This research pilot is strictly offline with `-insecure`; no Steam/VAC
or online server testing. It does not install itself or change any
other LDGF feature, DangoMusic, released Bridge, or DXVK binary.
