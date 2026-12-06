#include "semantic_wire.h"
#include <iostream>
#include <cstdlib>
using namespace ldgf::semantic;
using namespace ldgf::semantic::wire;
static void check(bool x,const char* why) { if(!x){std::cerr<<why<<'\n';std::exit(1);} }
int main() {
  Marker m{}; m.kind=Kind::Main; m.key={9,7,0x102030405060708ull}; m.sequence=11;
  m.camera.extent={1920,1080}; m.camera.nearPlane=.1f; m.camera.farPlane=1000.f; m.camera.verticalFov=1.f;
  m.camera.viewProjection={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
  Packet p{}; Marker decoded{};
  check(encode(m,p)&&p.size==132,"encode camera");
  check(p.bytes[32]==8&&p.bytes[39]==1,"little endian");
  check(decode(p.bytes.data(),p.size,decoded)&&decoded.key==m.key&&decoded.camera.viewProjection==m.camera.viewProjection,"roundtrip");
  for(size_t n=0;n<p.size;++n) check(!decode(p.bytes.data(),n,decoded),"truncated accepted");
  auto corrupt=p; put32(corrupt.bytes.data()+4,2); check(!decode(corrupt.bytes.data(),corrupt.size,decoded),"version");
  corrupt=p; put32(corrupt.bytes.data()+8,999); check(!decode(corrupt.bytes.data(),corrupt.size,decoded),"kind");
  corrupt=p; put64(corrupt.bytes.data()+40,0); check(!decode(corrupt.bytes.data(),corrupt.size,decoded),"sequence");
  corrupt=p; put32(corrupt.bytes.data()+48,0x7fc00000u); check(!decode(corrupt.bytes.data(),corrupt.size,decoded),"nan");
  corrupt=p; put32(corrupt.bytes.data()+124,0); check(!decode(corrupt.bytes.data(),corrupt.size,decoded),"extent");
  for(auto kind:{Kind::WorldDepth,Kind::SceneBeforeHud,Kind::Invalidate}) {
    m.kind=kind; check(encode(m,p)&&p.size==48,"boundary encode");
    check(decode(p.bytes.data(),p.size,decoded)&&decoded.kind==kind&&decoded.key==m.key,"boundary decode");
    check(!decode(p.bytes.data(),p.size+1,decoded),"trailing bytes");
  }
  m.key.frame=0; check(!encode(m,p)&&!p.size,"invalid encode");
  check(!decode(nullptr,48,decoded),"null");
  std::cout<<"semantic wire: passed\n";
}
