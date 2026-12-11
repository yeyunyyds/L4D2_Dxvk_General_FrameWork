// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_f7_stage_probe.h"
#include <cassert>
#include <cstring>
using namespace ldgf_f7_stage;
static Pair pair(uint64_t color=7,uint64_t depth=9,bool ready=true){
 Pair p{};
 p.color={color,44,5,1920,1080,ready};
 p.depth={depth,129,3,1920,1080,ready};
 return p;
}
static ldgf_bridge::F7StageWitness witness(uint64_t serial=1,uint32_t epoch=1){
 ldgf_bridge::F7StageWitness w{};w.epoch=epoch;w.thread=200;
 w.width=1920;w.height=1080;w.serial=serial;return w;
}
int main(){
 static_assert(sizeof(ldgf_bridge::F7StageWitness)==36,"IPC layout");
 ldgf_bridge::F7StageWitness parsed{};
 auto w=witness();
 assert(ldgf_bridge::f7Stage(&w,sizeof(w),parsed));
 assert(!ldgf_bridge::f7Stage(&w,sizeof(w)-1,parsed));
 auto malformed=w;malformed.flags=0;
 assert(!ldgf_bridge::f7Stage(&malformed,sizeof(malformed),parsed));
 malformed=w;malformed.thread=0;
 assert(!ldgf_bridge::f7Stage(&malformed,sizeof(malformed),parsed));
 Gate gate;
 assert(!gate.before(1,11,pair()));
 assert(gate.observe(1,10,w,pair()));
 assert(!gate.observe(1,11,w,pair())); // duplicate serial never accepted
 assert(!gate.before(1,9,pair()));
 assert(!gate.after(1,9,true).seen);
 w=witness(2);assert(gate.observe(1,20,w,pair()));
 assert(gate.before(1,30,pair()));
 auto r=gate.after(1,30,true);
 assert(r.seen&&r.ordered&&r.backendOk&&r.stageComplete);
 assert(r.presentComplete&&r.sameColor&&r.sameDepth&&r.sameExtent);
 assert(r.sameFormats&&!r.worldVerified&&!r.preHudVerified);
 assert(!r.depthPixelsVerified&&!r.gpuLease&&!r.fsrDispatch);
 w=witness(3);
 assert(gate.observe(1,40,w,pair(7,9,false)));
 assert(gate.before(1,45,pair()));
 r=gate.after(1,45,true);
 assert(r.seen&&r.backendOk&&!r.stageComplete&&!r.sameDepth);
 w=witness(4);
 assert(gate.observe(1,50,w,pair()));
 assert(gate.before(1,55,pair(10,9)));
 r=gate.after(1,55,true);
 assert(r.sameDepth&&!r.sameColor);
 w=witness(5);
 assert(gate.observe(1,60,w,pair()));
 assert(gate.before(1,65,pair()));
 r=gate.after(1,65,false);
 assert(r.seen&&!r.backendOk&&!r.sameColor);
 assert(gate.paired()==3&&gate.complete()==2);
 w=witness(6);assert(gate.observe(1,70,w,pair()));
 assert(!gate.before(2,71,pair()));
 assert(!gate.after(1,71,true).seen);
 gate.reset();
 for(uint32_t i=1;i<=24;++i){
  w=witness(i);assert(gate.observe(2,100+i*5,w,pair()));
  assert(gate.before(2,101+i*5,pair()));
  assert(gate.after(2,101+i*5,true).backendOk);
 }
 assert(!gate.wants()&&gate.offered()==24&&gate.complete()==24);
 w=witness(25);assert(!gate.observe(2,300,w,pair()));
}
