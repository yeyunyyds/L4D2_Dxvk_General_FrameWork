# Source-rebuildable GF pipeline: remove fixed instruction offsets

e4986a9 passed CI 47967548353: actual ResidentFg caller syntax compiled with
candidate off/on. No live dispatch evidence from that seam. The original
frame_generate_spirv.h is immutable: old runtime patches two pinned instruction
offsets for lower-screen fallback and provider-only neighbor dilation.

Source shader now uses Vulkan specialization constants IDs 0 (float lower
screen boundary) and 1 (uint provider-only dilation). Default 0.28 and 1.
Dilation=0 skips only providerDynamic neighbor checks, equivalent to the
legacy repeated zero offsets. ForegroundEdge, temporalChange, all other
protection thresholds and descriptors are untouched. The opt-in build macro
LDGF_RESIDENT_SOURCE_SHADER selects a generated header instead of the
old embedded module, passes specialization at initial pipeline creation
and hot reload, and clears specialization for the independent quality shader.
No change to the baseline runtime build or release assets. No FSR3 changes.

CI compiles three actual caller configurations and executes full legacy and
source-specialized generation SPIR-V against the same 37x19 synthetic
snapshot resources: 3 boundaries x 2 dilation settings x provider/custom
x 2 flag combinations. Compare exact generated, classification, depth,
motion bytes and per-group quality counters. This is a real Vulkan test
of the existing project shader, not an installed game validation.
The fixture uses sampled R32F for depth and 8-bit colors; does not cover
HDR rounding, all camera transforms, live descriptor lifetimes or native
phase correspondence. No claim of parity until CI completes.
The private Camera Core candidate remains optional, not consumed. No
extra runtime resource required by the source specialization change.
Once parity passes, a source-built resident variant can fuse verified
camera math into the existing shader without binary patching. No new
hooks, Observer, Host, bridge, or downloadable packages.
