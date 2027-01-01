// SPDX-License-Identifier: MIT
#include "../tools/hev2/pose_history.h"
#include <cassert>
#include <cstdio>
using namespace ldgf;
using History=hev2::PoseHistory;
int main(){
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
 std::puts("C52_POSE_PASS reordered=1 duplicate=1 revision=1 gap=1 generation=1 overflow=1 recovery=1 reset=1 synthetic=1");
}
