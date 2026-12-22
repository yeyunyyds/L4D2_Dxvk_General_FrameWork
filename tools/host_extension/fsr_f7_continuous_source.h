// SPDX-License-Identifier: MIT
#pragma once
// Continuous x86 F7 metadata -> Host primary Present association.
// NO GPU operations, native Acquire, world/HUD attribution, or FG admission.
// Only three owned metadata slots are resident, regardless of total runtime.
// A report count must never become an implicit lifetime/FG timeout. Source serials are observations, NOT Present tickets.
// The Host must explicitly retire its own metadata slot; it may never
// treat one of these slots as an image or GPU fence.
#include "../../integration/host_extension/f7_stage_witness.h"
#include "../../integration/host_extension/f7_prehud_witness.h"
#include <array>
#include <cstdint>
#include <limits>
namespace ldgf_f7_continuous {
inline constexpr std::uint32_t Slots=3;
inline constexpr std::uint32_t DiagnosticCheckpoint=ldgf_bridge::F7ContinuousCap;
enum class Result : std::uint8_t {
 Ignored,Accepted,Warmup,GapReset,Duplicate,OutOfOrder,Invalid,
 BadPresent,Backpressure,Stopped
};
struct Receipt {
 Result result=Result::Ignored;
 std::uint32_t slot=UINT32_MAX,hostGeneration=0,producerEpoch=0;
 std::uint32_t sourceThread=0,sourceWidth=0,sourceHeight=0;
 std::uint32_t stageUid=0,presentUid=0,preHudCandidateUid=0;
 bool preHudCandidate=false;
 std::uint64_t serial=0;
 float presentIntervalMs=0.f;
 bool resetHistory=true;
 // These cannot be established by transport metadata alone.
 bool worldVerified=false,preHudVerified=false,gpuLease=false,
      nativeAcquire=false,generatedPresent=false;
};
struct Counters {
 std::uint32_t offered=0,accepted=0,invalid=0,duplicates=0;
 std::uint32_t interrupted=0,gapResets=0,backpressure=0;
 std::uint32_t released=0,failedPresent=0;
};
class Gate {
 struct Slot {bool used=false,leased=false;Receipt data{};};
 std::array<Slot,Slots> entries_{};
 ldgf_bridge::F7StageWitness pending_{};
 std::uint32_t generation_=0,pendingUid_=0,beforeUid_=0;
 std::uint32_t lastEpoch_=0,lastThread_=0,lastWidth_=0,lastHeight_=0;
 std::uint64_t lastSerial_=0,lastNowNs_=0;
 bool waiting_=false,before_=false,history_=false,stopped_=false;
 bool gap_=true,preHudSeen_=false;
 std::uint32_t preHudUid_=0,lastProposal_=0,attempts_=0;
 Counters counters_{};
 static void bump(std::uint32_t& counter) noexcept {
  if(counter!=UINT32_MAX)++counter; // telemetry saturates, stream does not
 }
 void invalidate() noexcept {
  waiting_=before_=preHudSeen_=false;pending_={};
  pendingUid_=beforeUid_=preHudUid_=0;
  history_=false;gap_=true;lastNowNs_=0;
 }
public:
 bool stopped()const noexcept {return stopped_;}
 Counters counts()const noexcept{return counters_;}
 std::uint32_t liveSlots()const noexcept {
  std::uint32_t n=0;for(const auto& s:entries_)n+=unsigned(s.used);
  return n;
 }
 // Reset is safe only after the Host has confirmed that every metadata
 // consumer has released its slot. A pending record is not a GPU owner.
 bool reset(std::uint32_t nextGeneration) noexcept {
  if(!nextGeneration||liveSlots())return false;
  invalidate();
  generation_=nextGeneration;
  lastEpoch_=lastThread_=lastWidth_=lastHeight_=0;lastSerial_=0;
  stopped_=false;return true;
 }
 void stop()noexcept{stopped_=true;invalidate();}
 // Same-generation source metadata MUST be strictly increasing; two
 // post-scene hooks before one primary Present keep the FIRST candidate.
 Result offer(std::uint32_t gen,std::uint32_t uid,
              const ldgf_bridge::F7StageWitness& f)noexcept {
  if(stopped_)return Result::Stopped;
  if(!gen||!uid||f.version!=ldgf_bridge::F7StageVersion||
     f.stage!=ldgf_bridge::F7AfterScene||!f.epoch||!f.thread||
     !f.serial||f.flags!=1||f.width<64||f.height<64||
     f.width>4096||f.height>4096){
   bump(counters_.invalid);return Result::Invalid;
  }
  if(generation_&&gen!=generation_){
   // Host generation cannot cross an in-flight metadata owner.
   if(liveSlots())return Result::Backpressure;
   invalidate();lastEpoch_=lastThread_=lastWidth_=lastHeight_=0;lastSerial_=0;
  }
  generation_=gen;
  if(waiting_){
   // Multiple source callbacks in the same present: preserve first
   // stage and its exact Host UID, never replace with a later phase.
   bump(counters_.duplicates);return Result::Duplicate;
  }
  if(lastSerial_&&f.epoch==lastEpoch_&&f.serial<=lastSerial_){
   bump(counters_.invalid);return Result::OutOfOrder;
  }
  if(lastEpoch_&&
     (f.epoch!=lastEpoch_||f.thread!=lastThread_||
      f.width!=lastWidth_||f.height!=lastHeight_||
      f.serial!=lastSerial_+1)){
   invalidate();bump(counters_.gapResets);
  }
  lastEpoch_=f.epoch;lastThread_=f.thread;
  lastWidth_=f.width;lastHeight_=f.height;
  lastSerial_=f.serial;
  pending_=f;pendingUid_=uid;waiting_=true;lastProposal_=uid;attempts_=0;
  before_=preHudSeen_=false;preHudUid_=0;
  bump(counters_.offered);
  return Result::Accepted;
 }
 // A Type10 producer callback was observed before its Draw*.
 // This is NOT a certified UI classifier nor a completed GPU copy.
 // Only the FIRST candidate after the exact accepted Type8 may bind.
 bool preHudCandidate(std::uint32_t gen,std::uint32_t uid,
                      const ldgf_bridge::F7PreHudWitness& f,
                      std::uint32_t* acceptedStageUid=nullptr)noexcept{
  if(!waiting_||before_||preHudSeen_||gen!=generation_||
     !pendingUid_||uid<=lastProposal_||attempts_>=4||
     f.version!=ldgf_bridge::F7PreHudVersion||
     f.flags!=ldgf_bridge::F7PreHudCandidateFlags||
     !ldgf_bridge::f7DisplayColor(f.format)||
     f.drawKind<1||f.drawKind>4||
     f.epoch!=pending_.epoch||f.thread!=pending_.thread||
     f.serial!=pending_.serial||f.width!=pending_.width||
     f.height!=pending_.height)return false;
  preHudSeen_=true;preHudUid_=uid;lastProposal_=uid;++attempts_;
  if(acceptedStageUid)*acceptedStageUid=pendingUid_;
  return true;
 }
 // Only call on a confirmed different backend target, before any copy.
 bool discardDifferentTarget(std::uint32_t gen,std::uint32_t stage,std::uint32_t uid) noexcept {
  if(!waiting_||before_||!preHudSeen_||gen!=generation_||stage!=pendingUid_||uid!=preHudUid_)return false;
  preHudSeen_=false;preHudUid_=0;return true;
 }
 bool before(std::uint32_t gen,std::uint32_t uid)noexcept {
  if(!waiting_||before_||gen!=generation_||
     !uid||uid<=pendingUid_){
   if(waiting_){invalidate();bump(counters_.interrupted);}
   return false;
  }
  before_=true;beforeUid_=uid;return true;
 }
 Receipt after(std::uint32_t gen,std::uint32_t uid,
               bool actualPrimaryPresentSucceeded,
               std::uint64_t monotonicNowNs)noexcept {
  Receipt r{};
  if(!waiting_)return r;
  r.hostGeneration=generation_;r.producerEpoch=pending_.epoch;
  r.sourceThread=pending_.thread;
  r.sourceWidth=pending_.width;r.sourceHeight=pending_.height;
  r.serial=pending_.serial;r.stageUid=pendingUid_;r.presentUid=uid;
  r.preHudCandidate=preHudSeen_;r.preHudCandidateUid=preHudUid_;
  if(!before_||gen!=generation_||uid!=beforeUid_||
     !actualPrimaryPresentSucceeded||!monotonicNowNs){
   r.result=Result::BadPresent;
   bump(counters_.failedPresent);invalidate();
   return r;
  }
  std::uint32_t freeSlot=UINT32_MAX;
  for(std::uint32_t i=0;i<Slots;++i)
   if(!entries_[i].used){freeSlot=i;break;}
  if(freeSlot==UINT32_MAX){
   r.result=Result::Backpressure;bump(counters_.backpressure);
   invalidate();return r;
  }
  const bool hasPrev=history_&&!gap_&&lastNowNs_&&
                      monotonicNowNs>lastNowNs_;
  if(hasPrev){
   const double ms=double(monotonicNowNs-lastNowNs_)/1000000.0;
   if(ms>=1.0&&ms<=250.0){
    r.presentIntervalMs=static_cast<float>(ms);
    r.resetHistory=false;r.result=Result::Accepted;
   }else{
    r.result=Result::GapReset;bump(counters_.gapResets);
   }
  }else{
   r.result=Result::Warmup;
  }
  if(r.resetHistory)bump(counters_.gapResets);
  r.slot=freeSlot;
  entries_[freeSlot]={true,false,r};
  bump(counters_.accepted);
  history_=true;gap_=false;lastNowNs_=monotonicNowNs;
  waiting_=before_=preHudSeen_=false;pending_={};
  pendingUid_=beforeUid_=preHudUid_=0;
  return r;
 }
 bool acquire(std::uint32_t slot,Receipt& out)noexcept {
  out={};
  if(slot>=Slots||!entries_[slot].used||entries_[slot].leased)return false;
  entries_[slot].leased=true;out=entries_[slot].data;
  return true;
 }
 bool retire(std::uint32_t slot,std::uint32_t gen,
             std::uint64_t serial)noexcept {
  if(slot>=Slots||!entries_[slot].used||!entries_[slot].leased||
     entries_[slot].data.hostGeneration!=gen||
     entries_[slot].data.serial!=serial)return false;
  entries_[slot]={};bump(counters_.released);return true;
 }
};
} // namespace ldgf_f7_continuous
