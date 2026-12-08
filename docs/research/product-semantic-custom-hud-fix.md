# Repair a pre-existing custom FG HUD snapshot wiring defect

515a356b CI 47973719810 built old embedded-SPIR-V, source-specialized,
and direct variants. All three failed frame 1 after the same real Vulkan
rejection: excessive_foreground_coverage, 230400 foreground pixels out of
230400, original_restored=true. The pixel oracle was measuring the original
fallback as though a generated midpoint had been presented.

The existing custom FG marked HUD source bit 2 when uiCopied but never
transferred its D3D pre-HUD hudSnapshot into ResidentFg::CurrentUi.
Only the provider branch updated CurrentUi. The zero-cleared resident
image then differed from the populated CurrentFinal image essentially
everywhere: this explains a whole-screen false HUD in the legacy path
without invoking the new direct-camera algorithm.

On custom FG only, copy the already-owned valid hudSnapshot into the
already-allocated CurrentUi before generation, alongside CurrentFinal.
Fail closed if required HUD snapshot is absent. The provider/FSR paths,
legacy shader, mask rejection, and viewport/native stage gates remain
unchanged. This adds an existing interop copy/restore and potential
extra waits, not a speed optimization. Distinguish near-color/near-depth/
HUD/reprojection contributions in existing rejection logs, without new
per-pixel readback or GPU statistics.

Rerun the same exact legacy, source and direct backbuffer oracles. Do not
promote until actual frame generation, original Present count, UI/near
protection and Reset are verified. No new hooks, images, output package
or FSR3 changes. B580/game not tested by this CI.
