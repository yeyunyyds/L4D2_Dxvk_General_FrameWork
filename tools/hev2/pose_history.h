// SPDX-License-Identifier: MIT
#pragma once
#include "../../integration/host_extension/studio_draw_wire.h"
#include "../core/frame.h"
#include "../../integration/host_extension/f7_camera_witness.h"
namespace ldgf::hev2 {
// CPU motion candidates only. View IDs are local to Studio, not F7 serials.
// Keep two fixed banks. Never select one of several draws for the same entity.
struct PoseHistory {
 using Draw=ldgf_bridge::StudioDraw;
 using Pose=ldgf_bridge::Pose;
 struct Entry { Draw draw{};Pose pose{};bool ambiguous=false; };
 struct Bank {
  Entry items[8]{};
  unsigned count=0;
  bool overflow=false;
  Entry* find(uint32_t id){
   for(unsigned i=0;i<count;++i)if(items[i].draw.refEHandle==id)return &items[i];
   return nullptr;
  }
 };
 Bank banks[2]{};
 unsigned current=0;
 core::Source previous{};
 using Camera=ldgf_bridge::F7EngineCameraWitness;
 Camera lastCamera{};
 struct Anchor {float dx{},dy{},x{},y{};unsigned entity{},bone{};};
 // Bone origins. Full viewport, previous minus current, in source pixels.
 // A projected point has no visibility, surface or shader ownership.
 static bool matches(core::Source s,const Camera& c)noexcept{
  return s.valid()&&c.status==ldgf_bridge::F7EngineCameraReady&&c.thread&&
         c.epoch==s.epoch&&c.serial==s.serial&&c.width==s.width&&c.height==s.height;
 }
 static bool project(const Camera& c,const Pose& p,float& x,float& y,unsigned bone=0)noexcept{
  if(bone>=p.h.bones||bone>=ldgf_bridge::MaxBones)return false;
  const auto* mtx=p.matrices+12*bone;
  auto row=[&](int i){
   auto m=c.worldToScreen+i*4;
   return m[0]*mtx[3]+m[1]*mtx[7]+m[2]*mtx[11]+m[3];
  };
  float w=row(3);
  if(!(w>1e-5f)||!std::isfinite(w))return false;
  x=(1.f+row(0)/w)*(.5f*c.width);y=(1.f-row(1)/w)*(.5f*c.height);
  return x>=0&&x<c.width&&y>=0&&y<c.height;
 }
 template<class Visit,class Bones>
 void projected(core::Source s,const Camera& c,Visit visit,Bones bones){
  unsigned remaining=128;
  bool valid=matches(s,c)&&matches(previous,lastCamera)&&lastCamera.thread==c.thread;
  commit(s,[&](const Pose& a,const Pose& b){
   if(!valid){visit(static_cast<const Anchor*>(nullptr));return;}
   for(unsigned i=0;i<a.h.bones;++i){
    if(i&&(!remaining||i>=16))break;
    if(i)--remaining;
    float x,y,u,v;
    if(project(lastCamera,a,x,y,i)&&project(c,b,u,v,i)){
     Anchor result{x-u,y-v,u,v,b.h.identity,i};
     if(!i)visit(&result);
     bones(result);
    }else if(!i)visit(static_cast<const Anchor*>(nullptr));
   }
  });
  lastCamera=matches(previous,c)?c:Camera{};
 }
 template<class Visit>
 void projected(core::Source s,const Camera& c,Visit visit){
  projected(s,c,visit,[](const Anchor&){});
 }
 void reset(){previous={};lastCamera={};for(auto& b:banks){b.count=0;b.overflow=false;}}
 void add(const Draw& d,const Pose& p){
  auto& b=banks[current];
  if(auto* e=b.find(d.refEHandle)){e->ambiguous=true;return;}
  if(b.count==8){b.overflow=true;return;}
  if(!ldgf_bridge::drawMatchesPose(d,p)||!d.bones||d.bones>ldgf_bridge::MaxBones)return;
  auto& e=b.items[b.count++];
  e.draw=d;e.pose.h=p.h;e.ambiguous=false;
  std::memcpy(e.pose.matrices,p.matrices,d.bones*48u);
 }
 // Read-only candidate at BeforePresent. Cannot advance history or authorize
 // visibility. The old bank only exists after a successful native receipt.
 bool preview(core::Source source,const Camera& c,unsigned entity,unsigned bone,Anchor& out){
  out={};
  if(!source.follows(previous)||!matches(source,c)||!matches(previous,lastCamera)||
     lastCamera.thread!=c.thread||banks[current].overflow||bone>=16)return false;
  auto* a=banks[current^1].find(entity);auto* b=banks[current].find(entity);
  if(!a||!b||!compatible(*a,*b))return false;
  float x,y,u,v;
  if(!project(lastCamera,a->pose,x,y,bone)||!project(c,b->pose,u,v,bone))return false;
  out={x-u,y-v,u,v,entity,bone};return true;
 }
 static bool compatible(const Entry& a,const Entry& b){
  const auto& x=a.draw;const auto& y=b.draw;
  return !a.ambiguous&&!b.ambiguous&&x.clientClass==y.clientClass&&
   x.kind==y.kind&&x.checksum==y.checksum&&x.lod==y.lod&&x.body==y.body&&
   x.skin==y.skin&&x.bones==y.bones&&x.studioFlags==y.studioFlags&&
   !std::memcmp(x.modelName,y.modelName,64);
 }
 // Call synchronously only after a successful original Present. Borrowed
 // arrays are valid only during visit. No stale reuse after skipped frames.
 template<class Visit>
 void commit(core::Source source,Visit visit){
  auto& b=banks[current];auto& old=banks[current^1];
  if(!source.valid()||b.overflow){reset();return;}
  if(source.follows(previous))for(unsigned i=0;i<b.count;++i){
   auto& e=b.items[i];auto* a=old.find(e.draw.refEHandle);
   if(a&&compatible(*a,e))visit(a->pose,e.pose);
  }
  previous=source;current^=1;old.count=0;old.overflow=false;
 }
};
}
