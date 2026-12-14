#!/usr/bin/env python3
"""Exact-pinned Asteria Layer source overlay: report the actual FFX consumer queue.

The native V2 exact consumer contract must describe the interpolation queue
that the SDK ACTUALLY uses, not a spare async-compute queue that merely exists.

This pinned integration configures VK_COMPOSITION_MODE_GAME_QUEUE_FFX and
sets config.allowAsyncWorkloads=false on both the initial configuration and
every frame. The SDK therefore routes interpolation onto the game queue.
No live game test, GPU source certification or native FFX Submit is implied.
"""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "pinned-asteria")
if not root.is_dir():
    raise SystemExit("PINNED ASTERIA SOURCE MISSING")

runtime = root / "Runtime/FrameGeneration/Layer/FrameGenerationRuntime.h"
layer = root / "Runtime/FrameGeneration/Layer/AsteriaFrameGenerationLayer.cpp"
for p in (runtime, layer):
    if not p.is_file():
        raise SystemExit(f"PINNED SOURCE MISSING {p}")

rs = runtime.read_text(encoding="utf-8")
ls = layer.read_text(encoding="utf-8")

# The integration's default FFX policy is game-queue composition with
# synchronous FFX interpolation. If either upstream site changes, refuse
# the entire transformation rather than misreport which queue reads input.
allow = "config.allowAsyncWorkloads = false;"
if rs.count(allow) != 2:
    raise RuntimeError(
        f"EFFECTIVE_QUEUE_REFUSED configured FFX policy count={rs.count(allow)}"
    )
game = "fgInfo.compositionMode = VK_COMPOSITION_MODE_GAME_QUEUE_FFX;"
if rs.count(game) != 1:
    raise RuntimeError(
        f"EFFECTIVE_QUEUE_REFUSED native composition policy count={rs.count(game)}"
    )

def replace_once(s, old, new, label):
    n = s.count(old)
    if n != 1:
        raise RuntimeError(f"EFFECTIVE_QUEUE_REFUSED {label} count={n}")
    return s.replace(old, new)

# The original integration filled this field with queue AVAILABILITY, which
# is wrong when the SDK has enabled the game queue for interpolation.
rs = replace_once(
    rs,
    "state.asyncWorkloadsActive = state.asyncWorkloadsEnabled;",
    """// Availability is NOT the same as a real SDK interpolation submit.
    // This Layer always configures allowAsyncWorkloads=false, so the actual
    // SDK interpolation queue is the game queue, even if an async queue
    // physically exists. Never fabricate an async consumer for native V2.
    state.asyncWorkloadsActive = false;""",
    "actual active SDK interpolation queue state",
)

# V1 is device-wide diagnostics and preserves its availability semantics.
# V2 is exact-swapchain/Acquire-scoped and MUST report actual SDK queue
# usage. Do not claim a second independent consumer in this configuration.
ls = replace_once(
    ls,
    """                compute = state->asyncComputeFamily;
                flags = state->asyncWorkloadsEnabled ? 1u : 0u;""",
    """                // Unlike the V1 device-wide availability probe,
                // exact V2 reports the GPU queue *actually used by FFX*.
                // The pinned runtime chooses GameQueue composition and
                // allowAsyncWorkloads=false, so the interpolation wait
                // executes on graphics even if a spare async queue exists.
                flags = state->asyncWorkloadsActive ? 1u : 0u;
                compute = flags ? state->asyncComputeFamily : graphics;""",
    "exact acquired V2 effective FFX consumer family",
)
runtime.write_text(rs, encoding="utf-8", newline="")
layer.write_text(ls, encoding="utf-8", newline="")
print(
    "LDGF_C03_EFFECTIVE_FFX_QUEUE_PASS "
    "composition_game_queue=1 async_available_not_active=1 "
    "exact_v2_interpolation_family_is_actual_game=1 "
    "device_v1_availability_unchanged=1 native_submit=0 generated_present=0"
)
