// SPDX-License-Identifier: MIT
#pragma once
#include "pose_candidate.h"
#include "../../integration/semantic/pose_motion_admission.h"

// Offline surface-motion oracle for a known, immutable mesh revision.
// Inputs are expressed in model bind space. Each matrix must be the
// composed inverse-bind-to-world transform, not an unqualified bone origin.
namespace c48_surface {
struct Vertex {
 float bind[3]{};
 unsigned count=0;
 struct Influence {unsigned bone;float weight;};
 Influence skin[4]{};
};
struct Clip {double x,y,z,w;};
struct Sample {double x=0,y=0;};
struct Pair {
 const ldgf_bridge::Pose& now;
 const ldgf_bridge::Pose& old;
 const ldgf_bridge::Camera& current;
 const ldgf_bridge::Camera& previous;
 std::uint64_t revision,previousRevision;
 unsigned generation,previousGeneration;
};
inline bool skin(const Vertex& v,const ldgf_bridge::Pose& pose,
                 const ldgf_bridge::Camera& camera,Clip& out) noexcept {
 if(!v.count||v.count>4||!pose.h.bones||pose.h.bones>ldgf_bridge::MaxBones)return false;
 double point[3]{},sum=0;
 for(unsigned j=0;j<v.count;j++){
  const auto b=v.skin[j];
  if(!(b.weight>0&&b.weight<=1)||b.bone>=pose.h.bones)return false;
  for(unsigned k=0;k<j;k++)if(v.skin[k].bone==b.bone)return false;
  const float* m=pose.matrices+b.bone*12;
  for(unsigned i=0;i<3;i++,m+=4)
   point[i]+=b.weight*(double(m[0])*v.bind[0]+double(m[1])*v.bind[1]+double(m[2])*v.bind[2]+m[3]);
  sum+=b.weight;
 }
 if(std::abs(sum-1)>1e-5)return false;
 auto row=[&](int i){
  auto m=camera.clip+i*4;
  return m[0]*point[0]+m[1]*point[1]+m[2]*point[2]+m[3];
 };
 out={row(0),row(1),row(2),row(3)};
 return std::isfinite(out.w)&&out.w>1e-6&&out.z>=0&&out.z<=out.w&&
   std::abs(out.x)<=out.w&&std::abs(out.y)<=out.w;
}
// Previous minus current in render pixels. Reject clipping, uncovered
// pixels and occlusions in both frames. No extrapolation beyond a triangle.
template<class Depth>
bool sample(const Pair& p,const Vertex (&tri)[3],unsigned x,unsigned y,
            const ldgf::motion_admission::Evidence& evidence,
            Depth depth,Sample& result) noexcept {
 result={};
 const auto& a=p.current;
 const auto& b=p.previous;
 if(!ldgf::motion_admission::canRasterMotion(evidence)||!p.revision||p.revision!=p.previousRevision||
    !p.generation||p.generation!=p.previousGeneration||!ldgf_host_pose::same(p.now,p.old)||
    !a.view||!b.view||a.view!=b.view+1||!a.call||!b.call||a.kind!=b.kind||
    a.view!=p.now.h.view||b.view!=p.old.h.view||a.width!=b.width||a.height!=b.height||
    x>=a.width||y>=a.height||a.width>32768||a.height>32768)return false;
 Clip prev[3]{},cur[3]{};double X[3],Y[3];
 for(int i=0;i<3;i++){
  if(!skin(tri[i],p.now,a,cur[i])||!skin(tri[i],p.old,b,prev[i]))return false;
  X[i]=(1+cur[i].x/cur[i].w)*.5*a.width;Y[i]=(1-cur[i].y/cur[i].w)*.5*a.height;
 }
 const double sx=x+.5,sy=y+.5;
 const auto edge=[&](int i,int j){return (X[i]-sx)*(Y[j]-sy)-(X[j]-sx)*(Y[i]-sy);};
 const double area=edge(0,1)+edge(1,2)+edge(2,0);
 if(std::abs(area)<1e-8)return false;
 double z=0;
 Clip old{};
 for(int i=0;i<3;i++){
  double weight=edge((i+1)%3,(i+2)%3)/area;
  if(!(weight>=0&&weight<=1))return false;
  weight/=cur[i].w;
  z+=weight*cur[i].z;
  old.x+=weight*prev[i].x;old.y+=weight*prev[i].y;
  old.z+=weight*prev[i].z;old.w+=weight*prev[i].w;
 }
 if(!(old.w>1e-8))return false;
 const double u=(1+old.x/old.w)*.5*b.width,v=(1-old.y/old.w)*.5*b.height;
 if(!(u>=0&&u<b.width&&v>=0&&v<b.height))return false;
 const auto visible=[](double predicted,double actual){
  return predicted>0&&predicted<1&&actual>0&&actual<1&&std::abs(predicted-actual)<=1e-4;
 };
 if(!visible(z,depth(false,x,y))||!visible(old.z/old.w,depth(true,unsigned(u),unsigned(v))))return false;
 result={u-sx,v-sy};return true;
}
}
