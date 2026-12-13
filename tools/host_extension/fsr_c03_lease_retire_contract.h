// SPDX-License-Identifier: MIT
#pragma once
// Strict GPU-consumer lease retirement, independent of source-fence CPU
// polling. This grants permission to decrement a *GPU consumer count*
// after its independent conversion fence; it does NOT retire any source
// Snapshot, release DXVK pins, or authorize native Layer/FFX Present.
#include <cstdint>
namespace ldgf_c03_lease_retire {
enum class Stage:std::uint8_t { Free,AwaitPresent,CopyPending,Ready,Quarantined };
enum class Decision:std::uint8_t {
 Missing,ConsumerFencePending,WrongSourceIdentity,WrongPresent,
 UnavailableSource,ConsumerCountMissing,ConsumerReleased
};
struct Stamp {
 Stage stage=Stage::Free;
 std::uint32_t generation=0,epoch=0,stageUid=0,presentUid=0;
 std::uint64_t serial=0;
 bool presentConfirmed=false,ownerPresent=false;
 std::uint32_t consumers=0;
};
struct Retained {
 std::uint32_t generation=0,epoch=0,expectedPresentUid=0;
 std::uint64_t oldSerial=0,newSerial=0;
 bool early=false,sourceQueueOrdered=false;
};
// Converter fence is a separate (later) submission on the exact queue,
// proved by submit/poll in the native adapter. A CPU source copy fence
// may still be unobserved, so allow CopyPending for the *new* source.
// No source image can be destroyed until its own fences independently
// retire and Snapshot::asyncReady() confirms return.
inline Decision assess(const Stamp& old,const Stamp& current,
                       const Retained& pair,
                       bool converterFenceRetired)noexcept{
 if(!pair.generation||!pair.epoch||!pair.oldSerial||
    !pair.newSerial||pair.newSerial!=pair.oldSerial+1u)
   return Decision::Missing;
 if(!converterFenceRetired)return Decision::ConsumerFencePending;
 if(old.generation!=pair.generation||current.generation!=pair.generation||
    old.epoch!=pair.epoch||current.epoch!=pair.epoch||
    old.serial!=pair.oldSerial||current.serial!=pair.newSerial||
    old.stageUid>=current.stageUid)
   return Decision::WrongSourceIdentity;
 if(!old.presentConfirmed||old.stage!=Stage::Ready||
    !old.ownerPresent||!current.ownerPresent||
    !current.presentConfirmed||!current.presentUid||
    current.presentUid<=current.stageUid)
   return Decision::UnavailableSource;
 if(pair.early){
  if(!pair.expectedPresentUid||
     current.presentUid!=pair.expectedPresentUid||
     old.presentUid>=pair.expectedPresentUid)
    return Decision::WrongPresent;
  if(current.stage!=Stage::CopyPending&&current.stage!=Stage::Ready)
    return Decision::UnavailableSource;
 }else{
  if(pair.expectedPresentUid||pair.sourceQueueOrdered||
     current.stage!=Stage::Ready)
    return Decision::UnavailableSource;
 }
 if(!old.consumers||!current.consumers)
   return Decision::ConsumerCountMissing;
 return Decision::ConsumerReleased;
}
} // namespace ldgf_c03_lease_retire
