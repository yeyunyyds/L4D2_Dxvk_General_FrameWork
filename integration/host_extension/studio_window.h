// SPDX-License-Identifier: MIT
#pragma once
#include "studio_draw_wire.h"
#include <atomic>
namespace ldgf_bridge {
// Sample at most one candidate from a view. Other poses still travel
// normally. On concurrent claims skip instead of retrying on the draw path.
struct StudioViewBudget {
 std::atomic<uint32_t> high{0},attempts{0};
 bool take(uint32_t view) noexcept {
  auto prior=high.load(std::memory_order_relaxed);
  if(view<=prior||attempts.load(std::memory_order_relaxed)>=8||
     !high.compare_exchange_strong(prior,view,std::memory_order_relaxed))return false;
  return attempts.fetch_add(1,std::memory_order_relaxed)<8;
 }
};
// Private single-call boundary. The payload repeats the validated StudioDraw.
// These messages never authorize reading or retaining a borrowed resource.
constexpr uint32_t StudioBegin120=0x4c440120u,StudioEnd120=0x4c440121u;
}
