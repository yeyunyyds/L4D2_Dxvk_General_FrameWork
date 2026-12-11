// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_live_binding_probe.h"
#include <cassert>
using namespace ldgf_live_binding;
static Pair pair(uint64_t color=11,uint64_t depth=22,
                 bool available=true) {
 Pair p{};
 p.color={color,44,5,320,192,available};
 p.depth={depth,129,3,320,192,available};
 return p;
}
int main(){
 static_assert(viewportBounds(0,0,1920,1200),"full-screen viewport");
 static_assert(!viewportBounds(3,0,1920,1200),"offset viewport");
 static_assert(!viewportBounds(0,0,1920,8192),"oversized viewport");
 static_assert(depthRange(0.f,1.f)&&!depthRange(.2f,1.f),"z-range");
 assert(unsigned(ReadReason::Complete)==0);
 assert(unsigned(ReadReason::ViewportApi)==2);
 assert(unsigned(ReadReason::ViewportBounds)==3);
 assert(unsigned(ReadReason::ViewportDepthRange)==4);
 assert(unsigned(ReadReason::RenderTargetApi)==5);
 assert(unsigned(ReadReason::DepthStencilApi)==6);
 assert(unsigned(ReadReason::BothInterop)==9);
 Gate t;
 assert(!t.wantsCamera(1,0));
 assert(!t.before(1,1,100,pair()));
 assert(!t.after(1,1,100,true).sampled);
 assert(t.camera(1,1,10,pair()));
 assert(!t.camera(1,1,11,pair(33))); // first camera marker only
 assert(t.before(1,1,20,pair()));
 auto a=t.after(1,1,20,true);
 assert(a.sampled&&a.ordered&&a.backendOk&&a.complete);
 assert(a.sameColor&&a.sameDepth&&a.sameExtent&&a.sameFormats&&a.sameLayouts);
 assert(!a.worldVerified&&!a.preHudVerified&&!a.depthPixelsVerified);
 assert(!a.gpuLease&&!a.fsr3Dispatch);
 assert(t.sampled()==1&&t.complete()==1&&!t.changedDepth());
 assert(t.camera(1,2,25,pair()));
 assert(t.before(1,2,30,pair(11,44)));
 auto changed=t.after(1,2,30,true);
 assert(changed.complete&&changed.sameColor&&!changed.sameDepth);
 assert(t.changedDepth()==1);
 assert(t.camera(1,3,35,pair(11,22,false)));
 assert(t.before(1,3,40,pair()));
 auto missing=t.after(1,3,40,true);
 assert(missing.sampled&&!missing.complete&&!missing.sameDepth);
 assert(t.sampled()==3&&t.complete()==2);
 assert(t.camera(1,4,45,pair()));
 assert(t.before(1,4,50,pair()));
 auto bad=t.after(1,4,51,true);
 assert(bad.sampled&&!bad.backendOk&&!bad.complete);
 assert(t.camera(1,5,55,pair()));
 assert(t.before(1,5,60,pair()));
 bad=t.after(1,5,60,false);
 assert(bad.sampled&&!bad.backendOk&&!bad.complete);
 assert(t.camera(1,6,65,pair()));
 assert(!t.before(2,6,70,pair())); // generation invalidates pending
 assert(!t.after(1,6,70,true).sampled);
 assert(!t.wantsCamera(2,7)); // generation must Reset explicitly
 t.reset();
 assert(t.camera(2,1,100,pair()));
 assert(t.before(2,1,110,pair()));
 assert(t.after(2,1,110,true).complete);
 assert(t.sampled()==1&&t.changedDepth()==0);
 for(uint32_t view=2;view<=24;view++){
  assert(t.camera(2,view,view*10,pair()));
  assert(t.before(2,view,view*10+1,pair()));
  assert(t.after(2,view,view*10+1,true).complete);
 }
 assert(t.sampled()==24&&t.complete()==24);
 assert(!t.wantsCamera(2,25));
 assert(!t.camera(2,25,251,pair()));
}
