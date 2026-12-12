// SPDX-License-Identifier: MIT
#pragma once
// Continuous FSR3 GPU-output ownership and native-present handoff model.
// Deliberately independent of Vulkan objects and the older LDB bridge.
// It moves the runtime DESIGN from "two SDK dispatches at Present 5 and
// immediately destroy the result" toward generation-keyed, timeline-safe
// ownership. No renderer/UI semantics or native present are invented here.
// A concrete presenter must supply real acquire tickets, GPU completion
// and release receipts before any image is exposed for display.
#include <array>
#include <cstdint>
#include <cstddef>
#include "fsr_integrated_gate.h"
namespace ldgf_live_handoff {
inline constexpr std::size_t Slots=3;
enum class State:std::uint8_t {Free, Recording, InFlight, Ready, Leased, Quarantined};
enum class Result:std::uint8_t {
 Accepted, Warmup, Invalid, OutOfOrder, Full, NotReady, Stale,
 Unauthorized, Quarantined
};
struct NativeTicket {
 std::uint64_t swapchain=0,generation=0,frame=0,acquireSequence=0;
 std::uint32_t imageIndex=UINT32_MAX;
 bool valid()const noexcept {
  return swapchain&&generation&&frame&&acquireSequence&&
         imageIndex!=UINT32_MAX;
 }
};
struct Frame {
 std::uint64_t generation=0,sourceSerial=0;
 std::uint64_t producerUid=0,nativeDevice=0;
 std::uint32_t width=0,height=0;
 // Resource names are opaque tokens, not Host-owned Vulkan handles.
 std::uint64_t sceneColor=0,depth=0,motion=0;
 bool gpuInputsReady=false;
 bool exactFrameProven=false;
 bool cameraProven=false;
 bool gameCorrectColor=false;
 bool preHudProven=false;
};
struct Output {
 std::uint64_t generation=0,frame=0,producerUid=0;
 std::uint64_t nativeDevice=0,privateImage=0;
 std::uint64_t gpuCompletionValue=0,presenterRetireValue=0;
 NativeTicket ticket{};
 std::uint32_t index=UINT32_MAX;
};
struct Statistics {
 std::uint32_t warmups=0,submitted=0,completed=0,leased=0,retired=0;
 std::uint32_t dropped=0,rejected=0,quarantined=0;
};
class Scheduler {
 struct Slot {
  State state=State::Free;
  Output out{};
 };
 std::array<Slot,Slots> entries{};
 Frame previous{};
 bool havePrevious=false,poisoned=false;
 Statistics counts{};
 static bool sourceValid(const Frame& f) noexcept {
  return f.generation&&f.sourceSerial&&f.producerUid&&
    f.nativeDevice&&f.width>=64&&f.height>=64&&
    f.sceneColor&&f.depth&&f.motion&&f.gpuInputsReady&&
    f.sceneColor!=f.depth&&f.sceneColor!=f.motion&&
    f.depth!=f.motion;
 }
 static bool same(const Frame& a,const Frame& b) noexcept {
  return a.generation==b.generation&&
    a.nativeDevice==b.nativeDevice&&
    a.width==b.width&&a.height==b.height;
 }
 Slot* target(std::uint32_t slot) noexcept {
  return slot<Slots?&entries[slot]:nullptr;
 }
public:
 bool quarantined()const noexcept{return poisoned;}
 Statistics statistics()const noexcept{return counts;}
 State state(std::uint32_t i)const noexcept {
  return i<Slots?entries[i].state:State::Quarantined;
 }
 // Reset is SAFE only if no external GPU use is outstanding.
 // Unknown submitted work or a retained present lease poisons this
 // scheduler instead of silently reclaiming GPU memory.
 bool reset(std::uint64_t nextGeneration) noexcept {
  if(!nextGeneration||poisoned)return false;
  for(auto& e:entries){
   if(e.state==State::Recording||e.state==State::InFlight||
      e.state==State::Ready||e.state==State::Leased){
    poison();return false;
   }
  }
  entries={};previous={};havePrevious=false;
  return true;
 }
 void poison() noexcept {
  poisoned=true;
  for(auto& e:entries)if(e.state!=State::Free){
   e.state=State::Quarantined;++counts.quarantined;
  }
  previous={};havePrevious=false;
 }
 // On each TRUE source frame (not another Host Present), either prime
 // history, reject a nonadjacent source serial, or reserve one output.
 Result begin(const Frame& frame,std::uint32_t& slot) noexcept {
  slot=UINT32_MAX;
  if(poisoned)return Result::Quarantined;
  if(!sourceValid(frame)){++counts.rejected;return Result::Invalid;}
  if(!havePrevious){
   previous=frame;havePrevious=true;++counts.warmups;
   return Result::Warmup;
  }
  if(frame.generation<previous.generation||
     (frame.generation==previous.generation&&
      frame.sourceSerial<=previous.sourceSerial)){
   ++counts.rejected;return Result::OutOfOrder;
  }
  if(!same(previous,frame)||frame.sourceSerial!=previous.sourceSerial+1){
   // Fresh device, generation, or dropped frame: never interpolate
   // across history discontinuities. Context reset is a separate action.
   if(frame.generation!=previous.generation||
      frame.nativeDevice!=previous.nativeDevice)
    return Result::Invalid;
   previous=frame;++counts.warmups;return Result::Warmup;
  }
  for(std::uint32_t i=0;i<Slots;++i){
   if(entries[i].state!=State::Free)continue;
   entries[i].state=State::Recording;
   entries[i].out={};
   entries[i].out.generation=frame.generation;
   entries[i].out.frame=frame.sourceSerial;
   entries[i].out.producerUid=frame.producerUid;
   entries[i].out.nativeDevice=frame.nativeDevice;
   entries[i].out.index=i;
   previous=frame;slot=i;++counts.submitted;
   return Result::Accepted;
  }
  previous=frame;++counts.dropped;return Result::Full;
 }
 bool submit(std::uint32_t slot,std::uint64_t image,
             std::uint64_t gpuCompletionValue) noexcept {
  auto* p=target(slot);
  if(poisoned||!p||p->state!=State::Recording||
     !image||!gpuCompletionValue)return false;
  p->out.privateImage=image;p->out.gpuCompletionValue=gpuCompletionValue;
  p->state=State::InFlight;return true;
 }
 // Consumer passes true GPU completion evidence, never a wall timer.
 bool completed(std::uint32_t slot,std::uint64_t signaled) noexcept {
  auto* p=target(slot);
  if(poisoned||!p||p->state!=State::InFlight||
     signaled<p->out.gpuCompletionValue)return false;
  p->state=State::Ready;++counts.completed;return true;
 }
 // All twelve independent display authorizations are required.
 // The real presenter MUST own the ticket and independently verify its
 // swapchain/image and generation before recording a GPU read.
 Result handoff(std::uint32_t slot,const NativeTicket& ticket,
                const ldgf_fsr_gate::Evidence& proof,
                std::uint64_t presenterRetireValue,Output& lease) noexcept {
  lease={};
  auto* p=target(slot);
  if(poisoned)return Result::Quarantined;
  if(!p||p->state!=State::Ready)return Result::NotReady;
  if(!ticket.valid()||!presenterRetireValue||
     ticket.generation!=p->out.generation||
     ticket.frame!=p->out.frame)return Result::Stale;
  if(!ldgf_fsr_gate::authorized(proof))return Result::Unauthorized;
  p->out.ticket=ticket;
  p->out.presenterRetireValue=presenterRetireValue;
  p->state=State::Leased;
  lease=p->out;++counts.leased;
  return Result::Accepted;
 }
 // Release requires the matching native lease and its PRESENT-side
 // timeline completion; without it the image MUST remain allocated.
 bool retire(const Output& lease,std::uint64_t presentCompletedValue) noexcept {
  auto* p=target(lease.index);
  if(poisoned||!p||p->state!=State::Leased||
     !p->out.ticket.valid()||
     p->out.ticket.generation!=lease.ticket.generation||
     p->out.ticket.frame!=lease.ticket.frame||
     p->out.ticket.swapchain!=lease.ticket.swapchain||
     p->out.ticket.imageIndex!=lease.ticket.imageIndex||
     p->out.ticket.acquireSequence!=lease.ticket.acquireSequence||
     p->out.privateImage!=lease.privateImage||
     p->out.presenterRetireValue!=lease.presenterRetireValue||
     presentCompletedValue<p->out.presenterRetireValue)
    return false;
  p->state=State::Free;p->out={};++counts.retired;return true;
 }
};
} // namespace ldgf_live_handoff
