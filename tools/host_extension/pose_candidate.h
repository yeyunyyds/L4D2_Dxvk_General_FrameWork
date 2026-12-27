// SPDX-License-Identifier: MIT
#pragma once
#include "../../integration/host_extension/diagnostic_wire.h"
#include <array>
#include <cmath>
#include <cstring>
namespace ldgf_host_pose {
using ldgf_bridge::Pose;
struct Frame {
 uint32_t view=0,frame=0,count=0;
 struct Item {Pose p{};bool conflict=false;};
 std::array<Item,8> items{};
 void clear(){view=frame=count=0;}
 bool add(const Pose& p){
  // Reject legacy pointer hashes even if their integer is handle-shaped.
  if(p.h.version!=ldgf_bridge::VerifiedPoseVersion||
     !ldgf_bridge::validRefEHandle(p.h.identity)||
     !p.h.view||!p.h.bones||p.h.bones>ldgf_bridge::MaxBones)return false;
  if(view!=p.h.view){clear();view=p.h.view;}
  for(uint32_t i=0;i<count;++i)if(items[i].p.h.identity==p.h.identity&&items[i].p.h.kind==p.h.kind){
   const auto& q=items[i].p;
   if(std::memcmp(&q.h,&p.h,sizeof(p.h))||std::memcmp(q.matrices,p.matrices,p.h.bones*48u))items[i].conflict=true;
   return false;
  }
  if(count<items.size()){items[count].p=p;items[count].conflict=false;++count;return true;}
  return false;
 }
};
// Producer/Host message association is required before a pose can become
// temporal history. Old, unassociated observations remain diagnostic only.
inline bool addAssociated(Frame& frame,const Pose& p,bool associated) {
 return associated&&frame.add(p);
}
inline bool same(const Pose& a,const Pose& b){
 return a.h.version==ldgf_bridge::VerifiedPoseVersion&&
        b.h.version==ldgf_bridge::VerifiedPoseVersion&&
        ldgf_bridge::validRefEHandle(a.h.identity)&&
        a.h.kind==b.h.kind&&a.h.identity==b.h.identity&&
        a.h.checksum==b.h.checksum&&a.h.lod==b.h.lod&&
        a.h.body==b.h.body&&a.h.skin==b.h.skin&&
        a.h.bones==b.h.bones&&a.h.flags==b.h.flags&&
        !std::memcmp(a.h.modelName,b.h.modelName,64);
}
// Sparse bone origins only. No assumption of mesh coverage or visibility.
struct alignas(16) Joint {
 float x,y,z,pad,dx,dy,fullX,fullY;
};
static_assert(sizeof(Joint)==32);
struct Sparse {
 std::array<Joint,512> points{};
 unsigned count=0,dropped=0;
};
struct Tracks { Sparse* sparse=nullptr; unsigned projected=0,moving=0; float peakPixels=0; unsigned residuals=0; float modelDx=0,modelDy=0,peakModel=0; };
inline bool project(const ldgf_bridge::Camera& c,const float* m,float& x,float& y,float* ndc=nullptr){
 const auto row=[&](int i){return c.clip[i]*m[3]+c.clip[i+1]*m[7]+c.clip[i+2]*m[11]+c.clip[i+3];};
 const float w=row(12),z=row(8);
 if(!(w>1e-6f&&std::isfinite(w)&&z>=0&&z<=w))return false;
 if(ndc)*ndc=z/w;
 x=(1.f+row(0)/w)*.5f*c.width;y=(1.f-row(4)/w)*.5f*c.height;
 return x>=0&&x<c.width&&y>=0&&y<c.height;
}
struct Summary{uint32_t pairs=0,bones=0,moving=0;};
inline Summary pairs(const Frame& current,const Frame& previous,uint32_t frame,
 const ldgf_bridge::Camera* now=nullptr,const ldgf_bridge::Camera* old=nullptr,Tracks* tracks=nullptr){
 Summary out{};
 if(!current.view||!previous.view||previous.view+1!=current.view||previous.frame+1!=frame)return out;
 for(uint32_t i=0;i<current.count;++i)for(uint32_t j=0;j<previous.count;++j){
  const auto& a=current.items[i];const auto& b=previous.items[j];
  if(a.conflict||b.conflict||a.p.h.lod||!same(a.p,b.p))continue;
  if(tracks&&now&&old&&now->view==current.view&&old->view==previous.view&&
     now->call&&old->call&&now->kind==old->kind&&now->width==old->width&&now->height==old->height){
   for(unsigned bone=0;bone<a.p.h.bones;++bone){
    float x,y,u,v,z;
    if(!project(*now,a.p.matrices+12*bone,x,y,&z)||!project(*old,b.p.matrices+12*bone,u,v))continue;
    ++tracks->projected;
    // Previous minus current in pixels. Project the current joint through
    // the previous camera to isolate model movement at a fixed camera.
    float px,py;
    if(project(*old,a.p.matrices+12*bone,px,py)){
     ++tracks->residuals;
     const float dx=u-px,dy=v-py,mag=std::hypot(dx,dy);
     if(auto* packet=tracks->sparse){
      if(packet->count<packet->points.size())
       packet->points[packet->count++]={x,y,z,0.f,dx,dy,u-x,v-y};
      else ++packet->dropped;
     }
     if(mag>tracks->peakModel){
      tracks->peakModel=mag;tracks->modelDx=dx;tracks->modelDy=dy;
     }
    }
    const float pixels=std::hypot(u-x,v-y);
    if(pixels>.25f)++tracks->moving;
    if(pixels>tracks->peakPixels)tracks->peakPixels=pixels;
   }
  }
  ++out.pairs;out.bones+=a.p.h.bones;
  for(uint32_t k=0;k<a.p.h.bones*12u;++k)if(std::abs(a.p.matrices[k]-b.p.matrices[k])>1e-5f){++out.moving;break;}
  break;
 }
 return out;
}
}
