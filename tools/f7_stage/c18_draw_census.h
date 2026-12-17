// SPDX-License-Identifier: MIT
#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
namespace ldgf_f7_draw {
enum class Verdict : std::size_t {not_ready, wrong_device, wrong_thread, no_stage, already_marked, state_query, blend_disabled, depth_enabled, viewport_shape, target_query, different_target, format_or_extent, candidate, count};
inline constexpr std::array names{"not_ready", "wrong_device", "wrong_thread", "no_stage", "already_marked", "state_query", "blend_disabled", "depth_enabled", "viewport_shape", "target_query", "different_target", "format_or_extent", "candidate"};
static_assert(names.size()==static_cast<std::size_t>(Verdict::count));
class Census {
 std::array<std::atomic<std::uint64_t>,names.size()> counts_{};
public:
 Verdict record(Verdict v,bool enabled) noexcept {
  if(enabled)counts_[static_cast<std::size_t>(v)].fetch_add(1,std::memory_order_relaxed);
  return v;
 }
 std::uint64_t read(std::size_t i) const noexcept {return counts_[i].load(std::memory_order_relaxed);}
};
}
