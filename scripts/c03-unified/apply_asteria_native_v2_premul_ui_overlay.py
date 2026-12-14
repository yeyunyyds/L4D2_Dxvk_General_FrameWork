#!/usr/bin/env python3
"""Pinned Asteria V2: explicit premultiplied UI -> actual FFX premul shader.

Must run after integration/fg/asteria-x64.patch and ready-ticket overlay.
Does not assert that any Host black/white UI is correct or format-ready.
The existing Host private output is FP16 and alpha uncertified; native
V2 still cannot be invoked on that output without a verified conversion.
"""
from pathlib import Path
import sys

root = Path(sys.argv[1] if len(sys.argv) > 1 else "pinned-asteria")
if not root.is_dir():
    raise SystemExit("PINNED_ASTERIA_UI_SOURCE_MISSING")

def edit(relative, replacements):
    p = root / relative
    data = p.read_text(encoding="utf-8")
    for label, old, new in replacements:
        count = data.count(old)
        if count != 1:
            raise RuntimeError(
                f"PINNED_NATIVE_UI_PREMUL_REFUSED {relative}:{label} count={count}"
            )
        data = data.replace(old, new)
    p.write_text(data, encoding="utf-8", newline="")
    print(f"LDGF_C03_NATIVE_UI_PREMUL_PATCH_OK {relative}")

edit("Runtime/FrameGeneration/Layer/AsteriaFrameInputApi.h", [
    ("ABI new V2 flag",
     "#define ASTERIA_FG_NO_UI_RESOURCES 32u",
     "#define ASTERIA_FG_NO_UI_RESOURCES 32u\n"
     "// A V2 RGBA8 UI overlay containing premultiplied RGB, not straight RGB.\n"
     "#define ASTERIA_FG_UI_PREMULTIPLIED 64u"),
])

edit("Runtime/FrameGeneration/Layer/FrameGenerationInputs.h", [
    ("per-frame GPU UI provenance",
     "    bool separateUi = false;\n    bool sceneOnly = false;",
     "    bool separateUi = false;\n"
     "    bool uiPremultiplied = false; // V2 explicit verified UI alpha encoding\n"
     "    bool sceneOnly = false;"),
])

edit("Runtime/FrameGeneration/Layer/FrameInputBridge.h", [
    ("native V2 allowed mask",
     "ASTERIA_FG_HISTORY_RESET | ASTERIA_FG_GPU_ORDERED | ASTERIA_FG_NO_UI_RESOURCES))",
     "ASTERIA_FG_HISTORY_RESET | ASTERIA_FG_GPU_ORDERED | ASTERIA_FG_NO_UI_RESOURCES |\n"
     "                             ASTERIA_FG_UI_PREMULTIPLIED))"),
    ("explicit per-frame UI alpha policy",
     "        if (sceneOnly ? (input.hudless_image || input.ui_image || input.hudless_format || input.ui_format) :",
     "        // V2's current native UI path consumes ONLY explicit RGBA8\n"
     "        // premultiplied UI. No silently assumed alpha encoding.\n"
     "        // Scene-only has no UI and must not claim premultiplied UI.\n"
     "        if (sceneOnly == bool(input.flags & ASTERIA_FG_UI_PREMULTIPLIED))\n"
     "            return ASTERIA_FG_INPUT_INVALID_ARGUMENT;\n"
     "        if (sceneOnly ? (input.hudless_image || input.ui_image || input.hudless_format || input.ui_format) :"),
    ("native V2 source alpha carried into FFX",
     "        frame->separateUi = !sceneOnly; frame->sceneOnly = sceneOnly;",
     "        frame->separateUi = !sceneOnly; frame->sceneOnly = sceneOnly;\n"
     "        frame->uiPremultiplied =\n"
     "            (input.flags & ASTERIA_FG_UI_PREMULTIPLIED) != 0;"),
])

edit("Runtime/FrameGeneration/Layer/FrameGenerationRuntime.h", [
    ("real FidelityFX UI premul flag",
     """    const uint32_t uiFlags = ui.resource
        ? uint32_t(FFX_UI_COMPOSITION_FLAG_ENABLE_INTERNAL_UI_DOUBLE_BUFFERING)
        : 0u;""",
     """    // The real FFX SDK has distinct straight and PREMULTIPLIED shader
    // pipelines. An RGBA8 UI source produced by black/white alpha replay
    // is premultiplied; never render it using straight-alpha sampling.
    // The field is carried from the EXACT native V2 Submit, not guessed.
    const uint32_t uiFlags = ui.resource
        ? uint32_t(FFX_UI_COMPOSITION_FLAG_ENABLE_INTERNAL_UI_DOUBLE_BUFFERING) |
          (configuredInput && configuredInput->uiPremultiplied
             ? uint32_t(FFX_UI_COMPOSITION_FLAG_USE_PREMUL_ALPHA) : 0u)
        : 0u;"""),
])
print("LDGF_C03_NATIVE_V2_PREMUL_UI_SOURCE_PASS "
      "explicit_v2_ui_alpha=1 scene_only_forbidden=1 "
      "real_sdk_premul_shader_selected=1 format_still_rgba8=1 "
      "host_ui_alpha_certified=0 native_submit=0 generated_present=0")
