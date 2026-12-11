# Independent F7 producer, real game field result (2026-12-10)

## Provenance

- Research branch `research/ldgf-f7-internal`, pre-test build `3e6d9c89786d7c3c26c625c4f8d65e2f007b14e0`; CI run 48712181860, artifact `LDGF-F7-Internal-ONE-ZIP`.
- Actual offline field sources: `LDGFF7Stage.log` and `LDGFHost(10).log`.
- **No DangoMusic research binary is required or installed by this package.**

## Observed producer behavior

- F7 standalone post-call hook installed: `LDGF_F7_INTERNAL_READY hook=postcall shared_vtable_modified=0 samples=24 postcall_rva=001d73f2`.
- First 140 seconds: 0 post-call hits (startup/non-game). By second 165: 1036 callbacks, 1036 qualifying framebuffer observations, 24 attempted, 24 sent, 0 failed, producer thread 20768, epoch 1.
- The 24 producer serials were 1, 46, 91, ... 1036 (sampling cadence 45), matching 24 Host F7 receipts.
- Host: 24 `LDGF_F7_STAGE_READ reason=0 color=1 depth=1`, 24 matching `LDGF_F7_PRESENT_READ reason=0 color=1 depth=1`; 24/24 `ordered=1 backend_ok=1 stage_complete=1 present_complete=1 same_color=0 same_depth=1 same_extent=1 same_formats=0`.
- 48 `LDGF_F7_COPY_PREFLIGHT` records: `metadata_candidate=1 refuse_mask=00000000`. These are descriptor-only gates and **do not authorize a GPU copy**.

## Stable native metadata (24 instances each)

| Stage / aspect | D3D format | Vk format | Vk layout | Vk usage | Samples | Extent |
|---|---|---|---|---|---|---|
| Post-scene color | 113 (A16B16G16R16F) | 97 (R16G16B16A16_SFLOAT) | 2 (COLOR_ATTACHMENT_OPTIMAL) | 0x13 | 1 | 1920x1200 |
| Post-scene depth | 75 (D24S8) | 129 (D24_UNORM_S8_UINT) | 3 (DEPTH_STENCIL_ATTACHMENT_OPTIMAL) | 0x23 | 1 | 1920x1200 |
| BeforePresent color | 21 (A8R8G8B8) | 44 (B8G8R8A8_UNORM) | 5 (SHADER_READ_ONLY_OPTIMAL) | 0x17 | 1 | 1920x1200 |
| BeforePresent depth | 75 (D24S8) | 129 (D24_UNORM_S8_UINT) | 3 (DEPTH_STENCIL_ATTACHMENT_OPTIMAL) | 0x23 | 1 | 1920x1200 |

- All 96 native image descriptions: D3D GetDesc succeeded; no D3D multisampling; Vk flags 0, linear/optimal tiling field 0, one layer, one mip, depth 1.
- Native usage: color postscene 0x13 = transfer src/dst + color attachment. Depth 0x23 = transfer src/dst + depth/stencil attachment. **Neither has VK_IMAGE_USAGE_SAMPLED_BIT 0x4.** Present color 0x17 does have sampled usage.
- Thus PostScene Color and Depth have metadata allowing a transfer-source study but are *not directly sampleable Vulkan images*. An intermediate owned shader-sampled GPU image would be required unless image creation usage legitimately changes.
- Color format/identity transitions between post-scene and Present are consistent with an HDR-intermediate -> 8-bit output path; do not call that conversion verified without actual pixel capture.
- Depth *identity* stability is proven by the existing same_depth test, but depth *contents* may change after the stage sample.

## Mandatory next gate

Do **not** jump from descriptor success to immediate FSR3 dispatch. A by-value producer message with ordered UID does not guarantee GPU execution is at the same phase. The existing logs explicitly remain `stage_authenticated=0 world_verified=0 prehud_verified=0 depth_pixels_verified=0 gpu_lease=0 gpu_copy_submitted=0 sdk_dispatch=0`.

Next engineering priority: check whether Bridge can emit a distinct Host-executed command-stream boundary immediately after replaying the F7 producer milestone, with a proven GPU submission-order/lease and barrier protocol. Only then consider ONE offline single-frame, independently owned, transfer-copy snapshot for Color/Depth into a shader-sampleable resource, validating pixel content and cost before any FSR3 work. The copy must not simply read a currently bound image from an unrelated Host point.

No Studio Observer, DangoMusic, or full DXVK rebuild is necessary for this field result.
