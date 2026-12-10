// SPDX-License-Identifier: MIT
#pragma once
#include "../../integration/host_extension/frame_envelope.h"
#include <cstdint>

// A *transport-only* three-phase claim audit. Producer packets can be forged
// or mislabelled, so even a complete record is NOT a verified world, pre-HUD,
// depth, GPU image, camera provenance or FSR3 input lease. No GPU calls here.
namespace ldgf_world_phase_audit {
enum class Stage : uint32_t {
 Empty=0, Main=1, Depth=2, BeforeHud=3, PresentPending=4, Refused=5
};
enum class Observation : uint32_t {
 Ignored=0, AcceptedMain=1, AcceptedDepth=2, AcceptedBeforeHud=3,
 Rejected=4, Invalidated=5
};
struct Receipt {
 uint32_t hostGeneration=0;
 uint32_t cameraView=0, cameraUid=0, width=0, height=0, presentUid=0;
 uint64_t producer=0, frame=0;
 uint32_t producerGeneration=0;
 bool transportOrdered=false;
 // These are ALWAYS false. Envelopes are untrusted claims, never source proof.
 bool producerAuthenticated=false, worldRenderVerified=false;
 bool colorGpuOwned=false, depthGpuOwned=false, sdkDispatch=false;
};
class Gate {
 Stage stage_=Stage::Empty;
 uint32_t hostGeneration_=0,cameraView_=0,cameraUid_=0,width_=0,height_=0;
 uint32_t lastMessageUid_=0,pendingPresentUid_=0,producerGeneration_=0;
 uint64_t producer_=0,frame_=0,lastFrame_=0,lastSequence_=0;
 uint64_t frameProducer_=0,frameNumber_=0;
 bool hasCamera_=false;
 uint32_t completed_=0,rejected_=0,cameras_=0,packets_=0;
 void refuse() noexcept {
  stage_=Stage::Refused;pendingPresentUid_=0;++rejected_;
 }
public:
 void reset() noexcept {*this=Gate{};}
 void camera(uint32_t hostGeneration,uint32_t view,uint32_t width,
             uint32_t height,uint32_t messageUid) noexcept {
  // Another camera boundary invalidates any partially assembled frame.
  if(stage_!=Stage::Empty&&stage_!=Stage::Refused)++rejected_;
  stage_=Stage::Empty;pendingPresentUid_=0;
  ++cameras_;
  hostGeneration_=hostGeneration;cameraView_=view;cameraUid_=messageUid;
  width_=width;height_=height;lastMessageUid_=messageUid;
  hasCamera_=hostGeneration&&view&&width>=64&&height>=64&&
     width<=16384&&height<=16384&&messageUid;
 }
 void malformed() noexcept {++packets_;refuse();}
 Observation observe(const ldgf_bridge::FrameEnvelope& e,
                     uint32_t messageUid) noexcept {
  if(e.kind==ldgf_bridge::FrameObservedView)
   return Observation::Ignored;
  ++packets_; // existing view correlation has its own gate
  if(e.kind==ldgf_bridge::FrameInvalidate){
   stage_=Stage::Empty;hasCamera_=false;pendingPresentUid_=0;
   return Observation::Invalidated;
  }
  if(!ldgf_bridge::frameEnvelope(&e,sizeof(e),scratch_)||
     !hasCamera_||stage_==Stage::Refused||
     !messageUid||messageUid<=lastMessageUid_||
     e.view!=cameraView_||e.width!=width_||e.height!=height_||
     e.flags!=0){
   refuse();return Observation::Rejected;
  }
  if(stage_==Stage::Empty){
   if(e.kind!=ldgf_bridge::FrameMain||
      (producer_&&e.producer!=producer_)||
      (producerGeneration_&&e.generation!=producerGeneration_)||
      (lastFrame_&&e.frame<=lastFrame_)||
      (lastSequence_&&e.sequence<=lastSequence_)){
    refuse();return Observation::Rejected;
   }
   stage_=Stage::Main;frameProducer_=e.producer;frameNumber_=e.frame;
   producer_=e.producer;producerGeneration_=e.generation;
  }else{
   if((stage_!=Stage::Main||e.kind!=ldgf_bridge::FrameWorldDepth)&&
      (stage_!=Stage::Depth||e.kind!=ldgf_bridge::FrameBeforeHud)){
    refuse();return Observation::Rejected;
   }
   if(e.producer!=frameProducer_||e.generation!=producerGeneration_||
      e.frame!=frameNumber_||e.sequence<=lastSequence_){
    refuse();return Observation::Rejected;
   }
   stage_=stage_==Stage::Main?Stage::Depth:Stage::BeforeHud;
  }
  lastMessageUid_=messageUid;lastSequence_=e.sequence;
  return stage_==Stage::Main?Observation::AcceptedMain:
    stage_==Stage::Depth?Observation::AcceptedDepth:
    Observation::AcceptedBeforeHud;
 }
 bool beforePresent(uint32_t uid) noexcept {
  if(!uid||stage_!=Stage::BeforeHud){
   if(stage_!=Stage::Empty&&stage_!=Stage::Refused)refuse();
   return false;
  }
  stage_=Stage::PresentPending;pendingPresentUid_=uid;
  return true;
 }
 Receipt afterPresent(uint32_t uid,bool successfulAndOrdered) noexcept {
  Receipt r{};
  if(stage_!=Stage::PresentPending)return r;
  if(!uid||uid!=pendingPresentUid_||!successfulAndOrdered){
   refuse();return r;
  }
  r.hostGeneration=hostGeneration_;r.cameraView=cameraView_;
  r.cameraUid=cameraUid_;r.width=width_;r.height=height_;
  r.producer=producer_;r.producerGeneration=producerGeneration_;
  r.frame=frameNumber_;r.presentUid=uid;r.transportOrdered=true;
  ++completed_;lastFrame_=frameNumber_;
  stage_=Stage::Empty;pendingPresentUid_=0;hasCamera_=false;
  return r;
 }
 Stage stage()const noexcept{return stage_;}
 uint32_t completed()const noexcept{return completed_;}
 uint32_t rejected()const noexcept{return rejected_;}
 uint32_t cameras()const noexcept{return cameras_;}
 uint32_t packets()const noexcept{return packets_;}
private:
 ldgf_bridge::FrameEnvelope scratch_{};
};
} // namespace ldgf_world_phase_audit
