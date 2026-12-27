// SPDX-License-Identifier: MIT
#include "../tools/host_extension/c27_replay_check.h"
#include "../tools/host_extension/fsr_c03_shadow_join_contract.h"
#include <initializer_list>
#include <cassert>
#include <cstdio>
int main(){
 using namespace ldgf_c03_shadow_join;
 Frame a{1,2,800,600,21,3,4,5,6,true,true},b=a;
 Native x{1,2,3,0,800,600,44,10,11,true,true},y=x;
 y.firstImage=12;y.secondImage=13;
 assert(assess(a,b,x,y)==Decision::PrivateUnverifiedThreeImagesOnly);
 for(auto id:{10,11,12}){y.secondImage=id;assert(assess(a,b,x,y)==Decision::AliasedImages);}
 y.secondImage=13;y.bothGpuFencesComplete=false;
 assert(assess(a,b,x,y)==Decision::UnfencedSources);
 y.bothGpuFencesComplete=true;++b.serial;
 assert(assess(a,b,x,y)==Decision::WrongSerial);
 using namespace c27_replay;
 Tiles replay{},scene{};
 for(unsigned i=0;i<c25::count;++i)for(unsigned j=0;j<64;++j){
  const auto n=i*c25::stride+j*4;
  const int trans=i%3==0?255:i%3==1?127:0;
  for(unsigned c=0;c<3;++c){
   int black=c==1?255-trans:0,pre=40+30*c;
   replay.data[n+c]=black+trans;
   replay.data[n+c+c24::preOffset]=black;
   scene.data[n+c+c24::preOffset]=pre;
   scene.data[n+c]=black+(trans*pre+127)/255;
  }
 }
 Overlay candidate{};
 auto r=check(replay,scene,&candidate);
 assert(r.partial==192&&r.opaque==192);
 for(unsigned i=0;i<c25::count*64;++i){
  const unsigned alpha=(i/64)%3==0?0:(i/64)%3==1?128:255;
  assert(candidate.rgba[i*4+3]==alpha&&candidate.rgba[i*4+1]==alpha);
 }
 assert(r.changed==384&&r.explained==384&&!r.invalid&&!r.mismatch&&!r.peak);
 scene.data[0]=200;replay.data[4]=0;replay.data[8+c24::preOffset]=255;replay.data[8]=0;
 r=check(replay,scene,&candidate);
 for(auto v:candidate.rgba)assert(!v);
 assert(r.invalid==2&&r.mismatch==1&&r.peak==160);
 std::puts("C27_REPLAY_PASS synthetic=1 pixels=576 aliases_rejected=3 hud_certified=0");
}
