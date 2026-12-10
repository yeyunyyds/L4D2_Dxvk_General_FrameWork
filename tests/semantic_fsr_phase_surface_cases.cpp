// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_phase_surface_probe.h"
#include <cassert>
using namespace ldgf_phase_surface;
static Pair pair(uint64_t color=11,uint64_t depth=22,
                 uint32_t cw=320,uint32_t dh=192){
 Pair s{};
 s.color={color,44,1,cw,192,true};
 s.depth={depth,129,2,cw,dh,true};
 return s;
}
int main(){
 Gate t;
 assert(t.depth(1,7,71,72,pair()));
 auto h=t.hud(1,7,71,73,pair());
 assert(h.sampled&&h.complete&&h.ordered);
 assert(h.sameColor&&h.sameDepth&&h.sameExtent&&h.sameFormats&&h.sameLayouts);
 assert(!h.worldRenderVerified&&!h.preHudVerified&&!h.depthPixelsVerified);
 assert(!h.gpuLease&&!h.fsr3Dispatch);
 auto p=t.present(1,7,107,pair());
 assert(p.sampled&&p.complete&&p.sameColor&&p.sameDepth);
 assert(t.samples()==3&&t.complete()==1&&t.invalid()==0);
 // A HUD render target switch is observable but never certified.
 assert(t.depth(1,8,72,81,pair()));
 h=t.hud(1,8,72,82,pair(33));
 assert(h.complete&&!h.sameColor&&h.sameDepth);
 p=t.present(1,8,108,pair(44,55));
 assert(p.complete&&!p.sameColor&&!p.sameDepth);
 // Changing the depth attachment is also observable, not provably HUD.
 assert(t.depth(1,9,73,91,pair()));
 h=t.hud(1,9,73,92,pair(11,66));
 assert(h.complete&&h.sameColor&&!h.sameDepth);
 t.clear();
 // Absence of native depth cannot silently become a full pair.
 assert(!t.depth(2,10,74,101,pair(11,0)));
 h=t.hud(2,10,74,102,pair());
 assert(h.ordered&&!h.complete&&!h.gpuLease);
 p=t.present(2,10,110,pair());
 assert(p.ordered&&!p.complete); // Missing prior depth blocks completion.
 // A generation/UID mismatch refuses comparisons and clears state.
 assert(t.depth(3,11,75,111,pair()));
 h=t.hud(4,11,75,112,pair());
 assert(!h.sampled&&!h.complete);
 p=t.present(3,11,111,pair());
 assert(!p.sampled);
 assert(t.depth(3,12,76,121,pair()));
 h=t.hud(3,13,76,122,pair());
 assert(!h.sampled);
 assert(t.depth(3,13,77,131,pair()));
 h=t.hud(3,13,77,130,pair());
 assert(!h.sampled);
 assert(t.depth(3,14,78,141,pair()));
 h=t.hud(3,14,78,142,pair());
 assert(h.ordered);
 p=t.present(3,14,0,pair());
 assert(!p.sampled);
 // Partial/invalid extents cannot masquerade as a complete depth pair.
 assert(!t.depth(3,15,79,151,pair(11,22,320,190)));
 h=t.hud(3,15,79,152,pair(11,22,320,190));
 assert(!h.complete);
 t.clear();
 // Reset invalidates old borrowed image IDs; cumulative counts remain.
 assert(!t.present(3,15,115,pair()).sampled);
 assert(t.invalid()>0);
 t.reset();
 assert(t.samples()==0&&t.complete()==0&&t.invalid()==0);
 assert(!t.present(4,1,1,pair()).sampled);
 assert(t.samples()==1&&t.invalid()==1);
}
