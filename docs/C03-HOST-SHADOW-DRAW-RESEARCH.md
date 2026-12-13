# C03 native Host black/white Draw shadow prototype

**Status:** research only, disabled at build and runtime by default. No
generated Present, no FFX SDK use, no separately compositable HUD Alpha
certification, no engine code or private engine offsets.

## Real data path

1. The x86 F7 producer emits a serial-matched Type8 stage and subsequently
   Type10 before the first fullscreen alpha-blended backbuffer Draw candidate.
2. The x64 Host's existing Type10 gate binds the candidate to the actual
   Type8 Host UID. Only after that gate and a real D3D9 pre-draw StretchRect
   copy are accepted does the native four-method Draw hook arm.
3. The real Host D3D9 device receives DrawPrimitive,
   DrawIndexedPrimitive, DrawPrimitiveUP or DrawIndexedPrimitiveUP.
   For each compatible screen-alpha draw, the Host:
   - preserves RT0 and viewport, and confirms RT0 == actual backbuffer;
   - requires ordinary additive SRC_ALPHA/ONE + INV_SRC_ALPHA blending;
   - rejects extra MRTs, depth, stencil, separate alpha, sRGB, scissor and
     multisampling;
   - creates independent RTs, clears one black and the other white;
   - invokes the exact original trampoline on the black and white private
     RTs, then restores RT0/viewport;
   - invokes the original application draw exactly once.
4. `BeforePresent` closes the candidate against the actual F7 stage window.
   Only the matching successful original `AfterPresent` can retain the pair.
5. An independent three-slot DXVK `beginColorPairAsync` GPU copy borrows the
   real D3D9 shadow surfaces, submits private VkImage copies and a return
   marker, polls **both** fences, and releases the borrowed sources.
6. This research branch currently retires the private Vulkan copies after
   fence/identity verification. It does **not yet** submit them into a
   three-image alpha converter with an independent generated-scene input.

### Necessary future qualification

Even if GPU copies are complete and black/white look different, this does
**not** prove a complete independent HUD layer. In particular, active
occlusion queries may count the extra shadow draws, texture feedback may
depend on render targets, non-Draw operations (such as Clear/StretchRect)
are not replayed, and the first alpha draw may not be the first true UI
command. The existing strict black/white provenance contract therefore
**continues to deny** FFX/Layer output admission. No live game smoke yet.

## Opt-in requirements for ONE combined field test later

This is not a request for a separate game run. Future unified test packaging
should combine all mainline F7/C03 experiments into a single launch and log
collector. Build with `LDGF_HOST_C03_SHADOW_DRAW=ON` and the parent
F7 phase/GPU-snapshot flags. The runtime knobs must be intentionally set:

- x86 environment: `LDGF_F7_CONTINUOUS=1`, `LDGF_F7_PREHUD=1`.
- x64 hostplugin.ini: `F7ContinuousWire=1`, `F7PreHudCapture=1`,
  `F7ShadowDraw=1` (default is **0**).
- Do not enable this on a baseline or production player installation:
  GPU shadow draws are real additional Draw calls, not passive observation.

For a conclusive combined trace, check that both processes agree on source
epoch/serial, that native Hook installation is `installed=1` (the DLL
loader harness intentionally uses an invalid device pointer and must return
`installed=0` without crashing), that shadow draw count is positive and
matches both passes, and that private-source copy & return marker fences
complete. The original presentation should remain unmodified; on any failed
restore, the pilot returns device-lost rather than issuing a game Draw
against an unverified render target.

Build-only CI does not prove real-game draw ordering, shader feedback
independence, original image correctness or impact on frame time.
