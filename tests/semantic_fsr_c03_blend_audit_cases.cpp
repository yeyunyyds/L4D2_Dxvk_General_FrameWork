// SPDX-License-Identifier: MIT
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/f7_stage/f7_alpha_blend_audit.h"
#include <cassert>
using namespace ldgf_c03_blend_audit;
int main(){
 Probe a;State s{};
 auto none=a.close();
 assert(!none.serial&&!none.draws&&!none.allTailDrawsEligible);
 a.start(4,90001);
 s.queryComplete=s.sameBackbuffer=s.blend=true;
 s.src=ldgf_c03_blackwhite::BlendSrcAlpha;
 s.dst=ldgf_c03_blackwhite::BlendInvSrcAlpha;
 s.op=ldgf_c03_blackwhite::BlendAdd;
 s.writeMask=ldgf_c03_blackwhite::AllChannels;
 for(unsigned i=0;i<42;++i)a.observe(s);
 auto c=a.close();
 assert(c.serial==90001&&c.epoch==4&&c.draws==42&&
        c.compatible==42&&!c.unsafe&&c.allTailDrawsEligible);
 s.src=7;a.observe(s);
 c=a.close();
 assert(c.draws==43&&c.unsafe==1&&!c.allTailDrawsEligible);
 a.start(4,90002);s.src=ldgf_c03_blackwhite::BlendSrcAlpha;
 s.srgb=true;a.observe(s);
 assert(a.close().unsafe==1);
 a.start(4,90003);s.srgb=false;s.sameBackbuffer=false;
 a.observe(s);assert(!a.close().allTailDrawsEligible);
 a.start(4,90004);s.sameBackbuffer=true;
 for(unsigned i=0;i<MaxDrawsPerFrame+17;++i)a.observe(s);
 c=a.close();
 assert(c.overflow&&c.draws==MaxDrawsPerFrame&&
        !c.allTailDrawsEligible);
 a.invalidate();
 assert(!a.close().serial);
 return 0;
}
