// SPDX-License-Identifier: MIT
#pragma once
#include "studio_draw_wire.h"
namespace ldgf_bridge {
// Private single-call boundary. The payload repeats the validated StudioDraw.
// These messages never authorize reading or retaining a borrowed resource.
constexpr uint32_t StudioBegin120=0x4c440120u,StudioEnd120=0x4c440121u;
}
