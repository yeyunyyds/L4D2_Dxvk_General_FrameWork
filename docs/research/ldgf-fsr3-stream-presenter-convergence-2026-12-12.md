# LDGF FSR3: continuous real SDK output + Asteria native Presenter convergence
Research branch `research/ldgf-fsr3-stream-abi`. December 12, 2026 UTC.

## Current verified game facts, not assumptions

The latest F7 integrated field log `LDGFHost(20261212-055132).log`
proved real game inputs, official FFX OF+FI dispatch 2/2, sparse output
RGB nonzero, sampled full-resolution private alpha compose RGB match
1600/1600, opaque alpha 1600/1600, and safe GPU owner retirement 2→0.
It also recorded (a) a diagnostic synthetic 16.6667 ms FFX frame
interval, (b) SDK output only later in a primary Present consumer window,
and (c) `generated_present=0`. It does not prove actual live FG, HUD
boundary or a frame rate uplift. No additional game test should be
requested merely for these already passed items.

## Implemented in this branch

1. **Continuous native official SDK ABI**:
   `tools/ldgf_fsr_stream_api.h` and new
   `LdgfFsrGetSceneStreamInterface` export use a caller-owned
   VkImage per frame (GENERAL layout, RGBA8 and STORAGE/SAMPLED/TRANSFER
   usage) and an explicit source generation, source serial and measured
   `frameTimeMs`. Frame IDs must be monotonic. Discontinuities require
   explicit `resetHistory`; changing generation requires a new SDK
   context. The previous `LdgfFsrGetSceneInterface` two-frame API is
   unchanged and cannot be mixed into a streaming context.
2. **Six-plus-one Vulkan-native SDK frames with validation**:
   `tools/fsr_stream_backend_vulkan_smoke.cpp` executes a sequence of
   genuine FidelityFX optical-flow/frame-interpolation GPU Dispatches
   into distinct caller-owned RGBA8 output images. Outputs remain valid
   after all later SDK Dispatches; a final GPU copy samples all outputs.
   Invalid aliased output, source serial gaps without reset, and
   generation mismatch are rejected. A seventh frame tests a valid
   explicit history reset after a dropped source serial. The first
   six-frame run passed with 0 Vulkan errors and a valid signed
   Windows x64 stream-export DLL; the additional reset test has its
   own later CI run and must not be presented as passed before that run
   completes.
3. **GPU/PRESENT ownership**:
   `fsr_live_handoff.h` retains three independent slots with separate
   producer GPU completion and presenter retirement timeline values.
   Stale tickets and incomplete GPU work never authorize reuse.
   Generation changes during outstanding GPU work cause fail-closed
   quarantine rather than unsafe deletion. This contract has passed
   offline C++ regression.
4. **Native Presenter ABI reconciliation**:
   `fsr_asteria_v2_ticket.h` mirrors the ACTUAL pinned Asteria
   FrameInputTicketV1 (72 bytes) and FrameInputSubmissionV2 (256 bytes)
   layouts. It verifies registered swapchain/device/generation/viewport,
   acquire ID and frame identity, explicit GPU queue and lease callbacks,
   scene R32F depth, RG16F/RG32F motion, HUD-less color and UI overlay
   when present. ABI/identity regressions pass standalone CI.

## Critical architecture distinction

`AsteriaSubmitFrameInputsV2` consumes **source images** and runs
Asteria's OWN official FidelityFX frame interpolation/replacement
swapchain. It is NOT an API that accepts the private generated outputs
from `LdgfFsrGetSceneStreamInterface`.

There must be only ONE authoritative interpolation + display engine:

- **Preferred real-time display**: use the pinned Asteria x64 native
  replacement-swapchain Presenter, supply it verified, continuous
  in-game scene/depth/motion/HUD resources, and let Asteria run FFX.
  Reuse its actual Acquire/lease/release/cadence implementation.
- **Alternative private research compute**: run the new continuous
  SDK ABI into private per-frame VkImages for native testing or other
  rendering uses. To display THESE directly through Asteria would
  require a new Presenter-generated-output submission ABI and
  corresponding lifecycle/queue-swapchain changes. Do not secretly
  run both official interpolation backends in the same game.
