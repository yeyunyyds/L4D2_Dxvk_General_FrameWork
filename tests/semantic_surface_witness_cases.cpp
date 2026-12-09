#include "../integration/semantic/semantic_surface_witness.h"
#include <cassert>
using namespace ldgf::semantic;
static SurfaceWitness sample(uint64_t frame,uint64_t seq){
 SurfaceWitness x{};
 x.device=5;x.generation=2;x.frame=frame;x.sequence=seq;
 x.width=1280;x.height=720;
 x.rtFormat=21;x.depthFormat=75;
 x.rtSamples=x.depthSamples=0;
 x.rtIdentity=0x1234;x.depthIdentity=0x5678;
 x.hasTarget=x.hasDepth=true;
 return x;
}
int main(){
 CapturedPhases a{};
 assert(!a.candidate());
 a.depth=sample(3,5);
 a.beforeHud=sample(3,6);
 assert(a.candidate());
 a.beforeHud.sequence=5;assert(!a.candidate());
 a.beforeHud=sample(4,6);assert(!a.candidate());
 a.beforeHud=sample(3,6);
 a.beforeHud.rtFormat=22;assert(!a.candidate());
 a.beforeHud=sample(3,6);
 a.beforeHud.rtIdentity=0x9999;assert(!a.candidate());
 a.beforeHud=sample(3,6);
 a.beforeHud.depthIdentity=0x9999;assert(!a.candidate());
 a.beforeHud=sample(3,6);
 a.beforeHud.depthFormat=99;assert(!a.candidate());
 a.beforeHud=sample(3,6);
 a.beforeHud.width=1279;assert(!a.candidate());
 a.beforeHud=sample(3,6);
 a.beforeHud.rtSamples=2;assert(!a.candidate());
 a.beforeHud=sample(3,6);
 a.depth.hasDepth=false;assert(!a.candidate());
 a.depth=sample(3,5);
 assert(a.candidate());
 a.beforeHud=sample(3,6);
 a.beforeHud.device=7;assert(!a.candidate());
 a.beforeHud=sample(3,6);
 a.beforeHud.generation=3;assert(!a.candidate());
 a.beforeHud=sample(3,6);
 assert(a.candidate());
 a.depth.rtIdentity=0;assert(!a.candidate());
 a.depth=sample(3,5);
 assert(a.candidate());
 a.clear();assert(!a.candidate());
 return 0;
}
