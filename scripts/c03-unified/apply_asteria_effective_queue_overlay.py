#!/usr/bin/env python3
"""Exact-pinned Asteria Layer: report ACTIVE FFX queue, not mere availability.

IMPORTANT: The checked-in LDGF Asteria patch deliberately enables async
interpolation even with VK_COMPOSITION_MODE_GAME_QUEUE_FFX. The original
unpatched upstream SDK forced this combination onto GameQueue, but LDGF's
pinned SDK patch removes that restriction. This overlay intentionally does
NOT disable async: both the real FFX configuration and Layer source
consumer report must agree.
"""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "pinned-asteria")
if not root.is_dir():
    raise SystemExit("PINNED ASTERIA SOURCE MISSING")
runtime = root / "Runtime/FrameGeneration/Layer/FrameGenerationRuntime.h"
layer = root / "Runtime/FrameGeneration/Layer/AsteriaFrameGenerationLayer.cpp"
sdk = root / "Runtime/FrameGeneration/Port/sources/FrameInterpolationSwapchain/FrameInterpolationSwapchainVK.cpp"
for p in (runtime, layer, sdk):
    if not p.is_file():
        raise SystemExit(f"PINNED SOURCE MISSING {p}")

rs = runtime.read_text(encoding="utf-8")
ls = layer.read_text(encoding="utf-8")
ss = sdk.read_text(encoding="utf-8")

def require(s, needle, count, label):
    found = s.count(needle)
    if found != count:
        raise RuntimeError(f"EFFECTIVE_QUEUE_REFUSED {label}: expected={count} actual={found}")

# Check *post-LDGF-patch*, not the unpatched AMD SDK! The local patch
# explicitly removes upstream's no-async override for game composition.
require(rs, "fgInfo.compositionMode = VK_COMPOSITION_MODE_GAME_QUEUE_FFX;", 1,
        "composition policy")
require(rs, "config.allowAsyncWorkloads = state.asyncWorkloadsEnabled;", 1,
        "initial actual async configuration")
require(rs, "config.allowAsyncWorkloads = state.asyncWorkloadsActive;", 1,
        "frame actual async configuration")
require(rs, "state.asyncWorkloadsActive = state.asyncWorkloadsEnabled;", 2,
        "tracked async configuration")
require(ss, "Keep FSR on the requested", 1,
        "LDGF SDK explicit async override")
require(ss, "async-compute queue instead of serializing", 1,
        "LDGF SDK explicit async route")

# V1 is legacy availability-only diagnostics. V2 must report the actual
# configured SDK queue on this exact Acquire. If a future runtime opts
# out of async, it may report the game family, but the current Host native
# V2 gate still refuses no-async until explicitly certified.
old = """                compute = state->asyncComputeFamily;
                flags = state->asyncWorkloadsEnabled ? 1u : 0u;"""
new = """                // Exact V2 reports the FFX queue CONFIGURED for this
                // acquired frame, not just the existence of a spare
                // compute queue. The SDK's live queue identity is
                // independently checked when the native ready pair arms.
                flags = state->asyncWorkloadsActive ? 1u : 0u;
                compute = flags ? state->asyncComputeFamily : graphics;"""
require(ls, old, 1, "exact V2 wrong queue-role source")
ls = ls.replace(old, new)
layer.write_text(ls, encoding="utf-8", newline="")
print(
    "LDGF_C03_EFFECTIVE_FFX_QUEUE_PASS "
    "composition_game_queue=1 async_interpolation_actually_enabled=1 "
    "v2_reports_configured_queue_not_available_queue=1 "
    "device_v1_availability_unchanged=1 generated_present=0"
)
