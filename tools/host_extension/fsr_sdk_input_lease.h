// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

// An explicit owner-bound contract for allowing an FSR command recording.
// No user-supplied marker or mere image handle can certify these fields.
// Caller must independently prove source and queue/barrier semantics.
namespace ldgf_fsr_lease {
enum Bit:uint32_t {
 SameDevice=1u<<0,
 FencedCopies=1u<<1,
 UniqueImages=1u<<2,
 MonotonicPresent=1u<<3,
 VerifiedWorldBoundary=1u<<4,
 VerifiedUiBoundary=1u<<5,
 CorrectSourceLayouts=1u<<6,
 ConsumerQueueLease=1u<<7,
 OutputWritable=1u<<8,
 OwnerLifetimePinned=1u<<9
};
constexpr uint32_t All=SameDevice|FencedCopies|UniqueImages|
 MonotonicPresent|VerifiedWorldBoundary|VerifiedUiBoundary|
 CorrectSourceLayouts|ConsumerQueueLease|OutputWritable|OwnerLifetimePinned;
constexpr uint32_t Semantic=VerifiedWorldBoundary|VerifiedUiBoundary;
struct Evidence {
 uint32_t generation=0,view=0;
 uint64_t presentTicket=0;
 uint64_t deviceIdentity=0,queueIdentity=0;
 uint32_t passed=0;
};
enum class Decision:uint32_t {Refused=0,Eligible=1};
class Admission {
 bool used_=false;
 uint32_t generation_=0;
 uint64_t ticket_=0;
public:
 uint32_t missing(const Evidence& e) const noexcept {
  uint32_t failed=All & ~e.passed;
  if(used_&&(e.generation!=generation_||
             e.presentTicket<=ticket_))failed|=MonotonicPresent;
  if(!e.generation||!e.view||!e.presentTicket||
     !e.deviceIdentity||!e.queueIdentity)failed|=SameDevice;
  if(!e.deviceIdentity||!e.queueIdentity)failed|=ConsumerQueueLease;
  return failed;
 }
 Decision inspect(const Evidence& e) const noexcept {
  return !used_&&missing(e)==0?Decision::Eligible:Decision::Refused;
 }
 bool commit(const Evidence& e) noexcept {
  if(inspect(e)!=Decision::Eligible)return false;
  used_=true;generation_=e.generation;ticket_=e.presentTicket;
  return true;
 }
 bool spent() const noexcept {return used_;}
 // A new admission object is required on Reset. No in-place rearming.
};
// Multi-frame, receipt-only continuity owner for a later SDK consumer.
// A monotonic observed pair is NOT a semantically qualified source pair.
// Missing proof from the preceding frame must never be retroactively
// satisfied by a fully qualified current frame.
enum class StreamState:uint32_t { Refused=0, Seed=1, ObservedPair=2, QualifiedPair=3 };
struct StreamReceipt {
 StreamState state=StreamState::Refused;
 uint32_t previousMissing=All,currentMissing=All;
 bool poisoned=false;
 bool sdkEligible() const noexcept{return state==StreamState::QualifiedPair;}
};
class Stream {
 Evidence previous_{};
 bool have_=false,poisoned_=false;
 uint32_t observed_=0;
 static constexpr uint32_t maxObserved=120;
 static bool valid(const Evidence& e) noexcept {
  return e.generation&&e.view&&e.presentTicket&&e.deviceIdentity&&e.queueIdentity;
 }
 static uint32_t missingLocal(const Evidence& e) noexcept {
  uint32_t m=All&~e.passed;
  if(!valid(e))m|=SameDevice|ConsumerQueueLease;
  return m;
 }
public:
 StreamReceipt observe(const Evidence& e) noexcept {
  StreamReceipt result{};
  result.currentMissing=missingLocal(e);
  result.previousMissing=have_?missingLocal(previous_):All;
  if(poisoned_||observed_>=maxObserved||!valid(e)){
   poisoned_=true;result.poisoned=true;return result;
  }
  if(have_){
   if(previous_.generation!=e.generation||
      previous_.view==UINT32_MAX||e.view!=previous_.view+1||
      e.presentTicket<=previous_.presentTicket||
      previous_.deviceIdentity!=e.deviceIdentity||
      previous_.queueIdentity!=e.queueIdentity){
    poisoned_=true;result.poisoned=true;return result;
   }
   result.state=!(result.currentMissing|result.previousMissing)?
     StreamState::QualifiedPair:StreamState::ObservedPair;
  }else result.state=StreamState::Seed;
  previous_=e;have_=true;++observed_;
  return result;
 }
 // Present still advances on a dropped/backpressured capture. Never turn
 // that real frame into an eligible FSR history sample. Advancing with
 // every proof bit cleared also disqualifies the next adjacent SDK pair.
 StreamReceipt observeDropped(const Evidence& identity) noexcept {
  Evidence unavailable=identity;
  unavailable.passed=0u;
  return observe(unavailable);
 }
 bool poisoned()const noexcept{return poisoned_;}
 uint32_t observedFrames()const noexcept{return observed_;}
 // Must be called from explicit device reset/session teardown only.
 void reset()noexcept{previous_={};have_=poisoned_=false;observed_=0;}
};

} // namespace ldgf_fsr_lease
