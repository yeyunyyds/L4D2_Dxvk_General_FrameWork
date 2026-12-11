// SPDX-License-Identifier: MIT
#pragma once
#include "../../integration/host_extension/f7_stage_witness.h"
#include "fsr_phase_surface_probe.h"
#include <cstdint>

// The Host sees a received callback, NOT the game's real render stage.
// A GPU copy/lease must NEVER be admitted by this read-only tracker.
namespace ldgf_f7_stage {
using Pair=ldgf_phase_surface::Pair;
struct Receipt {
 bool seen=false,ordered=false,backendOk=false,stageComplete=false;
 bool presentComplete=false,sameColor=false,sameDepth=false;
 bool sameExtent=false,sameFormats=false;
 uint32_t hostGeneration=0,stageUid=0,presentUid=0,producerEpoch=0;
 uint64_t producerSerial=0;
 bool worldVerified=false,preHudVerified=false,depthPixelsVerified=false;
 bool gpuLease=false,fsrDispatch=false;
};
class Gate {
 static constexpr uint32_t Limit=24;
 uint32_t generation_=0,stageUid_=0,presentUid_=0,epoch_=0,lastEpoch_=0;
 uint32_t offered_=0,paired_=0,complete_=0,invalid_=0;
 uint64_t serial_=0,lastSerial_=0;
 bool pending_=false,before_=false;
 Pair stage_{},present_{};
 void clear()noexcept{
  generation_=stageUid_=presentUid_=epoch_=0;serial_=0;
  pending_=before_=false;stage_={};present_={};
 }
public:
 void reset()noexcept{*this=Gate{};}
 bool wants()const noexcept{return offered_<Limit;}
 bool hasPending()const noexcept{return pending_&&!before_;}
 bool observe(uint32_t gen,uint32_t uid,
              const ldgf_bridge::F7StageWitness& e,const Pair& pair)noexcept{
  if(!wants()||!gen||!uid||e.version!=ldgf_bridge::F7StageVersion||
     e.stage!=ldgf_bridge::F7AfterScene||!e.epoch||!e.serial||e.flags!=1||
     e.width<64||e.height<64||e.width>4096||e.height>4096||
     (lastEpoch_==e.epoch&&e.serial<=lastSerial_)){
   ++invalid_;return false;
  }
  if(pending_)++invalid_; // previous stage did not get a Present
  clear();
  generation_=gen;stageUid_=uid;epoch_=lastEpoch_=e.epoch;
  serial_=lastSerial_=e.serial;stage_=pair;pending_=true;++offered_;
  return true;
 }
 bool before(uint32_t gen,uint32_t uid,const Pair& pair)noexcept{
  if(!pending_)return false;
  if(gen!=generation_||!uid||uid<=stageUid_||before_){
   ++invalid_;clear();return false;
  }
  before_=true;presentUid_=uid;present_=pair;return true;
 }
 Receipt after(uint32_t gen,uint32_t uid,bool successAndOrdered)noexcept{
  Receipt r{};
  if(!pending_||!before_)return r;
  r.seen=true;r.hostGeneration=generation_;r.stageUid=stageUid_;
  r.presentUid=presentUid_;r.producerEpoch=epoch_;
  r.producerSerial=serial_;r.ordered=gen==generation_&&uid==presentUid_;
  r.backendOk=r.ordered&&successAndOrdered;
  r.stageComplete=stage_.full();r.presentComplete=present_.full();
  if(r.backendOk&&r.stageComplete&&r.presentComplete){
   r.sameColor=stage_.color.id==present_.color.id;
   r.sameDepth=stage_.depth.id==present_.depth.id;
   r.sameExtent=stage_.color.width==present_.color.width&&
    stage_.color.height==present_.color.height&&
    stage_.depth.width==present_.depth.width&&
    stage_.depth.height==present_.depth.height;
   r.sameFormats=stage_.color.format==present_.color.format&&
    stage_.depth.format==present_.depth.format;
   ++complete_;
  }
  if(r.backendOk)++paired_;else ++invalid_;
  clear();return r;
 }
 uint32_t offered()const noexcept{return offered_;}
 uint32_t paired()const noexcept{return paired_;}
 uint32_t complete()const noexcept{return complete_;}
 uint32_t invalid()const noexcept{return invalid_;}
};
}