- **Not an option**: attach an opaque SDK VkImage to a game swapchain
  without authenticated native Acquire, HUD protection and lifetime
  guarantees.

The former LDB `LdbFgFrameTicketV1` is 40 bytes and does NOT have the
same layout as Asteria's 72-byte ticket. This branch has distinct,
explicit pure adapters instead of miscasting the ABIs.

## Remaining concrete work before the NEXT combined field run

A. Make the post-scene F7 producer continuous (currently a deliberately
bounded 3-snapshot / 24-receipt research run); provide frame-accurate
source/generation and scene geometry semantics. Avoid GPU copies or
readbacks in the hot loop. Reset SDK/Asteria history on scene gaps.

B. Connect an actual *authenticated* Asteria query/submit callback
pair to the Host; confirm current Vulkan device, acquire ticket and
the present-capable queue family. Implement the real lease release
callback tied to Asteria interpolation completion, never a guessed
Host timestamp. Existing model-level three-slot tests do not
replace a real callback path.

C. Produce true HUD-less color and overlay images and validate the
world/HUD stage. A private opaque-alpha FFX image is insufficient.
Final tone mapping and dynamic-object motion remain uncertified.
The CPU gate `fsr_integrated_gate.h` refuses all unsafe Present cases.

D. Once A/B/C pass CI and are connected behind explicit opt-in,
build ONE research ZIP: stable LDB unchanged, one Host+F7+one
Asteria-provider/official SDK path, native queue and lifecycle
diagnostics, world/HUD view probes, timing and fallback. ONE offline
user test should exercise image correctness and native generated
Present (if independently authorized). Any unmet gate stays on the
original game's Presenter and still records its reason.

Do not re-run the old one-shot 2-frame FFX probe or do separate
alpha-only, quality-only, or SDK-context-creation game tests. CI must
handle synthetic stream, reset, image owners, forged tickets, buffer
barriers and exception paths first.

## CI status update (native Vulkan and ABI)

- [Official FFX stream SDK CI run 48939986340](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48939986340) **success**:
  `FSR3_NATIVE_STREAM_PASS input_frames=7 distinct_outputs=7
  history_reset_after_gap=1 retained_until_last_dispatch=1
  gpu_submission_fences=7 bytes_readback=1792
  validation_errors=0 generated_present=0`. Legacy two-frame
  SDK scene smoke also passes. The Windows x64 DLL exposes both old
  scene/trial ABI exports and the new stream ABI.
- [Asteria/stream handoff CI run 48940203815](https://github.com/yeyunyyds/L4D2_Dxvk_General_FrameWork/actions/runs/48940203815) **success**:
  actual pinned Asteria 72-byte ticket and 256-byte V2 submission
  ABI, mock Layer Query/Submit, asynchronous retain/release callbacks,
  real callback-driven outstanding owner count, independently fenced
  output lease, reset quarantine and all twelve display gate regressions.
  The counter is shared-owned so a delayed Layer callback cannot
  dereference a destroyed Provider counter.

### Specific compatibility work required next

The verified real-game F7 private depth and camera-motion input images
currently use Vulkan `GENERAL` layout. The pinned Asteria V2
submission requires `ASTERIA_FG_LAYOUT_SHADER_READ_ONLY`; it does NOT
accept these raw F7 output layouts unchanged. The direct FFX stream
accepts `GENERAL` depth/motion instead. The provider route must own
and validate a layout transition for **leased private images** after
all prior GPU readers retire, then submit only with a real Layer Acquire
ticket and proper queue ordering. It must preserve the source owner
until the Asteria release callback. Asteria's `NO_UI_RESOURCES`
option does not by itself prove that HUD is separated or that generated
frames will be visually correct.

None of these offline tests claims a live Asteria module is present in
L4D2 or that generated Presents already occur. No new field build is
issued until the upstream Vulkan Layer/Host source and HUD phase
integration are jointly tested in CI.
