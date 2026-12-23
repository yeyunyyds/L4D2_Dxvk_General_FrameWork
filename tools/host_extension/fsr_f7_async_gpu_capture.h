// SPDX-License-Identifier: MIT
#pragma once
#include "fsr_asteria_v2_ticket.h"
#include "c27_camera.h"
// REAL native DXVK F7 post-scene color+depth asynchronous GPU captures.
// Single Host callback owner, three non-overwriting private GPU source slots.
// Stage receipts do NOT establish actual world/HUD semantics or an
// Asteria native Acquire; no generated frame is displayed.
#include "fsr_gpu_snapshot.h"
#include "fsr_f7_continuous_source.h"
#include "fsr_f7_gpu_pair_contract.h"
#include "fsr_f7_early_fence_contract.h"
#include "fsr_c03_exact_ticket_contract.h"
#include "fsr_c03_queue_sharing_plan.h"
#include "fsr_c03_private_convert_contract.h"
#include "fsr_c03_gpu_ordered_contract.h"
#include "fsr_c03_lease_retire_contract.h"
#include <cstring>
#include <array>
#include <cmath>
#include <cstdint>
#include <new>
namespace ldgf_f7_async_gpu {
inline constexpr std::uint32_t Slots=3;
enum class Stage:std::uint8_t {
 Free,AwaitPresent,CopyPending,Ready,Quarantined
};
enum class Result:std::uint8_t {
 Captured,Dropped,Refused,AlreadyPending,NotReady,Ready,Quarantined
};
enum class EarlyStatus:std::uint8_t {
 NoWaiting,WrongIdentity,CopyPending,Fenced,Quarantined,Queued
};
struct EarlyProbe {
 EarlyStatus status=EarlyStatus::NoWaiting;
 std::uint32_t generation=0,epoch=0,stageUid=0,presentUid=0,slot=UINT32_MAX;
 std::uint64_t serial=0,previousSerial=0;
 bool previousFenced=false,adjacentPairCandidate=false;
 bool gpuOrderedPairCandidate=false;
 bool ticketPairCandidate=false;
 ldgf_c03_exact_ticket::Decision ticketReason=ldgf_c03_exact_ticket::Decision::Missing;
 std::uint64_t nativePreviousFrame=0,nativeCurrentFrame=0;
 std::uint64_t nativeCurrentAcquire=0,nativeSwapchain=0;
 // This is never an authorization for native FFX Submit.
 bool submitAuthorized=false;
};
struct Receipt {
 std::uint32_t slot=UINT32_MAX,generation=0,stageUid=0,presentUid=0,sourceEpoch=0;
 std::uint64_t serial=0;
 std::uint32_t width=0,height=0;
 bool gpuFenced=false,sourceReturnFenced=false,presentConfirmed=false;
 bool gpuCopyQueued=false,sourceReturnMarkerQueued=false;
 bool authenticWorld=false,preHud=false,dynamicMotion=false;
 bool nativeAcquire=false,generatedPresent=false;
 // Exact F7 source-serial candidate only, not real shader-camera proof.
 // Keep the two matrices by value with the private source lease.
 std::array<float,16> worldToScreen{},worldToView{};
 bool cameraCandidate=false;
 std::uint32_t cameraThread=0;
 c27_camera::Clock::time_point cameraTime{};
 ldgf_asteria_v2::Ticket observedTicket{};
 bool exactTicketRequeried=false;
 // Captured ONLY inside the same authoritative BeforePresent as the
 // corresponding exact native Acquire. The source serial/UID carries
 // this immutable plan through subsequent GPU clone polling.
 ldgf_c03_queue_sharing::Plan exactConsumerQueuePlan{};
 bool exactConsumerQueueObserved=false;
 const char* ticketStatus="not_observed";
};
struct Counters {
 std::uint32_t attempts=0,submitted=0,dropped=0,refused=0;
 std::uint32_t completed=0,retired=0,reused=0,quarantined=0,failedPresents=0;
};
struct Pair {
 ldgf_f7_gpu_pair::Decision decision=ldgf_f7_gpu_pair::Decision::Missing;
 Receipt previous{},current{};
 ldgf_fsr_snapshot::Snapshot::Resources previousGpu{},currentGpu{};
 // Both private resource owners remain inside Capture. Snapshot handles
 // must NOT be retained past this Host callback without an explicit GPU
 // consumer fence and subsequent matching retirement callback.
 bool worldVerified=false,preHudVerified=false,dynamicMotionVerified=false;
 bool sdkDispatched=false,nativePresent=false;
 // True ONLY for an offscreen converter pair whose current source has
 // not yet returned from the owning Host BeforePresent callback.
 bool currentPrePresentQualified=false,privateEarlyConversion=false;
 bool currentGpuOrderedQueued=false;
 // The Host UID of the still-open current BeforePresent, which MUST
 // be confirmed by its matching original successful AfterPresent.
 std::uint32_t expectedCurrentPresentUid=0;
};
class Capture {
 struct Item {
  ldgf_fsr_snapshot::Snapshot* owner=nullptr;
  Stage stage=Stage::Free;
  Receipt receipt{};
  uint32_t gpuConsumers=0;
 };
 std::array<Item,Slots> entries_{};
 std::uint32_t waitingSlot_=UINT32_MAX,waitingUid_=0;
 std::uint32_t currentGeneration_=0;
 bool disabled_=false;
 Counters counts_{};
 // A lost or replaced VkDevice may still have outstanding GPU owners.
 // Do not destruct those objects (including their COM pins) on failure.
 void quarantine(Item& s)noexcept{
  if(s.stage==Stage::Quarantined)return;
  s.stage=Stage::Quarantined; ++counts_.quarantined;
 }
public:
 Capture()=default;
 Capture(const Capture&)=delete;
 Capture& operator=(const Capture&)=delete;
 ~Capture(){
  for(auto& item:entries_){
   if(item.owner){
    // Destruction is also invoked after a potentially lost VkDevice.
    // All live snapshots must be explicitly retired on a known-live
    // Host callback; never call VkDestroyImage from a device teardown.
    (void)item.owner;
    item.owner=nullptr;
   }
  }
 }
 Counters counters()const noexcept{return counts_;}
 bool disabled()const noexcept{return disabled_;}
 std::uint32_t occupied()const noexcept{
  std::uint32_t n=0;for(const auto& s:entries_)
   n+=unsigned(s.stage!=Stage::Free);
  return n;
 }
 template<class AdmittedRegion>
 Result capture(IDirect3DDevice9* d,std::uint32_t gen,
                std::uint32_t stageUid,std::uint32_t sourceEpoch,
                std::uint64_t serial,
                std::uint32_t width,std::uint32_t height,AdmittedRegion&& admittedRegion)noexcept {
  if(disabled_)return Result::Refused;
  if(waitingSlot_!=UINT32_MAX)return Result::AlreadyPending;
  if(!d||!gen||!stageUid||!sourceEpoch||!serial||width<64||height<64||
     width>2560||height>1440){
   ++counts_.refused;return Result::Refused;
  }
  if(currentGeneration_&&currentGeneration_!=gen){
   disabled_=true;++counts_.refused;return Result::Refused;
  }
  currentGeneration_=gen;
  ++counts_.attempts;
  std::uint32_t index=UINT32_MAX;
  for(std::uint32_t i=0;i<Slots;++i)
   if(entries_[i].stage==Stage::Free){index=i;break;}
  if(index==UINT32_MAX){++counts_.dropped;return Result::Dropped;}
  auto& s=entries_[index];
  const bool reused=s.owner!=nullptr;
  // A recycled GPU owner must match the CURRENT DXVK device before
  // touching its native command pool, VkImage, Vulkan fence or COM pins.
  if(reused&&!s.owner->nativeMatches(d)){
   disabled_=true;++counts_.refused;quarantine(s);
   return Result::Quarantined;
  }
  if(!s.owner)s.owner=new(std::nothrow) ldgf_fsr_snapshot::Snapshot;
  if(!s.owner){++counts_.refused;return Result::Refused;}
  // The owner MUST be registered before any DXVK transition; failure
  // after a submit attempt can leave an external Vulkan owner alive.
  s.stage=Stage::CopyPending;
  s.receipt={index,gen,stageUid,0,sourceEpoch,serial,width,height};
  ldgf_depth::Ref<IDirect3DSurface9> color,depth;
  try{
   ldgf_depth::require(
     SUCCEEDED(d->GetRenderTarget(0,color.put()))&&color.p&&
     SUCCEEDED(d->GetDepthStencilSurface(depth.put()))&&depth.p&&
     color.p!=depth.p,"F7 async no distinct bound RT/DS");
   D3DSURFACE_DESC cd{},dd{};
   ldgf_depth::require(SUCCEEDED(color.p->GetDesc(&cd))&&
     SUCCEEDED(depth.p->GetDesc(&dd))&&
     cd.Width==width&&cd.Height==height&&
     dd.Width==width&&dd.Height==height&&
     cd.MultiSampleType==D3DMULTISAMPLE_NONE&&
     dd.MultiSampleType==D3DMULTISAMPLE_NONE,
     "F7 async D3D dimensions/multisampling refused");
   // Only claim the single diagnostic region after an actual slot and both
   // source surfaces pass admission. A throttle/refusal above leaves the
   // bounded C16 window available, with no writable mailbox pointer retained.
   s.owner->requestC16(admittedRegion());
   s.owner->beginAsync(d,color.p,depth.p,width,height);
   if(reused)++counts_.reused;
   s.stage=Stage::AwaitPresent;
   waitingSlot_=index;
   ++counts_.submitted;
   return Result::Captured;
  }catch(...){
   ++counts_.refused;disabled_=true;
   if(s.owner->gpuPending()||s.owner->asyncPoisoned()||
      (reused&&!s.owner->nativeMatches(d))){
    quarantine(s);
   }else{
    delete s.owner;s.owner=nullptr;
    s.stage=Stage::Free;s.receipt={};
   }
   return Result::Refused;
  }
 }
 // Match the independent, immediately preceding F7 camera witness
 // to the identical source generation/epoch/stage UID/serial. The Host
 // must also verify producer thread and source extent before calling.
 // Matrices are carried only for private GPU converter trials.
 bool attachStageCamera(std::uint32_t gen,std::uint32_t stageUid,
                        std::uint32_t epoch,std::uint64_t serial,
                        const float* worldClip,const float* worldView,
                        std::uint32_t thread=0,c27_camera::Clock::time_point arrival={})noexcept{
  if(waitingSlot_==UINT32_MAX||!worldClip||!worldView)return false;
  auto& item=entries_[waitingSlot_];
  auto& r=item.receipt;
  if(item.stage!=Stage::AwaitPresent||r.generation!=gen||
     r.stageUid!=stageUid||r.sourceEpoch!=epoch||r.serial!=serial||
     r.presentConfirmed||r.cameraCandidate)return false;
  for(unsigned i=0;i<16;++i)
   if(!std::isfinite(worldClip[i])||!std::isfinite(worldView[i])||
      std::abs(worldClip[i])>1e8f||std::abs(worldView[i])>1e8f)
     return false;
  // Separate finite matrices are not enough: reject singular native
  // witnesses before caching them. No motion flag is granted here.
  float identity[16]{};
  if(!ldgf_depth::transform(worldClip,worldClip,identity)||
     !ldgf_depth::transform(worldView,worldView,identity))return false;
  std::memcpy(r.worldToScreen.data(),worldClip,sizeof(float)*16);
  std::memcpy(r.worldToView.data(),worldView,sizeof(float)*16);
  r.cameraThread=thread;r.cameraTime=arrival;
  r.cameraCandidate=true;
  return true;
 }
 bool beforePresent(std::uint32_t gen,std::uint32_t uid)noexcept{
  if(waitingSlot_==UINT32_MAX)return true;
  auto& s=entries_[waitingSlot_];
  if(s.stage!=Stage::AwaitPresent||gen!=s.receipt.generation||
     uid<=s.receipt.stageUid){
   disabled_=true;quarantine(s);return false;
  }
  waitingUid_=uid;return true;
 }
 bool attachObservedTicket(uint32_t gen,uint32_t uid,
                            const ldgf_asteria_v2::Ticket& ticket,
                            const char* status,bool exactRequeried)noexcept{
  if(waitingSlot_==UINT32_MAX||waitingUid_!=uid)return false;
  auto& item=entries_[waitingSlot_];
  if(item.stage!=Stage::AwaitPresent||item.receipt.generation!=gen)return false;
  item.receipt.ticketStatus=status;
  if(!exactRequeried||item.receipt.width!=ticket.width||
     item.receipt.height!=ticket.height||!ticket.acquireId||
     item.receipt.observedTicket.acquireId){
   if(ticket.acquireId)item.receipt.ticketStatus="ticket_extent_or_duplicate";
   return false;
  }
  item.receipt.observedTicket=ticket;
  item.receipt.exactTicketRequeried=true;
  return true;
 }
 bool attachExactConsumerQueue(uint32_t gen,uint32_t uid,
         const ldgf_asteria_v2::Ticket& expected,
         const ldgf_c03_queue_sharing::Plan& plan)noexcept{
  if(waitingSlot_==UINT32_MAX||waitingUid_!=uid||!plan.valid())return false;
  auto& item=entries_[waitingSlot_];
  auto& receipt=item.receipt;
  if(item.stage!=Stage::AwaitPresent||receipt.generation!=gen||
     !receipt.exactTicketRequeried||receipt.exactConsumerQueueObserved||
     !ldgf_c03_exact_ticket::equalIdentity(receipt.observedTicket,expected)||
     plan.device!=expected.device)return false;
  receipt.exactConsumerQueuePlan=plan;
  receipt.exactConsumerQueueObserved=true;
  return true;
 }
 // One nonblocking GPU-fence observation while the source Present has
 // not returned. A true result means the PRIVATE copy and DXVK source
 // restoration both completed, NOT that a world/HUD frame or Layer
 // Acquire was authenticated. Do not promote the Item to Ready here.
 EarlyProbe probeBeforePresent(IDirect3DDevice9* d,
                              std::uint32_t gen,std::uint32_t uid,
                              bool allowGpuOrdered=false)noexcept{
  EarlyProbe out{};
  if(waitingSlot_==UINT32_MAX)return out;
  auto& current=entries_[waitingSlot_];
  const auto& r=current.receipt;
  out.generation=r.generation;out.epoch=r.sourceEpoch;
  out.stageUid=r.stageUid;out.serial=r.serial;
  out.presentUid=uid;out.slot=waitingSlot_;
  if(!d||current.stage!=Stage::AwaitPresent||waitingUid_!=uid||
     gen!=r.generation||uid<=r.stageUid||!current.owner){
   disabled_=true;quarantine(current);
   out.status=EarlyStatus::WrongIdentity;return out;
  }
  // Real VkFence completion remains first choice. Only a separately
  // enabled queue-order pilot may consume an uncompleted private copy.
  const bool done=current.owner->pollAsync(d)&&current.owner->asyncReady();
  if(current.owner->asyncPoisoned()||!current.owner->nativeMatches(d)){
   disabled_=true;quarantine(current);
   out.status=EarlyStatus::Quarantined;return out;
  }
  const bool queued=!done&&allowGpuOrdered&&current.owner->asyncQueued(d);
  if(!done&&!queued){out.status=EarlyStatus::CopyPending;return out;}
  current.receipt.gpuFenced=done;
  current.receipt.sourceReturnFenced=done;
  current.receipt.gpuCopyQueued=queued;
  current.receipt.sourceReturnMarkerQueued=queued;
  out.status=done?EarlyStatus::Fenced:EarlyStatus::Queued;
  const auto gpu=done?current.owner->resources():
                      current.owner->orderedResources(d);
  const auto source=[](const Receipt& v){
   ldgf_f7_early_fence::Source x{};
   x.generation=v.generation;x.epoch=v.sourceEpoch;
   x.stageUid=v.stageUid;x.presentUid=v.presentUid;
   x.width=v.width;x.height=v.height;x.serial=v.serial;
   x.copyFenced=v.gpuFenced;x.returnFenced=v.sourceReturnFenced;
   x.presentConfirmed=v.presentConfirmed;return x;
  };
  const auto claim=[](const Receipt& v){
   ldgf_c03_gpu_ordered::Claim x{};
   x.generation=v.generation;x.epoch=v.sourceEpoch;
   x.stageUid=v.stageUid;x.presentUid=v.presentUid;
   x.serial=v.serial;x.presented=v.presentConfirmed;
   x.copyFenced=v.gpuFenced;x.returnFenced=v.sourceReturnFenced;
   x.copySubmitted=v.gpuCopyQueued;
   x.returnMarkerSubmitted=v.sourceReturnMarkerQueued;return x;
  };
  const auto ticketSource=[](const Receipt& v){
   ldgf_c03_exact_ticket::Source x{};
   x.generation=v.generation;x.epoch=v.sourceEpoch;
   x.stageUid=v.stageUid;x.presentUid=v.presentUid;
   x.serial=v.serial;x.sourcePresentConfirmed=v.presentConfirmed;
   x.exactlyRequeried=v.exactTicketRequeried;
   x.ticket=v.observedTicket;return x;
  };
  for(std::uint32_t i=0;i<Slots;++i){
   const auto& previous=entries_[i];
   if(i==waitingSlot_||previous.stage!=Stage::Ready||
      !previous.owner||!previous.owner->nativeMatches(d))continue;
   const auto old=previous.owner->resources();
   const bool same=old.device&&old.device==gpu.device&&
      old.physical==gpu.physical&&old.queue==gpu.queue&&
      old.family==gpu.family&&old.width==gpu.width&&
      old.height==gpu.height&&old.colorFormat==gpu.colorFormat&&
      old.depthFormat==gpu.depthFormat;
   const bool privateImages=old.color&&old.depth&&gpu.color&&gpu.depth&&
      old.color!=old.depth&&gpu.color!=gpu.depth&&
      old.color!=gpu.color&&old.depth!=gpu.depth&&
      old.color!=gpu.depth&&old.depth!=gpu.color;
   if(!same||!privateImages)continue;
   const bool sourceLayouts=
      old.complete&&old.colorLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
      old.depthLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
      gpu.colorLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
      gpu.depthLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
   if(!sourceLayouts)continue;
   const bool ordered=queued&&
      ldgf_c03_gpu_ordered::assess(
       claim(previous.receipt),claim(current.receipt),
       ticketSource(previous.receipt),ticketSource(current.receipt),
       uid,same,privateImages,sourceLayouts)==
         ldgf_c03_gpu_ordered::Decision::PrivateQueueOnly;
   const bool fenced=done&&gpu.complete&&
      ldgf_f7_early_fence::assess(
       source(previous.receipt),source(current.receipt),uid)==
        ldgf_f7_early_fence::Decision::EvidenceOnly;
   if(!ordered&&!fenced)continue;
   out.previousSerial=previous.receipt.serial;
   out.previousFenced=previous.receipt.gpuFenced&&
                      previous.receipt.sourceReturnFenced;
   out.adjacentPairCandidate=fenced;
   out.gpuOrderedPairCandidate=ordered;
   out.ticketReason=ldgf_c03_exact_ticket::assess(
      ticketSource(previous.receipt),ticketSource(current.receipt),uid);
   out.ticketPairCandidate=out.ticketReason==
       ldgf_c03_exact_ticket::Decision::EvidenceOnly;
   if(out.ticketPairCandidate){
    out.nativePreviousFrame=previous.receipt.observedTicket.frame;
    out.nativeCurrentFrame=current.receipt.observedTicket.frame;
    out.nativeCurrentAcquire=current.receipt.observedTicket.acquireId;
    out.nativeSwapchain=current.receipt.observedTicket.swapchain;
   }
   break;
  }
  return out;
 }
 // Full private, same-device source pair while the CURRENT Host
 // Present is still pending. Preserve its false presentConfirmed bit;
 // neither this receipt nor a converter output is an FFX submission.
 bool pairBeforePresent(const EarlyProbe& probe,IDirect3DDevice9* d,
                        Pair& out)const noexcept{
  out={};
  const bool queued=probe.status==EarlyStatus::Queued&&
     probe.gpuOrderedPairCandidate;
  const bool fenced=probe.status==EarlyStatus::Fenced&&
     probe.adjacentPairCandidate;
  if(disabled_||(!queued&&!fenced)||!probe.ticketPairCandidate||
     waitingSlot_>=Slots||waitingSlot_!=probe.slot||
     waitingUid_!=probe.presentUid||!d)return false;
  const auto& current=entries_[waitingSlot_];
  if(current.stage!=Stage::AwaitPresent||!current.owner||
     current.receipt.serial!=probe.serial||
     current.receipt.presentConfirmed||
     (queued&&!current.owner->asyncQueued(d))||
     (fenced&&(!current.receipt.gpuFenced||
               !current.receipt.sourceReturnFenced)))return false;
  const auto gpu=queued?current.owner->orderedResources(d):
                          current.owner->resources();
  for(uint32_t i=0;i<Slots;++i){
   const auto& prior=entries_[i];
   if(i==waitingSlot_||prior.stage!=Stage::Ready||!prior.owner||
      !prior.owner->nativeMatches(d)||
      prior.receipt.serial!=probe.previousSerial)continue;
   const auto old=prior.owner->resources();
   const bool same=old.device&&old.device==gpu.device&&
      old.physical==gpu.physical&&old.queue==gpu.queue&&
      old.family==gpu.family&&old.width==gpu.width&&
      old.height==gpu.height&&old.depthFormat==gpu.depthFormat&&
      old.colorFormat==gpu.colorFormat;
   const bool readyOld=old.complete&&old.color&&old.depth&&
      old.colorLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
      old.depthLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
   const bool readyCurrent=gpu.color&&gpu.depth&&
      gpu.colorLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
      gpu.depthLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
      (queued?!gpu.complete:gpu.complete);
   const bool distinct=old.color!=old.depth&&
      gpu.color!=gpu.depth&&old.color!=gpu.color&&
      old.depth!=gpu.depth&&old.color!=gpu.depth&&
      old.depth!=gpu.color;
   const auto toFenced=[](const Receipt& x){
    ldgf_f7_early_fence::Source z{};
    z.generation=x.generation;z.epoch=x.sourceEpoch;
    z.stageUid=x.stageUid;z.presentUid=x.presentUid;
    z.width=x.width;z.height=x.height;z.serial=x.serial;
    z.copyFenced=x.gpuFenced;z.returnFenced=x.sourceReturnFenced;
    z.presentConfirmed=x.presentConfirmed;return z;
   };
   const auto toTicket=[](const Receipt& x){
    ldgf_c03_exact_ticket::Source z{};
    z.generation=x.generation;z.epoch=x.sourceEpoch;
    z.stageUid=x.stageUid;z.presentUid=x.presentUid;
    z.serial=x.serial;z.sourcePresentConfirmed=x.presentConfirmed;
    z.exactlyRequeried=x.exactTicketRequeried;
    z.ticket=x.observedTicket;return z;
   };
   const auto toClaim=[](const Receipt& x){
    ldgf_c03_gpu_ordered::Claim z{};
    z.generation=x.generation;z.epoch=x.sourceEpoch;
    z.stageUid=x.stageUid;z.presentUid=x.presentUid;
    z.serial=x.serial;z.presented=x.presentConfirmed;
    z.copyFenced=x.gpuFenced;z.returnFenced=x.sourceReturnFenced;
    z.copySubmitted=x.gpuCopyQueued;
    z.returnMarkerSubmitted=x.sourceReturnMarkerQueued;return z;
   };
   const bool evidence=queued?
      ldgf_c03_gpu_ordered::assess(
       toClaim(prior.receipt),toClaim(current.receipt),
       toTicket(prior.receipt),toTicket(current.receipt),
       probe.presentUid,same,distinct,readyOld&&readyCurrent)==
        ldgf_c03_gpu_ordered::Decision::PrivateQueueOnly:
      ldgf_c03_private_convert::assess(
       toFenced(prior.receipt),toFenced(current.receipt),
       toTicket(prior.receipt),toTicket(current.receipt),
       probe.presentUid,readyOld,readyCurrent,same,distinct)==
        ldgf_c03_private_convert::Decision::PrivateOnly;
   if(!evidence)continue;
   out.previous=prior.receipt;out.current=current.receipt;
   out.previousGpu=old;out.currentGpu=gpu;
   out.currentPrePresentQualified=true;
   out.privateEarlyConversion=true;
   out.currentGpuOrderedQueued=queued;
   out.expectedCurrentPresentUid=probe.presentUid;
   return true;
  }
  return false;
 }
 // Pin both actual image owners for a new private native VkQueueSubmit.
 // The current slot is still AwaitPresent; ordinary retainPair() must
 // continue refusing it. The Host must release this pin on immediate
 // submission refusal or after the accepted conversion fence retires.
 bool retainEarlyPair(const Pair& p)noexcept{
  if(disabled_||!p.privateEarlyConversion||
     !p.currentPrePresentQualified||
     p.previous.slot>=Slots||p.current.slot>=Slots||
     p.previous.slot==p.current.slot||
     waitingSlot_!=p.current.slot||
     !p.expectedCurrentPresentUid||
     waitingUid_!=p.expectedCurrentPresentUid||
     waitingUid_<=p.current.stageUid)return false;
  auto& a=entries_[p.previous.slot];
  auto& c=entries_[p.current.slot];
  if(a.stage!=Stage::Ready||c.stage!=Stage::AwaitPresent||
     !a.owner||!c.owner||c.gpuConsumers||
     a.receipt.serial!=p.previous.serial||
     c.receipt.serial!=p.current.serial||
     a.receipt.generation!=p.previous.generation||
     c.receipt.generation!=p.current.generation||
     !a.receipt.gpuFenced||!a.receipt.sourceReturnFenced||
     !(p.currentGpuOrderedQueued?
       (c.receipt.gpuCopyQueued&&c.receipt.sourceReturnMarkerQueued&&
        !c.receipt.gpuFenced&&!c.receipt.sourceReturnFenced):
       (c.receipt.gpuFenced&&c.receipt.sourceReturnFenced))||
     a.gpuConsumers==UINT32_MAX)return false;
  ++a.gpuConsumers;++c.gpuConsumers;return true;
 }
 bool releaseEarlyPair(const Pair& p)noexcept{
  if(!p.privateEarlyConversion||!p.expectedCurrentPresentUid||
     waitingUid_!=p.expectedCurrentPresentUid||
     p.previous.slot>=Slots||p.current.slot>=Slots||
     p.previous.slot==p.current.slot)return false;
  auto& a=entries_[p.previous.slot];
  auto& c=entries_[p.current.slot];
  if(a.stage!=Stage::Ready||c.stage!=Stage::AwaitPresent||
     !a.gpuConsumers||!c.gpuConsumers||
     a.receipt.serial!=p.previous.serial||
     c.receipt.serial!=p.current.serial)return false;
  --a.gpuConsumers;--c.gpuConsumers;return true;
 }
 bool afterPresent(std::uint32_t gen,std::uint32_t uid,
                   bool successful)noexcept{
  if(waitingSlot_==UINT32_MAX)return true;
  auto& s=entries_[waitingSlot_];
  const bool ok=s.stage==Stage::AwaitPresent&&
     gen==s.receipt.generation&&uid==waitingUid_&&
     waitingUid_>s.receipt.stageUid&&successful;
  waitingSlot_=UINT32_MAX;waitingUid_=0;
  if(!ok){
   disabled_=true;++counts_.failedPresents;quarantine(s);return false;
  }
  s.receipt.presentUid=uid;s.receipt.presentConfirmed=true;
  s.stage=Stage::CopyPending;return true;
 }
 // Poll only while the native D3D device and queue have been independently
 // verified inside Snapshot::pollAsync. Never fabricate VkFence completion.
 std::uint32_t poll(IDirect3DDevice9* d)noexcept{
  std::uint32_t ready=0;
  if(disabled_||!d)return ready;
  for(auto& item:entries_){
   if(item.stage!=Stage::CopyPending||!item.receipt.presentConfirmed)
    continue;
   if(item.owner&&item.owner->pollAsync(d)&&item.owner->asyncReady()){
    item.stage=Stage::Ready;
    item.receipt.gpuFenced=item.receipt.sourceReturnFenced=true;
    ++counts_.completed;++ready;
   }else if(item.owner&&item.owner->asyncPoisoned()){
    disabled_=true;quarantine(item);
   }
  }
  return ready;
 }
 void publishC16(std::uint32_t slot,uint32_t uid)noexcept{
  if(slot<Slots&&entries_[slot].stage==Stage::Ready&&entries_[slot].owner)
   entries_[slot].owner->publishC16(uid);
 }
 bool inspect(std::uint32_t slot,Receipt& data,
              ldgf_fsr_snapshot::Snapshot::Resources& gpu)const noexcept{
  data={};gpu={};
  if(slot>=Slots||entries_[slot].stage!=Stage::Ready||
     !entries_[slot].owner)return false;
  data=entries_[slot].receipt;
  gpu=entries_[slot].owner->resources();
  return gpu.complete&&gpu.color&&gpu.depth&&
         data.gpuFenced&&data.sourceReturnFenced&&data.presentConfirmed;
 }
 // Two smallest READY serials in one generation. This only qualifies
 // private image chronology and ownership, not engine render semantics.
 bool pairReady(Pair& out,uint64_t afterCurrentSerial=0)const noexcept {
  out={};
  std::array<uint32_t,Slots> ordered{};
  uint32_t count=0;
  for(uint32_t i=0;i<Slots;++i)
   if(entries_[i].stage==Stage::Ready)ordered[count++]=i;
  if(count<2)return false;
  for(uint32_t i=1;i<count;++i){
   const auto index=ordered[i];
   uint32_t j=i;
   while(j>0&&entries_[index].receipt.serial<
                entries_[ordered[j-1]].receipt.serial){
    ordered[j]=ordered[j-1];--j;
   }
   ordered[j]=index;
  }
  uint32_t first=UINT32_MAX,second=UINT32_MAX;
  for(uint32_t i=1;i<count;++i){
   if(entries_[ordered[i]].receipt.serial<=afterCurrentSerial)continue;
   first=ordered[i-1];second=ordered[i];break;
  }
  if(first==UINT32_MAX||second==UINT32_MAX)return false;
  if(!inspect(first,out.previous,out.previousGpu)||
     !inspect(second,out.current,out.currentGpu))return false;
  const auto source=[](const Receipt& r,
    const ldgf_fsr_snapshot::Snapshot::Resources& gpu){
   ldgf_f7_gpu_pair::Source v{};
   v.generation=r.generation;
   v.epoch=r.sourceEpoch;
   v.width=gpu.width;v.height=gpu.height;
   v.colorFormat=uint32_t(gpu.colorFormat);
   v.depthFormat=uint32_t(gpu.depthFormat);
   v.stageUid=r.stageUid;v.presentUid=r.presentUid;v.serial=r.serial;
   v.device=uint64_t(reinterpret_cast<uintptr_t>(gpu.device));
   v.queue=uint64_t(reinterpret_cast<uintptr_t>(gpu.queue));
   auto token=[](VkImage image){
    uint64_t t=0;static_assert(sizeof(VkImage)<=sizeof(t),
        "opaque private Vulkan image is too large");
    std::memcpy(&t,&image,sizeof(image));return t;
   };
   v.colorImage=token(gpu.color);v.depthImage=token(gpu.depth);
   v.privateImageLayoutsReady=gpu.complete&&
      gpu.colorLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
      gpu.depthLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
   v.copyFenceCompleted=r.gpuFenced;
   v.dxvkReturnCompleted=r.sourceReturnFenced;
   v.originalPresentAccepted=r.presentConfirmed;
   return v;
  };
  auto a=source(out.previous,out.previousGpu);
  auto b=source(out.current,out.currentGpu);
  // Transport epoch is observed F7 metadata, never invented by Host.
  out.decision=ldgf_f7_gpu_pair::assess(a,b);
  return true;
 }
 // Pin BOTH original fenced private Snapshots until the downstream
 // converter's own GPU fence completes; no early source-slot recycling.
 bool retainPair(const Pair& p)noexcept{
  if(p.decision!=ldgf_f7_gpu_pair::Decision::Accepted||
     p.previous.slot>=Slots||p.current.slot>=Slots||
     p.previous.slot==p.current.slot)return false;
  auto& a=entries_[p.previous.slot];
  auto& b=entries_[p.current.slot];
  if(a.stage!=Stage::Ready||b.stage!=Stage::Ready||
     a.receipt.serial!=p.previous.serial||
     b.receipt.serial!=p.current.serial||
     a.receipt.generation!=p.previous.generation||
     b.receipt.generation!=p.current.generation||
     a.gpuConsumers==UINT32_MAX||b.gpuConsumers==UINT32_MAX)
   return false;
  ++a.gpuConsumers;++b.gpuConsumers;return true;
 }
 bool releasePair(const Pair& p)noexcept{
  if(p.previous.slot>=Slots||p.current.slot>=Slots||
     p.previous.slot==p.current.slot)return false;
  auto& a=entries_[p.previous.slot];
  auto& b=entries_[p.current.slot];
  if(a.stage!=Stage::Ready||b.stage!=Stage::Ready||
     !a.gpuConsumers||!b.gpuConsumers||
     a.receipt.serial!=p.previous.serial||
     b.receipt.serial!=p.current.serial)return false;
  --a.gpuConsumers;--b.gpuConsumers;return true;
 }
 // After converter VkFence completion, release its TWO held consumer
 // counts even if the new source's own copy/return fence has not yet
 // been observed on CPU. Neither source is freed here; normal slot
 // retirement still separately requires Stage::Ready + asyncReady().
 bool releaseCompletedPair(const Pair& p,bool converterFenceRetired)noexcept{
  if(p.previous.slot>=Slots||p.current.slot>=Slots||
     p.previous.slot==p.current.slot)return false;
  auto& a=entries_[p.previous.slot];
  auto& c=entries_[p.current.slot];
  const auto stamp=[](const Item& x){
   ldgf_c03_lease_retire::Stamp z{};
   z.generation=x.receipt.generation;
   z.epoch=x.receipt.sourceEpoch;z.serial=x.receipt.serial;
   z.stageUid=x.receipt.stageUid;z.presentUid=x.receipt.presentUid;
   z.presentConfirmed=x.receipt.presentConfirmed;
   z.ownerPresent=x.owner!=nullptr;z.consumers=x.gpuConsumers;
   switch(x.stage){
    case Stage::Free:z.stage=ldgf_c03_lease_retire::Stage::Free;break;
    case Stage::AwaitPresent:z.stage=ldgf_c03_lease_retire::Stage::AwaitPresent;break;
    case Stage::CopyPending:z.stage=ldgf_c03_lease_retire::Stage::CopyPending;break;
    case Stage::Ready:z.stage=ldgf_c03_lease_retire::Stage::Ready;break;
    default:z.stage=ldgf_c03_lease_retire::Stage::Quarantined;break;
   }
   return z;
  };
  ldgf_c03_lease_retire::Retained ref{};
  ref.generation=p.current.generation;
  ref.epoch=p.current.sourceEpoch;
  ref.oldSerial=p.previous.serial;ref.newSerial=p.current.serial;
  ref.early=p.privateEarlyConversion;
  ref.sourceQueueOrdered=p.currentGpuOrderedQueued;
  ref.expectedPresentUid=p.expectedCurrentPresentUid;
  if(ldgf_c03_lease_retire::assess(stamp(a),stamp(c),ref,
                                  converterFenceRetired)!=
     ldgf_c03_lease_retire::Decision::ConsumerReleased)return false;
  --a.gpuConsumers;--c.gpuConsumers;
  return true;
 }
 // A later converter may finish BEFORE an earlier queued converter.
 // Free only sources strictly older than the newest submitted input
 // serial and with ZERO outstanding downstream GPU readers. A frame
 // that remains the newest source is kept for the next adjacent pair.
 uint32_t retireUnreferencedBefore(uint64_t newestSerial)noexcept{
  uint32_t total=0;
  for(auto& item:entries_){
   if(item.stage==Stage::Ready&&item.owner&&
      item.receipt.serial<newestSerial&&!item.gpuConsumers&&
      item.owner->asyncReady()){
    item.stage=Stage::Free;item.receipt={};
    ++counts_.retired;++total;
   }
  }
  return total;
 }
 bool nativeMatches(IDirect3DDevice9* d)const noexcept{
  if(!d)return false;
  for(const auto& e:entries_)
   if(e.owner&&e.stage!=Stage::Quarantined&&
      !e.owner->nativeMatches(d))return false;
  return true;
 }
 bool retire(std::uint32_t slot,std::uint32_t gen,
             std::uint64_t serial)noexcept {
  if(slot>=Slots)return false;
  auto& s=entries_[slot];
  if(s.stage!=Stage::Ready||!s.owner||s.gpuConsumers||
     s.receipt.generation!=gen||s.receipt.serial!=serial||
     !s.owner->asyncReady())return false;
  // The private images, VkCommandPool and two native VkFences stay
  // resident in this free slot; the next accepted F7 frame resets them
  // ONLY after both GPU and original DXVK-return fences have retired.
  s.stage=Stage::Free;s.receipt={};++counts_.retired;
  return true;
 }
 // Only invoke during a native Host callback while d is still live.
 // This is the sole path that destroys resident GPU resources. A stale
 // device identity, unfinished copy, or active Presenter lease quarantines.
 std::uint32_t closeLive(IDirect3DDevice9* d) noexcept {
  std::uint32_t destroyed=0;
  for(auto& s:entries_){
   if(!s.owner)continue;
   if((s.stage==Stage::Free||s.stage==Stage::Ready)&&
      !s.gpuConsumers&&!s.owner->gpuPending()&&s.owner->nativeMatches(d)){
    delete s.owner;s.owner=nullptr;
    s.stage=Stage::Free;s.receipt={};++destroyed;
   }else quarantine(s);
  }
  return destroyed;
 }
 // Device Reset/Destroy: DO NOT query stale VkFence or destroy any owner
 // that is potentially still submitted. Only idle, completed owners
 // can be retired on a known-live native device.
 void reset()noexcept{
  disabled_=true;waitingSlot_=UINT32_MAX;waitingUid_=0;
  for(auto& s:entries_)
   if(s.stage!=Stage::Free&&s.stage!=Stage::Ready)
    quarantine(s);
 }
};
} // namespace ldgf_f7_async_gpu
