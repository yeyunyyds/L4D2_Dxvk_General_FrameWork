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
} // namespace ldgf_fsr_lease
