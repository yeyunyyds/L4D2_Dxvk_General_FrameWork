// SPDX-License-Identifier: MIT
#pragma once
#include "../../integration/host_extension/f7_stage_witness.h"
#include "../../integration/host_extension/f7_camera_witness.h"
#include "../../integration/host_extension/f7_prehud_witness.h"
#include "../../integration/host_extension/studio_draw_wire.h"
#include "../../integration/host_extension/c50_private.h"
#include "../core/frame.h"
#include "pose_history.h"
namespace ldgf::hev2 {
// Bounded by one Host render interval. No owning COM, pixel or mesh references.
// A validated camera packet is not evidence of hardware depth alignment.
// A paired Studio message does not identify DirectSpan GPU draws.
struct Inputs {
 ldgf_bridge::F7EngineCameraWitness camera{};
 ldgf_bridge::F7StageWitness stage{};
 ldgf_bridge::F7PreHudWitness candidate{};
 ldgf_bridge::StudioDraw draw{};
 bool haveDraw=false,post=false,bad=false;
 // A draw remains ambiguous even when one of its pose packets was lost.
 // Track observed draws separately from successfully paired poses.
 uint32_t seen[8]{}; unsigned seenCount{};
 bool repeated{};
 void noteDraw(PoseHistory& history)noexcept{
  repeated=false;
  auto& bank=history.banks[history.current];
  for(unsigned i=0;i<seenCount;++i)if(seen[i]==draw.refEHandle){
   repeated=true;
   if(auto* entry=bank.find(draw.refEHandle))entry->ambiguous=true;
   return;
  }
  if(seenCount==8){bank.overflow=true;repeated=true;return;}
  seen[seenCount++]=draw.refEHandle;
 }
 // Only observed FIFO draws count. DirectSpan may be invisible, so even
 // one match is a bracket candidate, never proof of UI composition.
 uint64_t bracketDraw{};
 bool bracketClosed{},bracketAmbiguous{};
 void observeDraw(uint64_t id,bool before,bool valid)noexcept{
  if(post||proposals!=1)return;
  if(!id||!valid||bracketClosed||(before?bracketDraw!=0:bracketDraw!=id)){
   bracketAmbiguous=true;return;
  }
  if(before)bracketDraw=id;
  else bracketClosed=true;
 }
 bool bracket()const noexcept{
  return post&&!bad&&proposals==1&&bracketClosed&&!bracketAmbiguous&&bracketDraw;
 }
 unsigned paired=0,proposals=0,proposalFormat=0;
 template<class A,class B>
 static bool same(const A& a,const B& b)noexcept{
  return a.epoch&&a.epoch==b.epoch&&a.thread==b.thread&&a.serial==b.serial&&
         a.width==b.width&&a.height==b.height;
 }
 bool accept(uint32_t type,const void* bytes,uint32_t size,PoseHistory* history=nullptr)noexcept{
  using namespace ldgf_bridge;
  if(bad)return false;
  bool ok=true;
  switch(type){
   case F7EngineCameraType:
    ok=!camera.epoch&&!stage.epoch&&f7Camera(bytes,size,camera);
    break;
   case F7StageType:
    ok=!stage.epoch&&f7Stage(bytes,size,stage)&&(!camera.epoch||same(camera,stage));
    break;
   case F7PreHudType:{
    // C22 probes eligible draws 1, 8, 32, 128 on census intervals.
    // Multiple valid proposals preserve the stage but cannot identify a HUD draw.
    F7PreHudWitness next{};
    const unsigned limit=stage.serial%128==0?4u:1u;
    ok=!post&&proposals<limit&&f7PreHud(bytes,size,next)&&same(stage,next)&&
       (!proposals||proposalFormat==next.format);
    if(ok){
     if(++proposals==1){candidate=next;proposalFormat=next.format;}
     else candidate={};
    }
    break;
   }
   case c50::postType:{
    F7PreHudWitness after{};
    ok=proposals==1&&!post&&f7PreHud(bytes,size,after)&&same(candidate,after)&&
       candidate.format==after.format&&candidate.drawKind==after.drawKind;
    post=ok;break;
   }
   case StudioDrawType:
    haveDraw=studioDraw(bytes,size,draw);ok=haveDraw;
    if(ok&&history)noteDraw(*history);
    break;
   case VerifiedPoseType:{
    Pose pose{};
    ok=verifiedPose(bytes,size,pose);
    if(ok&&haveDraw&&drawMatchesPose(draw,pose)){++paired;if(history&&!repeated)history->add(draw,pose);}
    haveDraw=false;break;
   }
   default:break;
  }
  if(!ok)bad=true;
  return ok;
 }
 core::Source source(uint64_t generation)const noexcept{
  if(bad||!stage.epoch)return {};
  return {generation,stage.epoch,stage.serial,stage.width,stage.height};
 }
};
}
