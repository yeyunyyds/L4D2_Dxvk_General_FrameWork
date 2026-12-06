# Source semantic FG — foundation (S0)
Status: independent coordinator implementation and tests only. No live Source hook or new GPU velocity path enabled. Existing FSR3 provider remains unchanged.
## Architecture decision
Use existing LDB device command ordering and Host Vulkan input leases. Source-side semantics identify main view and snapshot boundaries; never send game pointers or full images across IPC. Treat candidate addresses as unverified until independently matched against installed DLL hashes, instruction boundaries, ABI, call coverage and render-thread behavior. No third-party leaked implementation is included.
- One authoritative real-frame key: device, generation, native render frame. Present attempts and generated frames are separate.
- Phase sequence: main camera -> world depth snapshot -> HUD-less scene snapshot -> native pre-Present -> native result. Viewmodel/HUD sub-markers will be added when their exact ordered boundaries are observed. Extra main views are rejected, not conflated with auxiliary views.
- The coordinator selects native / warmup / interpolate, and only commits history after retained GPU inputs AND successful native Present. Invalid identity, order, camera, resource, cut, gap, or reset must not reuse stale history.
- CPU-side metadata only; GPU texture and fence ownership remain in the existing InputRing / provider. No cross-thread TLS identity assumption. The coordinator is intentionally single-owner, not a multi-producer queue.
- Resource IDs are verified snapshot tokens, not original reusable surface addresses. The adapter must independently verify format, encoding, viewport, samples, lifetime and fence. No wire ABI yet; explicit fixed-width versioned serialization in the next commit.
## Fast path
1. Establish ordered marker transport on the pinned Bridge and validate with disabled output / observer only. Explicitly map Source frame to Present; do not assume UID or WSI frame ID equivalence. Reset/discard if unsupported, including unknown multi-view or MSAA. Keep old FG untouched outside opt-in.
2. Read main-view matrices already produced by game; compare with existing CTAB reconstruction. Capture world depth before viewmodel or auxiliary clears and scene after postprocessing before HUD. Compare exact images and frame IDs; no new GPU waits.
3. Record real rendered instance identity and owned palette at validated Studio consumer boundaries, covering single and batch paths. No per-draw GetRenderContext, no CPU posed vertex rebuild. Use existing RT bind-pose/weights resource ideas only, not its full replay pipeline.
4. Reuse resident geometry, compute current/previous positions on GPU, rasterize current-visible object velocities with depth tests; static world reprojection remains baseline. Use current-to-previous pixel convention. Missing palette/geometry/LOD change/occlusion uses existing conservative protection, not zero-as-valid motion.
5. Feed verified depth/motion/color to existing FSR3 provider; keep HUD/weapon exact-pixel fallback until parity. Do not migrate OptiScaler or RT until input quality is measured.
## Acceptance
- Foundation tests: first frame, adjacent/gap, wrong key, wrong order, missing data, invalid matrix, failed Present, lost GPU input, resize, generation, cut, duplicate Present, reset and long sequence.
- Live gates: exact frame and sequence agreement, camera residual, depth reconstruction, screenshot comparison; native output identical with semantics disabled; 30-minute stable game test including map changes, Alt-Tab, spectator/freecamera, weapon switches and mods.
- Proposed budgets (not measured): P95 semantic CPU <=0.5 ms/frame, added GPU velocity <=2 ms/frame at 1080p. No new per-draw waits, no per-frame CPU vertex reconstruction, no full image IPC. If missed, reduce coverage and retain fallback before expanding.
- Deployment: opt-in research branch only; no release, no main modification. Unknown runtime ABI remains a blocker for real-game integration.
