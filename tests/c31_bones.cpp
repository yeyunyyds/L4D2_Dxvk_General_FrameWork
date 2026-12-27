// SPDX-License-Identifier: MIT
#include "../tools/host_extension/pose_candidate.h"
#include <cassert>
#include <cstdio>
int main(){
 using namespace ldgf_host_pose;
 Frame a{},b{};
 Pose p{};p.h.version=ldgf_bridge::VerifiedPoseVersion;p.h.identity=1;p.h.view=1;p.h.bones=1;
 p.matrices[11]=.5f;
 assert(addAssociated(a,p,true));
 // A new view clears history. Stamp only after the successful source Present.
 assert(a.frame==0);a.frame=1;
 p.h.view=2;p.matrices[3]=.25f;
 assert(addAssociated(b,p,true));
 ldgf_bridge::Camera old{};old.view=old.call=1;old.width=128;old.height=96;
 old.clip[0]=old.clip[5]=old.clip[10]=old.clip[15]=1;
 auto now=old;now.view=2;
 Sparse packet{};Tracks t{};t.sparse=&packet;pairs(b,a,2,&now,&old,&t);
 assert(packet.count==1&&packet.points[0].x==80&&packet.points[0].y==48&&packet.points[0].z==.5f&&packet.points[0].dx==-16);
 packet.count=512;pairs(b,a,2,&now,&old,&t);assert(packet.count==512&&packet.dropped==1);
 t={};pairs(b,a,2,&now,&old,&t);
 assert(t.projected==1&&t.moving==1&&t.peakPixels==16);
 assert(t.residuals==1&&t.modelDx==-16&&t.modelDy==0);
 now.clip[3]=.125f;t={};pairs(b,a,2,&now,&old,&t);
 assert(t.peakPixels==24&&t.modelDx==-16);
 b.items[0].p.matrices[3]=0;t={};pairs(b,a,2,&now,&old,&t);
 assert(t.peakPixels==8&&t.residuals==1&&t.peakModel==0);
 b.items[0].p.matrices[3]=.25f;now.clip[3]=0;
 t={};now.clip[15]=-1;pairs(b,a,2,&now,&old,&t);assert(!t.projected);
 now=old;now.view=2;pairs(b,a,3,&now,&old,&t);assert(!t.projected);
 t={};now.view=3;pairs(b,a,2,&now,&old,&t);assert(!t.projected);
 now.view=2;now.width=64;pairs(b,a,2,&now,&old,&t);assert(!t.projected);
 now.width=128;pairs(b,a,2,nullptr,&old,&t);assert(!t.projected);
 b.items[0].conflict=true;pairs(b,a,2,&now,&old,&t);assert(!t.projected);
 std::puts("C31_BONES_PASS synthetic=1 mesh=0");
}
