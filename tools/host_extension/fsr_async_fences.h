// SPDX-License-Identifier: MIT
#pragma once
// Bounded asynchronous Vulkan-resource lifetime contract. A Ready copy means
// its producer fence signaled, NOT that native scene phases, UI separation,
// image layout or FSR3 input semantics have been independently certified.
// This header owns only identities; the runtime owner retains VkImage,
// command buffer, VkFence and descriptor lifetime until release succeeds.
#include <array>
#include <cstdint>
#include <limits>

namespace ldgf_fsr_async {
constexpr uint32_t slots=3u;
enum class Phase:uint8_t {
 Free, Reserved, CopyPending, CopyReady, ConsumerPending, ConsumerReady,
 Quarantined
};
enum class Fence:uint8_t { NotReady, Signaled, Error };
struct Identity {
 uint32_t generation=0,view=0;
 uint64_t presentUid=0,device=0,queue=0;
 bool valid()const noexcept {
  return generation&&view&&presentUid&&device&&queue;
 }
};
struct Ticket {
 uint32_t slot=std::numeric_limits<uint32_t>::max();
 uint64_t serial=0;
 explicit operator bool()const noexcept{return slot<slots&&serial!=0;}
};
class Ring {
 struct Item {Identity key{};Phase phase=Phase::Free;uint64_t serial=0;};
 std::array<Item,slots> items_{};
 Identity latest_{};
 bool have_=false,poisoned_=false;
 uint64_t nextSerial_=1;
 Item* lookup(Ticket t)noexcept {
  if(!t||items_[t.slot].serial!=t.serial||
     items_[t.slot].phase==Phase::Free)return nullptr;
  return &items_[t.slot];
 }
 void poisonAll()noexcept {
  poisoned_=true;
  for(auto& x:items_)if(x.phase!=Phase::Free)x.phase=Phase::Quarantined;
 }
public:
 bool poisoned()const noexcept{return poisoned_;}
 uint32_t occupied()const noexcept{
  uint32_t n=0;for(const auto& x:items_)if(x.phase!=Phase::Free)++n;
  return n;
 }
 Phase state(Ticket t)noexcept {
  const auto* item=lookup(t);
  return item?item->phase:Phase::Quarantined;
 }
 Ticket reserve(const Identity& key)noexcept{
  if(poisoned_)return {};
  if(!key.valid()||nextSerial_==UINT64_MAX){
   poisonAll();return {};
  }
  if(have_&&(latest_.generation!=key.generation||
    latest_.view==UINT32_MAX||key.view!=latest_.view+1u||
    key.presentUid<=latest_.presentUid||
    key.device!=latest_.device||key.queue!=latest_.queue)){
   poisonAll();return {};
  }
  for(uint32_t i=0;i<slots;++i)if(items_[i].phase==Phase::Free){
   auto& item=items_[i];
   item.key=key;item.phase=Phase::Reserved;item.serial=nextSerial_++;
   latest_=key;have_=true;
   return {i,item.serial};
  }
  // A full ring is backpressure, not permission to recycle an unretired
  // frame. The caller must drop/stop producing or retry the same identity.
  return {};
 }
 // A real Present may still advance while all private images remain GPU-owned.
 // Record exactly one deliberately uncaptured frame without fabricating a
 // source lease or relaxing the next frame's strict sequence check.
 // Only legal at actual capacity; no slot or ticket is changed.
 bool skipAtCapacity(const Identity& key)noexcept {
  if(poisoned_)return false;
  if(occupied()!=slots||!have_||!key.valid()||
     latest_.generation!=key.generation||latest_.view==UINT32_MAX||
     key.view!=latest_.view+1u||
     key.presentUid<=latest_.presentUid||
     key.device!=latest_.device||key.queue!=latest_.queue){
   poisonAll();return false;
  }
  latest_=key;
  return true;
 }
 // A reserved slot may be released ONLY if no native source transition,
 // GPU submission or other external owner operation was attempted.
 // An ordinary preflight failure must not quarantine unsubmitted images.
 // Keep latest_ advanced: a skipped/failed Present is still not a
 // reusable temporal frame identity.
 bool cancelUnsubmitted(Ticket t)noexcept {
  auto* item=lookup(t);
  if(poisoned_||!item||item->phase!=Phase::Reserved)return false;
  *item={};return true;
 }
 bool submitted(Ticket t,bool recordedAndQueued)noexcept{
  auto* item=lookup(t);
  if(poisoned_||!item||item->phase!=Phase::Reserved){
   poisonAll();return false;
  }
  if(!recordedAndQueued){poisonAll();return false;}
  item->phase=Phase::CopyPending;return true;
 }
 bool copyFence(Ticket t,Fence status)noexcept{
  auto* item=lookup(t);
  if(poisoned_||!item||item->phase!=Phase::CopyPending){
   poisonAll();return false;
  }
  if(status==Fence::NotReady)return false;
  if(status==Fence::Error){poisonAll();return false;}
  item->phase=Phase::CopyReady;return true;
 }
 // If the copy is diagnostic-only and no GPU consumer was submitted,
 // the owner may release it after its producer fence has retired.
 bool discardCompleted(Ticket t)noexcept{
  auto* item=lookup(t);
  if(poisoned_||!item||item->phase!=Phase::CopyReady)return false;
  *item={};return true;
 }
 bool consumerSubmitted(Ticket t,bool commandAccepted)noexcept{
  auto* item=lookup(t);
  if(poisoned_||!item||item->phase!=Phase::CopyReady){
   poisonAll();return false;
  }
  if(!commandAccepted){poisonAll();return false;}
  item->phase=Phase::ConsumerPending;return true;
 }
 bool consumerFence(Ticket t,Fence status)noexcept{
  auto* item=lookup(t);
  if(poisoned_||!item||item->phase!=Phase::ConsumerPending){
   poisonAll();return false;
  }
  if(status==Fence::NotReady)return false;
  if(status==Fence::Error){poisonAll();return false;}
  item->phase=Phase::ConsumerReady;return true;
 }
 bool retire(Ticket t)noexcept{
  auto* item=lookup(t);
  if(poisoned_||!item||item->phase!=Phase::ConsumerReady)return false;
  *item={};return true;
 }
 // On D3D Reset, never destroy a pending image by merely resetting
 // bookkeeping. Return false and quarantine until the device retires.
 bool resetIfDrained()noexcept{
  if(poisoned_||occupied()){poisonAll();return false;}
  latest_={};have_=false;return true;
 }
 // Only valid once an external owner has independently confirmed that
 // all pending device work was completed or the VkDevice itself retired.
 void clearAfterDeviceRetirement()noexcept{
  items_={};latest_={};have_=poisoned_=false;nextSerial_=1;
 }
};
} // namespace ldgf_fsr_async
