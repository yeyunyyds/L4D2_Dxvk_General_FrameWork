// SPDX-License-Identifier: MIT
#pragma once
// CPU-only render-state feasibility audit for a FUTURE black/white
// shadow UI replay. Does not duplicate draws or authorize UI alpha.
// All state comes from generic D3D9 Draw* render-state observations;
// it never exports engine structures, camera offsets, or game pointers.
#include "../host_extension/fsr_c03_blackwhite_contract.h"
#include <cstdint>
namespace ldgf_c03_blend_audit {
inline constexpr std::uint32_t MaxDrawsPerFrame=512;
struct State{
 std::uint32_t src=0,dst=0,op=0,writeMask=0;
 bool blend=false,depth=false,stencil=false;
 bool separateAlpha=false,srgb=false,feedbackUnknown=true;
 bool sameBackbuffer=false,queryComplete=false;
};
struct Counts{
 std::uint32_t epoch=0,draws=0,compatible=0,unsafe=0;
 std::uint64_t serial=0;
 bool overflow=false,allTailDrawsEligible=false;
};
class Probe{
 Counts c_{};
public:
 void start(std::uint32_t epoch,std::uint64_t serial)noexcept{
  c_={};c_.epoch=epoch;c_.serial=serial;
 }
 void invalidate()noexcept{c_={};}
 void observe(const State& s)noexcept{
  if(!c_.epoch||!c_.serial)return;
  if(c_.draws>=MaxDrawsPerFrame){
   c_.overflow=true;return;
  }
  ++c_.draws;
  const bool blend=s.queryComplete&&s.sameBackbuffer&&
    s.blend&&!s.depth&&!s.stencil&&!s.separateAlpha&&!s.srgb&&
    s.op==ldgf_c03_blackwhite::BlendAdd&&
    s.dst==ldgf_c03_blackwhite::BlendInvSrcAlpha&&
    (s.src==ldgf_c03_blackwhite::BlendSrcAlpha||
     s.src==ldgf_c03_blackwhite::BlendOne)&&
    s.writeMask==ldgf_c03_blackwhite::AllChannels;
  if(blend)++c_.compatible;
  else ++c_.unsafe;
 }
 Counts close()const noexcept{
  auto out=c_;
  out.allTailDrawsEligible=out.draws&&
    out.compatible==out.draws&&!out.overflow;
  // Even allTailDrawsEligible is only a blend-state HEURISTIC: there
  // are no matching black/white actual replays or certified feedback.
  return out;
 }
};
} // namespace ldgf_c03_blend_audit
