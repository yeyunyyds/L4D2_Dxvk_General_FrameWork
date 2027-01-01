// SPDX-License-Identifier: MIT
#include "../tools/hev2/pose_history.h"
#include "../tools/hev2/inputs.h"
#include <cassert>
#include <cstdio>
using namespace ldgf;
using History=hev2::PoseHistory;
int main(){
 {
  using namespace ldgf_bridge;
  History observed{};
  for(unsigned loss=0;loss<4;++loss){
   observed.reset();hev2::Inputs in{};
   StudioDraw model{};model.view=3;model.refEHandle=4097;model.bones=1;
   model.checksum=7;model.clientClass=8;model.handleStatus=6;model.callerRva=0x6a35d;
   VerifiedPose packet{};packet.h.view=3;packet.h.refEHandle=4097;
   packet.h.checksum=7;packet.h.bones=1;
   auto draw=[&]{assert(in.accept(StudioDrawType,&model,sizeof(model),&observed));};
   auto pose=[&]{assert(in.accept(VerifiedPoseType,&packet,sizeof(packet.h)+48,&observed));};
   draw();if(loss!=1)pose();
   if(loss){draw();if(loss!=2)pose();}
   auto* e=observed.banks[0].find(4097);
   assert(bool(e&&!e->ambiguous)==!loss);
   model.refEHandle=packet.h.refEHandle=4098;draw();pose();
   auto* other=observed.banks[0].find(4098);assert(other&&!other->ambiguous);
  }
  std::puts("C111_OWNER_PASS lost_first=reject lost_last=reject duplicate=reject other_entity=keep");
 }
 History h{};
 unsigned hits=0;
 auto add=[&](unsigned frame,unsigned id=1,unsigned checksum=7){
  History::Draw d{};
  d.refEHandle=id+4096;d.checksum=checksum;d.view=300+frame;d.clientClass=8;d.bones=1;
  History::Pose p{};
  p.h.version=ldgf_bridge::VerifiedPoseVersion;p.h.view=d.view;p.h.bones=1;
  p.h.checksum=d.checksum;p.h.identity=d.refEHandle;
  p.matrices[0]=p.matrices[5]=p.matrices[10]=1;
  p.matrices[3]=float(frame*3+id);
  h.add(d,p);
  p.matrices[3]=99999;
 };
 auto commit=[&](unsigned n,unsigned expected,unsigned gen=1){
  unsigned count=0;
  h.commit({gen,3,n,320,192},[&](const auto& prev,const auto& curr){
   assert(curr.h.identity==prev.h.identity&&curr.matrices[3]-prev.matrices[3]==3);
   assert(curr.matrices[3]==n*3+(curr.h.identity-4096));
   ++count;++hits;
  });
  assert(count==expected);
 };
 add(1);add(1,2);commit(1,0);
 add(2,2);add(2);commit(2,2);
 add(3);add(3);add(3,2);commit(3,1);
 add(4);commit(4,0);
 add(5,1,42);commit(5,0);
 add(7,1,42);commit(7,0);
 add(8,1,42);commit(8,0,2);
 for(unsigned i=1;i<=9;++i)add(9,i,42);
 commit(9,0,2);
 add(10,1,42);commit(10,0,2);
 add(11,1,42);commit(11,1,2);
 h.reset();add(12,1,42);commit(12,0,2);
 assert(hits==4);
 History projected{};
 auto sample=[&](unsigned n,float tx,float cam,int result,float dx=0,float dy=0,int fault=0){
  History::Camera c{};c.thread=9;c.width=320;c.height=192;c.serial=n;c.epoch=3;
  c.status=ldgf_bridge::F7EngineCameraReady;
  c.worldToView[0]=c.worldToScreen[0]=c.worldToScreen[5]=c.worldToScreen[15]=1;
  c.worldToScreen[3]=cam;c.worldToScreen[7]=cam;
  if(fault==1)++c.serial;
  if(fault==2)c.worldToScreen[15]=-1;
  if(fault==3)c.thread++;
  History::Draw d{};d.refEHandle=4097;d.checksum=7;d.view=400+n;d.clientClass=8;d.bones=1;
  History::Pose p{};p.h.version=ldgf_bridge::VerifiedPoseVersion;p.h.view=d.view;
  p.h.bones=1;p.h.checksum=7;p.h.identity=4097;
  p.matrices[0]=p.matrices[5]=p.matrices[10]=1;p.matrices[3]=tx;
  projected.add(d,p);
  int got=-1;
  projected.projected({1,3,n,320,192},c,[&](const History::Anchor* a){
   got=a?1:0;if(a)assert(a->dx==dx&&a->dy==dy);
  });
  assert(got==result);
 };
 sample(1,0,0,-1);sample(2,.25f,0,1,-40,0);sample(3,.25f,.125f,1,-20,12);
 sample(4,0,0,0,0,0,1);sample(5,0,0,0);sample(6,0,0,0,0,0,2);
 sample(7,0,0,0);sample(8,0,0,0,0,0,3);sample(9,0,0,0);
 sample(10,NAN,0,0);sample(11,0,0,0);sample(13,0,0,-1);sample(14,0,0,1);
 sample(15,2,0,0);
 History rig{};
 for(unsigned frame=1;frame<=4;++frame){
  History::Draw d{};d.refEHandle=4097;d.checksum=7;d.view=frame;d.clientClass=8;d.bones=18;
  History::Pose pose{};pose.h.version=ldgf_bridge::VerifiedPoseVersion;pose.h.view=d.view;
  pose.h.bones=d.bones;pose.h.checksum=7;pose.h.identity=4097;
  for(unsigned i=0;i<18;++i){
   auto m=pose.matrices+i*12;m[0]=m[5]=m[10]=1;
   if(i==1)m[3]=frame==1?0:.25f;
   if(i==2)m[7]=2;
  }
  rig.add(d,pose);if(frame==3)rig.add(d,pose);
  History::Camera c{};c.thread=4;c.width=320;c.height=192;c.serial=frame;c.epoch=3;
  c.status=ldgf_bridge::F7EngineCameraReady;
  c.worldToScreen[0]=c.worldToScreen[5]=c.worldToScreen[15]=1;
  History::Anchor peek{};
  auto at=[&](unsigned id,unsigned bone){return rig.preview({1,3,frame,320,192},c,id,bone,peek);};
  assert(at(4097,1)==(frame==2));
  if(frame==2)assert(peek.dx==-40&&peek.x==200&&at(4097,1));
  assert(!at(4098,1)&&!at(4097,2)&&!at(4097,16));
  assert(!rig.preview({2,3,frame,320,192},c,4097,1,peek));
  unsigned roots=0,points=0;
  rig.projected({1,3,frame,320,192},c,[&](const History::Anchor* v){
   assert(v&&v->dx==0);++roots;
  },[&](const History::Anchor& v){
   assert(v.entity==4097&&v.bone<16&&v.bone!=2&&v.y==96);
   assert(v.dx==(v.bone==1?-40:0)&&v.x==(v.bone==1?200:160));++points;
  });
  assert(roots==(frame==2?1u:0u)&&points==(frame==2?15u:0u));
 }
 std::puts("C84_BONES_PASS moving_child=1 stationary_root=1 clipped=1 duplicate=1 visibility=0");
 std::puts("C55_ANCHOR_PASS camera=1 model=1 paired=1 synthetic=1 visibility=0");
 std::puts("C52_POSE_PASS reordered=1 duplicate=1 revision=1 gap=1 generation=1 overflow=1 recovery=1 reset=1 synthetic=1");
}
