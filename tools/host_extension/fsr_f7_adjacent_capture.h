// SPDX-License-Identifier: MIT
#pragma once
// Diagnostic-only proof of consecutive Host primary Presents after sampled F7.
// No GPU ownership and NO FSR3 admission. Source F7 serial alone is not a frame.
#include "fsr_f7_stage_probe.h"
#include <cstdint>
namespace ldgf_f7_adjacent {
enum class Reason : uint32_t {
 First=0, Adjacent=1, AwaitPresent=2, NoPair=3, WrongGeneration=4,
 WrongSourceSerial=5, SkippedPresent=6, Stopped=7, BadIdentity=8
};
class Gate {
 uint32_t generation_=0,stageUid_=0,hostAfterFrame_=0,captures_=0;
 uint64_t serial_=0;
 bool waiting_=false,armed_=false,stopped_=false;
public:
 Reason inspect(uint32_t gen,uint32_t uid,uint64_t serial,
                uint32_t successfulPresents)const noexcept {
  if(stopped_||captures_>=3)return Reason::Stopped;
  if(!gen||!uid||!serial)return Reason::BadIdentity;
  if(waiting_)return Reason::AwaitPresent;
  if(!captures_)return Reason::First;
  if(!armed_)return Reason::NoPair;
  if(gen!=generation_)return Reason::WrongGeneration;
  if(uid<=stageUid_)return Reason::BadIdentity;
  if(serial!=serial_+1)return Reason::WrongSourceSerial;
  if(successfulPresents!=hostAfterFrame_)return Reason::SkippedPresent;
  return Reason::Adjacent;
 }
 void captured(uint32_t gen,uint32_t uid,uint64_t serial)noexcept {
  generation_=gen;stageUid_=uid;serial_=serial;
  ++captures_;waiting_=true;armed_=false;
 }
 bool afterPresent(const ldgf_f7_stage::Receipt& r,
                   uint32_t successfulPresentsBefore,
                   bool presentSucceeded)noexcept {
  if(!waiting_)return false;
  const bool accepted=presentSucceeded&&r.seen&&r.ordered&&
   r.backendOk&&r.stageComplete&&r.presentComplete&&
   r.sameDepth&&r.sameExtent&&r.hostGeneration==generation_&&
   r.stageUid==stageUid_&&r.producerSerial==serial_;
  waiting_=false;
  armed_=accepted;
  if(accepted)hostAfterFrame_=successfulPresentsBefore+1;
  else stopped_=true;
  return accepted;
 }
 // A Reset before the first GPU attempt is normal (menu -> map). Permit
 // a fresh Gate only when no private GPU work was attempted and no fault
 // was observed. Never rearm an interrupted or partly captured history.
 bool rearmAfterSuccessfulReset(uint32_t gpuAttempts,bool gpuFaulted)noexcept {
  if(gpuAttempts||gpuFaulted||captures_||waiting_){
   stop();return false;
  }
  *this=Gate{};
  return true;
 }
 void stop()noexcept {stopped_=true;armed_=false;}
 uint32_t captures()const noexcept{return captures_;}
 bool awaitingPresent()const noexcept{return waiting_;}
 bool armed()const noexcept{return armed_;}
 bool stopped()const noexcept{return stopped_;}
};
} // namespace ldgf_f7_adjacent
