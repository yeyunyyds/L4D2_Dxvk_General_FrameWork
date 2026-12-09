// SPDX-License-Identifier: MIT
#pragma once
#include <chrono>
#include <cstdint>
#include <cmath>

// AfterPresent timestamps are monotonic *Host-observed* cadence, not an
// engine-authoritative presentation timestamp. Never invent 60 FPS when the
// second accepted primary Present is delayed, reordered, or from a new view.
namespace ldgf_fsr_cadence {
using Clock=std::chrono::steady_clock;
struct Sample {
 bool adjacent=false;
 float milliseconds=0.f;
};
class Tracker {
 uint32_t generation_=0,view_=0;
 uint64_t ticket_=0;
 Clock::time_point time_{};
 bool have_=false;
public:
 void reset() noexcept {have_=false;generation_=view_=0;ticket_=0;time_={};}
 Sample observe(uint32_t generation,uint32_t view,uint64_t ticket,
                bool accepted,Clock::time_point now) noexcept {
  Sample result{};
  if(!accepted||!generation||!view||!ticket){
   reset();return result;
  }
  if(have_&&generation==generation_&&view==view_+1&&ticket>ticket_&&now>time_){
   const auto ms=std::chrono::duration<double,std::milli>(now-time_).count();
   if(std::isfinite(ms)&&ms>=4.0&&ms<=250.0){
    result.adjacent=true;
    result.milliseconds=static_cast<float>(ms);
   }
  }
  // Keep the most recent accepted stamp; an invalid interval can never
  // silently reuse an earlier frame's elapsed time.
  generation_=generation;view_=view;ticket_=ticket;time_=now;have_=true;
  return result;
 }
};
} // namespace ldgf_fsr_cadence
