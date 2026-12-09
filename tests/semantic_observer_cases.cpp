#include "boundary_observer.h"
#include <cstdlib>
#include <iostream>
using namespace ldgf::semantic;
using namespace ldgf::semantic::wire;
static void check(bool ok,const char* msg){if(!ok){std::cerr<<msg<<'\n';std::exit(1);}}
static Marker marker(Kind kind,uint64_t generation,uint64_t frame,uint64_t seq,uint64_t device=17){
  Marker m{};m.kind=kind;m.key={device,generation,frame};m.sequence=seq;
  m.camera.extent={1920,1080};m.camera.nearPlane=.1f;m.camera.farPlane=1000;m.camera.verticalFov=1;
  m.camera.viewProjection={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};return m;
}
static bool send(BoundaryObserver& o,Marker m){Packet p{};check(encode(m,p),"encode");return o.packet(p.bytes.data(),p.size);}
static void frame(BoundaryObserver& o,uint64_t g,uint64_t f){
  check(send(o,marker(Kind::Main,g,f,1)),"main");
  check(send(o,marker(Kind::WorldDepth,g,f,2)),"depth");
  check(send(o,marker(Kind::SceneBeforeHud,g,f,3)),"scene");
}
int main(){
  BoundaryObserver o(17);
  check(!o.matchesCameraExtent(1920,1080),"idle has no camera extent");
  check(send(o,marker(Kind::Main,1,1,1)),"main");
  check(!o.matchesCameraExtent(1920,1080),"main not yet depth");
  check(send(o,marker(Kind::WorldDepth,1,1,2)),"depth");
  check(o.matchesCameraExtent(1920,1080),"depth camera extent");
  check(!o.matchesCameraExtent(1280,720),"wrong camera extent");
  check(send(o,marker(Kind::SceneBeforeHud,1,1,3)),"scene");
  check(o.matchesCameraExtent(1920,1080),"scene camera extent");
  check(o.present(true),"complete");
  check(!o.matchesCameraExtent(1920,1080),"present clears extent");
  check(!send(o,marker(Kind::Main,1,1,1)),"replayed frame");check(!o.present(true),"replay present");
  check(send(o,marker(Kind::Main,1,2,1)),"partial main");
  check(!send(o,marker(Kind::SceneBeforeHud,1,2,2)),"out of order");check(!o.present(true),"partial present");
  frame(o,1,3);check(!o.present(false),"failed present");
  check(!o.present(true),"unmarked present");
  check(send(o,marker(Kind::Main,1,4,1)),"cut main");
  check(send(o,marker(Kind::Invalidate,1,4,2)),"cut");check(!o.present(true),"cut present");
  o.reset();check(!o.matchesCameraExtent(1920,1080),"reset clears extent");
  check(!send(o,marker(Kind::Main,1,5,1)),"old generation after reset");o.present(true);
  frame(o,2,1);check(o.present(true),"new generation");
  check(!send(o,marker(Kind::Main,2,2,1,18)),"wrong device");o.present(true);
  check(!o.packet(nullptr,0),"malformed packet");o.present(true);
  frame(o,2,3);check(o.present(true),"recovery");
  check(send(o,marker(Kind::Main,2,4,1)),"rejected surface main");
  check(send(o,marker(Kind::WorldDepth,2,4,2)),"rejected surface depth");
  o.invalidate(); // Bridge-side metadata rejection poisons this frame.
  check(!send(o,marker(Kind::SceneBeforeHud,2,4,3)),"invalidated scene");
  check(!o.present(true),"rejected surface cannot become complete");
  for(uint64_t f=5;f<10005;++f){frame(o,2,f);check(o.present(true),"stress");}
  auto s=o.stats();check(s.complete==10003&&s.rejected==7&&s.failed==1&&s.resets==1&&s.unmarked==1,"stats");
  std::cout<<"semantic boundary observer: passed\n";
}
