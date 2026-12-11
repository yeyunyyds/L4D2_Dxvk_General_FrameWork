# F7 private D24 pixel-content gate

The prior experiment successfully copied one HDR Color + D24 depth pair
from the standalone LDGF x86 F7 producer into owned Vulkan images and
restored DXVK sources (single-shot 3.348ms, not a per-frame benchmark).
An image handle and a GPU fence are not enough to prove nontrivial depth.

New opt-in path records 25 non-overlapping 8x8 tiles, evenly distributed
over the image interior (1,600 pixels x 4 bytes = 6,400 bytes), from the
**private copied D24 depth image**, not from the D3D9 game surface.
The tile transfer is recorded in the same one-off Vulkan command
buffer after the existing image copy, with transfer write-to-read
barriers, an image-to-buffer copy, transfer-to-host visibility,
private image layout restoration, and the existing GPU fence.
Only HOST_VISIBLE | HOST_COHERENT staging is allowed; missing
capabilities cause explicit refusal. No second GPU submission,
shader compilation or repeated per-frame readback is introduced.

The D24 depth aspect is packed with depth in the low 24 bits of each
32-bit word (upper eight undefined). Report min/max, zero/full/mid counts,
varied tile count, quantization bucket count, and nonflat/nontrivial
diagnostics. Do **not** claim the copied pixel contents are definitely
world depth, stable across frames, or ready for motion estimation.
A uniform readback could be a real flat/sky region or incorrect stage;
later visual or multi-frame validation may be needed.

The x86 producer, DangoMusic, Bridge, DXVK and existing renderer
hooks are unchanged. Build exactly one x64 Host and the small portable
D24 statistics unit test. Ship direct-extract LDGF-only ZIP.
