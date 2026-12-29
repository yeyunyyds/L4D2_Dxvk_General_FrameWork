// SPDX-License-Identifier: MIT
#include "../tools/host_extension/pose_surface.h"
#include <cassert>
#include <cstdio>
using namespace c48_surface;
int main(){
 ldgf_bridge::Pose now{},old{};
 now.h.version=ldgf_bridge::VerifiedPoseVersion;now.h.identity=4097;now.h.bones=2;
 now.h.view=2;now.h.checksum=31;
 for(int i=0;i<2;i++)for(int k=0;k<3;k++)now.matrices[12*i+5*k]=1;
 old=now;old.h.view=1;
 ldgf_bridge::Camera a{},b{};
 a.width=a.height=128;a.view=2;a.call=1;
 for(int k=0;k<4;k++)a.clip[k*5]=1;
 b=a;b.view=1;
 Pair p{now,old,a,b,42,42,1,1};
 Vertex tri[3]={{{-.5f,.5f,.5f},2,{{0,.25f},{1,.75f}}},
                {{.5f,.5f,.5f},2,{{0,.25f},{1,.75f}}},
                {{-.5f,-.5f,.5f},2,{{0,.25f},{1,.75f}}}};
 Sample s{};
 ldgf::motion_admission::Evidence e{true,true,true,true,true,true,true,true,true};
 double cur=.5,prev=.5;
 auto run=[&](unsigned x=48,unsigned y=48){
  return sample(p,tri,x,y,e,[&](bool last,unsigned,unsigned){return last?prev:cur;},s);
 };
 assert(run()&&s.x==0&&s.y==0&&!run(1,1));
 old.matrices[15]=.125f;b.clip[7]=.0625f;
 assert(run()&&std::abs(s.x-6)<1e-6&&std::abs(s.y+4)<1e-6);
 unsigned pixels=0;
 for(unsigned j=0;j<128;j++)for(unsigned i=0;i<128;i++)if(run(i,j)){
  assert(std::abs(s.x-6)<1e-6&&std::abs(s.y+4)<1e-6);++pixels;
 }
 assert(pixels==2080);
 prev=.51;assert(!run());prev=.5;cur=.4;assert(!run());cur=.5;
 p.previousRevision=41;assert(!run());p.previousRevision=42;
 ++p.previousGeneration;assert(!run());--p.previousGeneration;
 old.h.identity+=4096;assert(!run());old.h.identity-=4096;
 e.bindSpace=false;assert(!run());e.bindSpace=true;
 e.worldCoverage=false;assert(!run());e.worldCoverage=true;
 tri[0].skin[1].bone=2;assert(!run());tri[0].skin[1].bone=1;
 tri[0].skin[0].weight=.1f;assert(!run());tri[0].skin[0].weight=.25f;
 old.matrices[15]=NAN;assert(!run());old.matrices[15]=.125f;
 // Vary homogeneous w across the triangle with z/w fixed at one half.
 // A constant world displacement must have position-dependent screen speed.
 a.clip[10]=.5f;a.clip[14]=1;a.clip[15]=0;b=a;b.view=1;
 for(auto& v:tri)v.bind[2]=1;
 tri[1].bind[0]=1;tri[1].bind[1]=1;tri[1].bind[2]=2;
 assert(run()&&std::abs(s.x-6*(1-16.5/128))<1e-6&&std::abs(s.y)<1e-6);
 tri[1]=tri[0];assert(!run());
 std::puts("C48_SURFACE_PASS pixels=2080 synthetic_mesh=1 visible_depth=2 perspective=1 game=0");
}
