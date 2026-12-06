#include "frame_coordinator.h"
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace ldgf::semantic;
static void check(bool b,const char* msg) { if(!b) { std::cerr<<msg<<'\n'; std::exit(1); } }
static Camera camera(Extent e={1920,1080}) {
  Camera c{}; c.extent=e; c.nearPlane=.1f; c.farPlane=1000.f; c.verticalFov=1.f;
  c.viewProjection={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1}; return c;
}
static Resource res(Key k,uint64_t id,Extent e={1920,1080}) { return {k.device,k.generation,id,e,1}; }
static Candidate frame(Coordinator& c,Key k,Extent e={1920,1080}) {
  check(c.begin(k,1,camera(e)),"begin");
  check(c.depth(k,2,res(k,11,e),DepthEncoding::Device01),"depth");
  check(c.scene(k,3,res(k,12,e)),"scene");
  return c.beforePresent(k,4);
}
int main() {
  Coordinator c; Key k{1,1,1};
  check(frame(c,k).decision==Decision::Warmup,"first frame");
  check(c.afterPresent(k,true,true),"commit warmup");
  k.frame++; check(frame(c,k).decision==Decision::Interpolate,"adjacent");
  check(c.afterPresent(k,true,true),"commit adjacent");
  check(!c.begin(k,1,camera()),"replayed frame accepted");
  check(c.beforePresent(k,2).decision==Decision::Native,"replay fallback");
  c.afterPresent(k,false,true);
  k.frame+=2; check(frame(c,k).decision==Decision::Warmup,"gap");
  check(c.afterPresent(k,true,true),"commit gap");
  k.frame++; check(frame(c,k).decision==Decision::Interpolate,"post gap");
  check(!c.afterPresent(k,true,false)&&!c.hasHistory(),"failed present");
  k.frame++; check(frame(c,k).decision==Decision::Warmup,"post failure");
  check(!c.afterPresent(k,false,true),"failed inputs");
  k.frame++; check(c.begin(k,10,camera()),"begin missing");
  check(c.beforePresent(k,11).decision==Decision::Native,"missing depth scene");
  check(!c.afterPresent(k,true,true),"missing commit");
  k.frame++; check(c.begin(k,1,camera()),"begin wrong id");
  auto bad=k; bad.generation++;
  check(!c.depth(bad,2,res(bad,11),DepthEncoding::Device01),"wrong marker key");
  check(c.beforePresent(k,3).decision==Decision::Native,"wrong key fallback");
  c.afterPresent(k,false,true);
  k.frame++; check(c.begin(k,1,camera()),"begin wrong resource");
  check(!c.depth(k,2,res(bad,11),DepthEncoding::Device01),"stale resource");
  c.afterPresent(k,false,true);
  k.frame++; check(c.begin(k,2,camera()),"begin wrong seq");
  check(!c.depth(k,2,res(k,11),DepthEncoding::Device01),"duplicate sequence");
  c.afterPresent(k,false,true);
  k.frame++; auto invalid=camera(); invalid.viewProjection[0]=std::numeric_limits<float>::quiet_NaN();
  check(!c.begin(k,1,invalid),"nan camera"); c.afterPresent(k,false,true);
  k.frame++; check(frame(c,k).decision==Decision::Warmup,"recovery");
  c.afterPresent(k,true,true);
  k.frame++; check(frame(c,k,{1280,720}).decision==Decision::Warmup,"resize");
  c.afterPresent(k,true,true);
  k.generation++; k.frame=1; check(frame(c,k,{1280,720}).decision==Decision::Warmup,"generation");
  c.afterPresent(k,true,true);
  k.frame++; check(frame(c,k,{1280,720}).decision==Decision::Interpolate,"generation adjacent");
  c.invalidate(); check(!c.afterPresent(k,true,true),"invalidate pending");
  k.frame++; check(frame(c,k).decision==Decision::Warmup,"cut");
  check(c.beforePresent(k,5).decision==Decision::Native,"duplicate present");
  check(!c.afterPresent(k,true,true),"duplicate present commit");
  c.reset(); k={1,2,100}; check(frame(c,k).decision==Decision::Warmup,"reset");
  check(c.afterPresent(k,true,true),"reset warmup");
  for(uint64_t i=101;i<=10100;++i) {
    k.frame=i; auto a=frame(c,k); check(a.decision==Decision::Interpolate,"stress adjacency");
    check(c.afterPresent(k,true,true),"stress commit");
  }
  check(c.stats().committed>=10000,"accounting");
  std::cout<<"semantic frame coordinator: passed\n";
}
