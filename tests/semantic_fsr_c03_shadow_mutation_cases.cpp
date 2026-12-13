// SPDX-License-Identifier: MIT
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_c03_shadow_mutation_gate.h"
#include <cassert>
using namespace ldgf_c03_shadow_mutation;
int main(){
 Guard g{};
 assert(!g.active()&&!g.canSeal());
 assert(!g.observe(Reason::Clear));
 g.arm(3,65538);
 assert(g.active()&&g.canSeal());
 assert(!g.status().noUnobservedSideEffectsCertified);
 g.close();
 assert(!g.active()&&!g.observe(Reason::ColorFill));
 const Reason hazards[]={
  Reason::Clear,Reason::StretchRect,Reason::ColorFill,
  Reason::SetRenderTarget,Reason::SetViewport,
  Reason::SetDepthStencil,Reason::QueryIssue,Reason::UnsupportedDraw
 };
 for(const auto hazard:hazards){
  g.arm(4,65540);
  assert(g.active()&&g.canSeal());
  assert(g.observe(hazard));
  assert(!g.active()&&!g.canSeal());
  assert(g.status().last==hazard&&g.status().refused==1);
  assert(g.observe(Reason::Clear));
  assert(g.status().refused==1&&g.status().observed==2);
  g.close();assert(!g.active());
 }
 g.reset();
 assert(!g.status().generation&&!g.status().serial);
 g.arm(0,10);assert(!g.active());
 g.arm(3,0);assert(!g.active());
 g.arm(1,11);
 assert(!g.observe(Reason::None)&&g.active()&&g.canSeal());
 return 0;
}
