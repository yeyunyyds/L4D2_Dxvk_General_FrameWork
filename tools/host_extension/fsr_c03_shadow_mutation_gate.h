// SPDX-License-Identifier: MIT
#pragma once
// Source-only, bounded render-target hazard contract for the real x64
// D3D9 black/white Draw shadow pilot. Observes ORIGINAL non-Draw calls.
// Never changes game arguments, ordering, or return values.
// Excludes no unobserved texture feedback, occlusion query, or GPU effect.
#include <cstdint>
namespace ldgf_c03_shadow_mutation {
enum class Reason:std::uint8_t {
 None, Clear, StretchRect, ColorFill, SetRenderTarget,
 SetViewport, SetDepthStencil, QueryIssue, UnsupportedDraw
};
// D3D9 Clear bits: only Z and/or stencil cannot write a color target.
// Each subsequent replay Draw still has to prove both tests are disabled.
constexpr bool depthOnly(std::uint32_t flags)noexcept{
 return flags!=0u&&(flags&~6u)==0u;
}
struct Status {
 std::uint32_t clearFlags=0,depthClears=0,draws=0,refusalStage=0;
 std::uint64_t serial=0;
 std::uint32_t generation=0;
 std::uint32_t observed=0,refused=0;
 Reason last=Reason::None;
 bool recording=false,blocked=false;
 bool noUnobservedSideEffectsCertified=false;
};
class Guard {
 Status s_{};
public:
 void arm(std::uint32_t generation,std::uint64_t serial)noexcept{
  s_={};s_.generation=generation;s_.serial=serial;
  s_.recording=generation&&serial;
 }
 bool active()const noexcept{return s_.recording&&!s_.blocked;}
 bool observe(Reason r)noexcept{
  if(!s_.recording||r==Reason::None)return false;
  ++s_.observed;
  if(!s_.blocked){s_.blocked=true;s_.last=r;++s_.refused;}
  // Never certify *unobserved* state. Blocking one visible call
  // invalidates this whole candidate regardless of which surface
  // was modified. Conservative by design.
  return true;
 }
 void clearInfo(std::uint32_t flags,bool accepted)noexcept{
  s_.clearFlags=flags;
  if(accepted)++s_.depthClears;
 }
 void drawResult(std::uint32_t why)noexcept{
  if(why)s_.refusalStage=why;else ++s_.draws;
 }
 bool canSeal()const noexcept{
  return s_.recording&&!s_.blocked&&s_.serial&&s_.generation;
 }
 void close()noexcept{s_.recording=false;}
 void reset()noexcept{s_={};}
 Status status()const noexcept{return s_;}
};
} // namespace ldgf_c03_shadow_mutation
