// SPDX-License-Identifier: MIT
#include "../../integration/host_extension/host_extension_api.h"
#include "../../integration/host_extension/c18_launch.h"
#include "c19_tile.h"
#include "c43_pace.h"
#include "c49_gate.h"
#include "c47_join.h"
#include "c23_startup.h"
#include "c27_layer_bootstrap.h"
#include "../../integration/host_extension/diagnostic_wire.h"
#include "../../integration/host_extension/c48_stamp.h"
#include "../../integration/host_extension/frame_envelope.h"
#include "../../integration/host_extension/view_correlator.h"
#include "../../integration/host_extension/studio_draw_wire.h"
#include "../../integration/semantic/pose_motion_admission.h"
#include "depth_gpu.h"
#include "pose_candidate.h"
#if defined(LDGF_HOST_FSR_SOURCE_RECEIPT)
#include "fsr_trial_receipt.h"
#include "fsr_surface_identity.h"
#if defined(LDGF_HOST_FSR_WORLD_PHASE_AUDIT)
#include "fsr_world_phase_audit.h"
#if defined(LDGF_HOST_FSR_PHASE_SURFACE)
#include "fsr_phase_surface_probe.h"
#include "fsr_live_binding_probe.h"
#include "fsr_f7_stage_probe.h"
#include "fsr_f7_continuous_source.h"
#include "../../integration/host_extension/f7_prehud_witness.h"
#include "../../integration/host_extension/f7_camera_witness.h"
#include "fsr_f7_metadata_gate.h"
#include "fsr_f7_camera_audit.h"
#include "fsr_f7_sparse_reproject.h"
#include "fsr_f7_adjacent_capture.h"
#endif
#endif
#if defined(LDGF_HOST_FSR_ASYNC_PRESENT)
#include "fsr_async_present.h"
#include "fsr_async_observed_warmup.h"
#endif
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
#include "fsr_gpu_snapshot.h"
#include "fsr_f7_async_gpu_capture.h"
#include "fsr_c03_prehud_color.h"
#include "fsr_c03_deferred_handoff.h"
#if defined(LDGF_HOST_C03_SHADOW_DRAW)
#include "fsr_c03_host_shadow_draw.h"
#include "fsr_c03_shadow_mutation_hooks.h"
#include "fsr_c03_query_lifecycle_hooks.h"
#if defined(LDGF_HOST_C03_SHADOW_ALPHA_JOIN)
#include "fsr_c03_shadow_alpha_host.h"
#include "c34_private_join.h"
#endif
#endif
#include "fsr_c03_display_gpu_host.h"
#include "fsr_f7_stream_converter_host.h"
#include "fsr_c01_ticket_observer.h"
#include "fsr_c03_layer_ready_window.h"
#include "fsr_c03_native_ready_transaction.h"
#include "c42_order.h"
#if __has_include("host_c42_spirv.h")
#define LDGF_C42_READER 1
#include "c42_field.h"
#include "c49_early.h"
#endif
#include "fsr_c03_queue_sharing_plan.h"
#include "fsr_gpu_pair.h"
#include "fsr_gpu_convert.h"
#include "fsr_gpu_consumer.h"
#include "fsr_scene_sdk_probe.h"
#include "fsr_integrated_gate.h"
#include "fsr_trial_stage.h"
#include "fsr_sdk_context_probe.h"
#include "fsr_empty_queue_probe.h"
#include "fsr_sdk_input_lease.h"
#include "fsr_present_cadence.h"
#include "fsr_retire_policy.h"
#include "fsr_near_contract.h"
#endif
#endif
#include <cstdio>
#include <array>
#include <cwchar>
#include <cstdint>
#include <chrono>
namespace {
HMODULE module=nullptr;
FILE* logFile=nullptr;
// Include the startup cohort as a control; every later cohort gets an
// independent phase selection. GPU submissions remain strictly bounded.
constexpr uint32_t BurstFrames=8, MaxBursts=6, MaxAttempts=BurstFrames*MaxBursts;
constexpr uint32_t MaxChecksPerBurst=48, MaxGpuAttemptsPerView=3;
constexpr bool samePhase(uint32_t aKind,uint32_t aCall,uint32_t aFlags,uint32_t bKind,uint32_t bCall,uint32_t bFlags){
 return aKind==bKind&&aCall==bCall&&aFlags==bFlags;
}
static_assert(samePhase(2,1,1,2,1,1)&&!samePhase(2,1,1,0,1,1)&&!samePhase(0,24,0,0,24,8),"exact phase");
constexpr bool inBurst(uint32_t view,uint32_t base){return base&&view>=base&&view-base<BurstFrames;}
static_assert(inBurst(121,121)&&inBurst(128,121)&&!inBurst(129,121)&&!inBurst(120,121)&&!inBurst(1,0),"burst limits");
struct GpuHistory {
 uint32_t view=0,frame=0,width=0,height=0,format=0,kind=0,call=0,flags=0,uid=0;
 VkImage sourceImage{};
 bool temporal=false;
 float viewDelta=0,clipDelta=0,clip[16]{},priorClip[16]{},worldView[16]{};
};
struct State {
 c43::Pace pace43{};
 c49::Flow flow49{};
 uint32_t id=0,generation=1,view=0,frames=0,cameras=0,poses=0,rejected=0,orphan=0;
#if defined(LDGF_HOST_WIRE_PRESENT)
 uint32_t wireSeen=0,wireLogged=0,wireUnpaired=0;
#endif
 unsigned poseChecks=0,earlyChecks=0;
 uint32_t cameraSince=0,poseSince=0,lastBefore=0,depthOk=0,depthWidth=0,depthHeight=0,depthFormat=0;
 bool before=false;
 bool gpuDisabled=false;
 uint32_t gpuBase=0,gpuAttempts=0,gpuCompleted=0,gpuBursts=0,gpuBurstAttempts=0,gpuLastAttemptView=0,gpuAccepted=0;
 uint32_t gpuPhaseKind=0,gpuPhaseCall=0,gpuPhaseFlags=0,gpuChecks=0,gpuViewAttempts=0;
 uint32_t gpuSkipped=0;
 GpuHistory gpuHistory{};
 ldgf_depth::Probe* gpu=nullptr; // explicitly retired on dispatcher, never in DllMain
 ldgf_host_pose::Frame currentPose{},previousPose{};
 ldgf_bridge::Camera trackCamera{},oldTrackCamera{};
 ldgf_bridge::ViewCorrelator observedViews{};
 ldgf_bridge::StudioDrawReceipt studioDraw{};
#if defined(LDGF_HOST_FSR_SOURCE_RECEIPT)
 ldgf_fsr_receipt::Tracker trialSource;
 uint32_t trialGpuChecks=0;
 ldgf_fsr_surface::Tracker trialSurfaces;
#if defined(LDGF_HOST_FSR_WORLD_PHASE_AUDIT)
 ldgf_world_phase_audit::Gate phaseAudit;
#if defined(LDGF_HOST_FSR_PHASE_SURFACE)
 ldgf_phase_surface::Gate phaseSurface;
 IDirect3DDevice9* phaseDevice=nullptr; // borrowed identity, never AddRef
 uint32_t phaseSurfaceCalls=0,phaseLastView=0;
 uint64_t phaseLastFrame=0;
 ldgf_live_binding::Gate liveBinding;
 ldgf_f7_stage::Gate f7Stage;
 ldgf_f7_continuous::Gate f7Continuous;
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
 // One standalone F7 depth+HDR-color owner, independent of prior Camera pilots.
 ldgf_fsr_snapshot::Snapshot* f7PrivateSnapshot=nullptr;
 ldgf_f7_async_gpu::Capture* f7AsyncGpu=nullptr;
 ldgf_c03_prehud::Capture* f7PreHud=nullptr;
#if defined(LDGF_HOST_C03_SHADOW_DRAW)
 ldgf_c03_host_shadow::Capture* f7Shadow=nullptr;
 struct F7ShadowGpuCopy{
  ldgf_fsr_snapshot::Snapshot* snapshot=nullptr;
  ldgf_c03_host_shadow::Receipt receipt{};
#if defined(LDGF_HOST_C03_SHADOW_ALPHA_JOIN)
  ldgf_fsr_snapshot::Snapshot* sceneSnapshot=nullptr;
  ldgf_c03_prehud::Receipt sceneReceipt{};
  ldgf_c03_blackwhite_gpu::Source alphaSource{};
  std::uint32_t alphaSlot=UINT32_MAX;
  bool alphaSubmitted=false;
  c34::Budget alphaBudget{};
  bool replayReported=false;
#endif
  bool quarantined=false;
 };
 std::array<F7ShadowGpuCopy,ldgf_c03_host_shadow::Slots>
   f7ShadowGpuCopies{};
 bool f7ShadowDisabled=false;
#if defined(LDGF_HOST_C03_SHADOW_ALPHA_JOIN)
 ldgf_c03_blackwhite_gpu::Converter* f7ShadowAlphaGpu=nullptr;
 bool f7ShadowAlphaDisabled=false;
 c23::Startup shadowStartup{};
 bool shadowTouched=false;
 uint64_t c39LoggedSerial=0,c40Serial=0;
 ldgf_c03_host_shadow::DrawCounts c40Begin{},c40End{};
#endif
#endif
 ldgf_c03_display_gpu::Converter* f7DisplayGpu=nullptr;
 struct F7ResidualFrame{
  bool reading47=false;
  ldgf_fsr_snapshot::Snapshot* snapshot=nullptr;
  ldgf_c03_prehud::Receipt receipt{};
  ldgf_c03_display_gpu::Source source{};
  std::uint32_t converterSlot=UINT32_MAX;
  bool submitted=false,quarantined=false;
 };
 std::array<F7ResidualFrame,ldgf_c03_display_gpu::Slots>
    f7ResidualFrames{};
 c26::Frame previousRegions{};
 c41::History c41History{};
 bool f7DisplayGpuDisabled=false;
 c23::Startup c23Startup{};
 unsigned c23Copies=0;
 // Per-device source admission watermark: a completed native color
 // receipt must never be submitted twice on later Presents.
 ldgf_c03_deferred::SourceWatermark f7ResidualWatermark{};
 std::uint32_t f7ShadowLatestEpoch=0;
 std::uint64_t f7ShadowLatestPresentSerial=0;
 ldgf_f7_stream_convert::Converter* f7StreamConverter=nullptr;
 struct F7StreamPending {
#if defined(LDGF_HOST_C03_SHADOW_ALPHA_JOIN) && defined(LDGF_HOST_C03_SHADOW_DRAW)
  c34::Budget cloneBudget{};
#endif
  bool copying=false;
  // Real early GPU clone was enqueued while BeforePresent was open.
  bool cloneQueuedBeforePresent=false;
  bool wantClone43=true;
  bool active=false;
  uint32_t outputSlot=UINT32_MAX;
  ldgf_f7_async_gpu::Pair sources{};
  ldgf_f7_stream_convert::Source native{};
 };
 std::array<F7StreamPending,ldgf_f7_stream_convert::Slots> f7StreamPending{};
 std::array<ldgf_f7_async_gpu::Receipt,ldgf_f7_async_gpu::Slots> loggedSources{};
 uint64_t f7StreamLastSubmittedSerial=0;
 bool f7StreamDisabled=false;
#ifdef LDGF_C42_READER
 struct Pending47{
  c42::Lease* clone=nullptr;
  VkDevice device{};VkQueue queue{};
  ldgf_f7_async_gpu::Receipt depth{};
  ldgf_f7_stream_convert::Outputs out{};
  unsigned uid=0;
  c47::Window window{};
 } join47{};
 c42::Field* c42Reader=nullptr;
 c49::Early* early49=nullptr;
 bool c42Stopped=false;
#endif
 ldgf_c01::TicketObserver ticketObserver{};
 uint64_t c37Held=0;
 unsigned c37Samples=0;
 // The Layer has a singleton registration: the exact V1 observer owns
 // it until the native V2 Provider adopts it. Never double-register.
 ldgf_asteria_v2::Provider* f7NativeV2Provider=nullptr;
 ldgf_fsr_snapshot::Snapshot* f7PreviousGpuSnapshot=nullptr;
 ldgf_fsr_convert::Converter* f7SceneConverter=nullptr;
 // Two independent GPU output owners; no consumer lease granted.
 ldgf_fsr_convert::Converter* f7PinnedOutput[2]{};
 ldgf_f7_consumer::Consumer* f7OutputConsumer=nullptr;
  ldgf_f7_sdk::Probe* f7SdkProbe=nullptr;
 uint32_t f7PinnedOutputCount=0,f7OutputTailRemaining=0;
 ldgf_f7_camera::Matrix f7PreviousGpuClip{},f7PendingGpuClip{};
 uint64_t f7PreviousGpuSerial=0,f7PendingGpuSerial=0;
 uint32_t f7SceneConversions=0;
 uint32_t f7CopyAttempts=0,f7CopySuccess=0;
 uint32_t f7LastEpoch=0;
 uint64_t f7LastSerial=0;
 uint32_t f7LastSourceThread=0,f7LastSourceWidth=0,f7LastSourceHeight=0;
 bool f7CopyQuarantined=false,f7CopyDisabled=false,f7HasPrevious=false;
 ldgf_f7_pixels::Summary f7Previous{};
 bool f7HasPreviousCamera=false;
 ldgf_f7_camera::Observation f7PreviousCamera{};
 ldgf_bridge::F7EngineCameraWitness f7PendingEngineCamera{};
 uint32_t f7PendingEngineUid=0;
 bool f7PendingEngine=false,f7HasPreviousEngine=false;
 ldgf_f7_camera::Observation f7PreviousEngine{};
 ldgf_f7_sparse::Frame f7PreviousSparse{};
 ldgf_f7_sparse::Matrix f7PreviousWorldClip{};
 ldgf_f7_adjacent::Gate f7Adjacent{};
#endif

#endif
#endif
#if defined(LDGF_HOST_FSR_ASYNC_PRESENT)
 ldgf_fsr_async_present::Capture* asyncPresent=nullptr;
 ldgf_fsr_observed_warmup::Gate asyncWarmup;
 bool asyncDisabled=false,asyncSummaryLogged=false;
#endif
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
 ldgf_fsr_snapshot::Snapshot* trialSnapshot=nullptr;
 ldgf_fsr_snapshot::Snapshot* trialPreviousSnapshot=nullptr;
 ldgf_fsr_snapshot::Snapshot* trialPresentColor=nullptr;
 ldgf_fsr_snapshot::Snapshot* trialPreviousPresentColor=nullptr;
 ldgf_fsr_pair::Gate trialPair;
 ldgf_fsr_cadence::Tracker trialCadence;
 ldgf_fsr_lease::Stream trialStream; // FSR3 receipts only, no dispatch
 uint32_t trialSnapshotAttempts=0,trialSnapshotLastView=0;
 ldgf_fsr_pair::SnapshotReceipt trialPending{};
 ldgf_fsr_convert::Converter* trialConverter=nullptr;
 float trialPreviousClip[16]{},trialPendingClip[16]{};
 bool trialPendingValid=false;
 bool trialContextAttempted=false;
 bool trialSnapshotPoisoned=false;
 ldgf_fsr_near::Gate trialNear;
#endif
#endif
};
std::array<State,8> states{};
// Used by private shadow GPU ownership helpers declared below.
bool f7ShadowAlphaJoinPilot=false;
bool c41Frames=false,c42Enabled=false,c45Field=false;
bool f7ReplayTiles=false,f7PrivateJoin=false;
// C03 display source pixels are copied by D3D9 on the owning Host thread.
// Two follow-up Vulkan phases run without blocking Present: first a
// borrowed-color native copy into fenced private VkImages, then a compute
// dispatch which only reads those private images and produces an OFFSCREEN
// source replay, signed RGB residual and changed-region mask.
#if defined(LDGF_HOST_FSR_PHASE_SURFACE) && defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
void c03StartResidual(State& s,IDirect3DDevice9* d,
                      const ldgf_c03_prehud::Receipt& receipt)noexcept{
 if(s.f7DisplayGpuDisabled||!s.f7PreHud||!d||
    !receipt.originalPresentSucceeded||!receipt.finalDisplayColorCopied||
    !receipt.gpuCopiesComplete||
    !s.f7ResidualWatermark.canClaim(
      receipt.generation,receipt.epoch,receipt.serial,
      s.generation,s.f7ShadowLatestEpoch))
  return;
 State::F7ResidualFrame* free=nullptr;
 for(auto& item:s.f7ResidualFrames)
  if(!item.snapshot&&!item.quarantined){free=&item;break;}
 if(!free)return; // fail closed under GPU backpressure
 auto* snapshot=new(std::nothrow) ldgf_fsr_snapshot::Snapshot;
 if(!snapshot){s.f7DisplayGpuDisabled=true;return;}
 IDirect3DSurface9 *pre=nullptr,*final=nullptr;
 if(!s.f7PreHud->acquireColors(receipt.slot,receipt.generation,
                                receipt.serial,&pre,&final)){
  delete snapshot;return;
 }
 // Admission happens only after the real D3D9 fence, and no later
 // AfterPresent is allowed to replay this same serial into Vulkan.
 if(!s.f7ResidualWatermark.claim(
       receipt.generation,receipt.epoch,receipt.serial,
       s.generation,s.f7ShadowLatestEpoch)){
  if(final)final->Release();
  if(pre)pre->Release();
  delete snapshot;
  s.f7PreHud->releaseColors(receipt.slot,receipt.generation,
                             receipt.serial,true);
  return;
 }
 try {
  if(ldgf_c16::matches(s.id,receipt.generation,receipt.epoch,receipt.serial,receipt.stageUid)&&
     receipt.presentUid==receipt.beforePresentUid&&receipt.presentUid){
   auto* page=ldgf_c16::page;
   if(!page->present){page->presentUid=receipt.presentUid;InterlockedExchange(&page->present,1);}
   if(page->present==1&&page->presentUid==receipt.presentUid){
    if(ldgf_c16::finalViewportUid!=receipt.presentUid)page->rows[1].viewportKnown=0;
    const bool hasPre=ldgf_c16::preUid&&ldgf_c16::preUid==receipt.candidateUid&&
     receipt.stageUid<receipt.candidateUid&&receipt.candidateUid<receipt.presentUid;
    snapshot->requestC16(&page->rows[1],hasPre?&ldgf_c16::preRow:nullptr);
    std::fprintf(logFile,"LDGF_C24_BIND device=%u generation=%u epoch=%u serial=%llu stage_uid=%u candidate_uid=%u present_uid=%u pre_bound=%u hud_verified=0\n",
     s.id,receipt.generation,receipt.epoch,static_cast<unsigned long long>(receipt.serial),
     receipt.stageUid,receipt.candidateUid,receipt.presentUid,unsigned(hasPre));
   }
  }
  if(c41Frames||ldgf_c16::enabled)snapshot->requestRegions();
  snapshot->beginColorPairAsync(d,pre,final,
                               receipt.width,receipt.height);
  ++s.c23Copies;
  free->snapshot=snapshot;
  free->receipt=receipt;
  // No image leases escape to FFX or native Layer.
  std::fprintf(logFile,
   "LDGF_C03_RESIDUAL_NATIVE_COPY schema=1 device=%u generation=%u serial=%llu pre_uid=%u present_uid=%u slot=%u queued=1 gpu_fenced=0 independent_com_owner=1 sdk_dispatch=0 generated_present=0\n",
   s.id,receipt.generation,
   static_cast<unsigned long long>(receipt.serial),
   receipt.candidateUid,receipt.presentUid,receipt.slot);
 }catch(...){
  // An interrupted DXVK QueueSubmit/layout restoration may have
  // submitted work: keep the native Snapshot and both source color
  // leases quarantined, never free a possibly GPU-owned VkImage.
  free->snapshot=snapshot;free->receipt=receipt;
  free->quarantined=true;
  s.f7DisplayGpuDisabled=true;
  std::fprintf(logFile,
   "LDGF_C03_RESIDUAL_QUARANTINE stage=native_color_copy generation=%u serial=%llu native_gpu_state=unknown sdk_dispatch=0\n",
   receipt.generation,static_cast<unsigned long long>(receipt.serial));
 }
 if(final)final->Release();
 if(pre)pre->Release();
}
#ifdef LDGF_C42_READER
void c47Drop(State& s,IDirect3DDevice9* d)noexcept{
 auto& p=s.join47;if(!p.clone)return;
 const auto live=ldgf_f7_stream_host::native(d);
 const bool safe=live.dxvk.p&&live.device==p.device&&live.queue==p.queue&&
    p.clone->gpuCopyFenceVerified()&&p.clone->retire();
 if(safe)delete p.clone;else s.f7StreamDisabled=true;
 std::fprintf(logFile,"LDGF_C47_DROP serial=%llu age=%u retired=%u quarantine=%u submit=0\n",
    static_cast<unsigned long long>(p.depth.serial),p.window.age,unsigned(safe),unsigned(!safe));
 p={};
}
template<class List>
void c47Service(State& s,IDirect3DDevice9* d,const List& colors,unsigned count,bool ok)noexcept{
 auto& p=s.join47;
 if(!p.clone)return;
 auto* field=s.c42Reader;
 const auto live=ldgf_f7_stream_host::native(d);
 const bool valid=ok&&field&&!field->stopped&&!field->reader.owner&&!s.f7StreamDisabled&&
  !s.f7DisplayGpuDisabled&&s.generation==p.depth.generation&&s.f7ShadowLatestEpoch==p.depth.sourceEpoch&&
  live.dxvk.p&&live.device==p.device&&live.queue==p.queue;
 const auto exact=[&](const auto& c){
   return c46::matches(c,p.depth,p.uid)&&
    ldgf_c03_exact_ticket::equalIdentity(c.nativeTicket,p.depth.observedTicket);
 };
 const ldgf_c03_prehud::Receipt* ready=nullptr;
 for(unsigned i=0;i<count;++i)if(exact(colors[i]))ready=&colors[i];
 State::F7ResidualFrame* slot=nullptr;
 for(auto& x:s.f7ResidualFrames)
  if(x.snapshot&&!x.quarantined&&x.submitted&&exact(x.receipt))slot=&x;
 const auto action=p.window.step(valid,ready!=nullptr,slot!=nullptr);
 if(action==c47::Window::Wait)return;
 if(action==c47::Window::Claim){
  const auto before=s.c23Copies;
  if(before<12)c03StartResidual(s,d,*ready);
  p.window.admitted=s.c23Copies>before;
  return;
 }
 if(action==c47::Window::Join&&slot){
  const auto& src=slot->source;
  c27_replay::Tiles tiles{};
  const bool ref=c48::enabled&&slot->snapshot->readReplayTiles(tiles);
  if(src.valid()&&src.device==live.device&&src.queue==live.queue&&src.family==live.family&&
     src.width==p.clone->pixelWidth()&&src.height==p.clone->pixelHeight()&&
     src.generation==p.depth.generation&&src.epoch==p.depth.sourceEpoch&&src.serial==p.depth.serial&&
     src.presentUid==p.uid&&src.stageUid==p.depth.stageUid&&
     field->start(live,p.clone,p.out,p.uid,logFile,{src.before,src.final,src.format,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,ref?tiles.data:nullptr})){
    slot->reading47=true;
    if(c48::enabled)std::fprintf(logFile,
     "LDGF_C48_PRIVATE generation=%u epoch=%u serial=%llu uid=%u acquire=%llu after_present=1 accepted=%u submit=0\n",
     src.generation,src.epoch,static_cast<unsigned long long>(src.serial),p.uid,
     static_cast<unsigned long long>(p.depth.observedTicket.acquireId),unsigned(!field->reader.uncertain));
    std::fprintf(logFile,"LDGF_C47_JOIN serial=%llu uid=%u acquire=%llu age=%u queued=%u quarantine=%u layer_lease=0 submit=0\n",
     static_cast<unsigned long long>(src.serial),p.uid,static_cast<unsigned long long>(p.depth.observedTicket.acquireId),
     p.window.age,unsigned(!field->reader.uncertain),unsigned(field->reader.uncertain));
    p={};return;
  }
 }
 c47Drop(s,d);
}
#endif
void c03ServiceResidual(State& s,IDirect3DDevice9* d,uint32_t uid)noexcept{
 if(s.f7DisplayGpuDisabled||!d||!s.f7PreHud)return;
 for(auto& item:s.f7ResidualFrames){
  if(!item.snapshot||item.quarantined)continue;
  if(!item.submitted){
   if(c41Frames&&c42::olderPending(s.f7ResidualFrames,item))continue;
   if(!item.snapshot->pollAsync(d)){
    if(item.snapshot->asyncPoisoned()){
     item.quarantined=true;s.f7DisplayGpuDisabled=true;
    }
    continue;
   }
   if(!item.snapshot->asyncReady()){
    item.quarantined=true;s.f7DisplayGpuDisabled=true;continue;
   }
   if(ldgf_c16::matches(s.id,item.receipt.generation,item.receipt.epoch,item.receipt.serial,item.receipt.stageUid)&&
      ldgf_c16::page->presentUid==item.receipt.presentUid){item.snapshot->publishC16(uid);ldgf_c19::emit(logFile,ldgf_c16::page,1);
       ldgf_c19::emit(logFile,ldgf_c16::page,2,&ldgf_c16::preRow);}
   item.snapshot->reportRegions(s.previousRegions,logFile,s.id,item.receipt,uid,c41Frames?&s.c41History:nullptr);
   const auto resources=item.snapshot->colorPairResources();
   auto source=ldgf_c03_display_host::source(item.receipt,resources);
   if(!source.valid()){
    item.quarantined=true;s.f7DisplayGpuDisabled=true;continue;
   }
   if(!s.f7DisplayGpu)
    s.f7DisplayGpu=new(std::nothrow) ldgf_c03_display_gpu::Converter;
   if(!s.f7DisplayGpu){
    item.quarantined=true;s.f7DisplayGpuDisabled=true;continue;
   }
   std::uint32_t slot=UINT32_MAX;
   const auto result=ldgf_c03_display_host::submit(
     *s.f7DisplayGpu,d,source,slot);
   if(result==ldgf_c03_display_gpu::Result::Backpressure)
    continue;
   if(result!=ldgf_c03_display_gpu::Result::Submitted){
    item.quarantined=true;s.f7DisplayGpuDisabled=true;
    std::fprintf(logFile,
     "LDGF_C03_RESIDUAL_QUARANTINE stage=compute_submit generation=%u serial=%llu result=%u sdk_dispatch=0\n",
     item.receipt.generation,
     static_cast<unsigned long long>(item.receipt.serial),
     unsigned(result));
    continue;
   }
   item.source=source;item.converterSlot=slot;item.submitted=true;
   std::fprintf(logFile,
    "LDGF_C03_RESIDUAL_GPU_SUBMIT schema=1 device=%u generation=%u serial=%llu native_source_copy_fenced=1 output_slot=%u private_compute=1 native_layer_submit=0 generated_present=0\n",
    s.id,item.receipt.generation,
    static_cast<unsigned long long>(item.receipt.serial),slot);
   continue;
  }
  if(item.reading47)continue;
  if(!s.f7DisplayGpu||!s.f7DisplayGpu->poll(item.converterSlot,item.source)){
   if(!s.f7DisplayGpu||s.f7DisplayGpu->poisoned()){
    item.quarantined=true;s.f7DisplayGpuDisabled=true;
    std::fprintf(logFile,"LDGF_C47_STOP residual_fence_error=1 quarantine=1\n");return;
   }
   continue;
  }
  ldgf_c03_display_gpu::Output out{};
  const bool observed=s.f7DisplayGpu->inspect(item.converterSlot,out);
  const bool retired=observed&&out.fenceComplete&&
     !out.hudCertified&&!out.overlayAlphaCertified&&
     !out.generatedPresent&&s.f7DisplayGpu->retire(
       item.converterSlot,item.source);
  const bool released=retired&&s.f7PreHud->releaseColors(
       item.receipt.slot,item.receipt.generation,
       item.receipt.serial,true);
  if(!released){
   item.quarantined=true;s.f7DisplayGpuDisabled=true;continue;
  }
  const auto serial=item.receipt.serial;
  const auto generation=item.receipt.generation;
  const auto slot=item.converterSlot;
  // Both DXVK return fences and the downstream compute fence have
  // independently signaled: no GPU reader remains on this owner.
  delete item.snapshot;
  item={};
  std::fprintf(logFile,
   "LDGF_C03_RESIDUAL_GPU_RETIRED schema=1 device=%u generation=%u serial=%llu output_slot=%u source_copy_fenced=1 compute_fenced=1 source_leases_released=1 signed_residual=1 gpu_mask=1 exact_alpha_certified=0 sdk_dispatch=0 generated_present=0\n",
   s.id,generation,static_cast<unsigned long long>(serial),slot);
 }
}
void c03CloseResidual(State& s,IDirect3DDevice9* d)noexcept{
 bool converterClosed=true;
 if(s.f7DisplayGpu){
  const auto live=ldgf_f7_stream_host::native(d);
  const bool same=s.f7DisplayGpu->matchesNative(live.device,live.queue);
  converterClosed=s.f7DisplayGpu->closeOnLiveDevice(same);
  if(converterClosed)delete s.f7DisplayGpu;
  // On an unknown or pending VkDevice all native allocations stay
  // quarantined until its destruction. Never call a stale vkDestroy*.
  s.f7DisplayGpu=nullptr;
 }
 for(auto& item:s.f7ResidualFrames){
  if(!item.snapshot)continue;
  const bool safe=converterClosed&&!item.reading47&&!item.quarantined&&
    item.snapshot->asyncReady()&&item.snapshot->nativeMatches(d);
  if(safe){
   if(s.f7PreHud)
    s.f7PreHud->releaseColors(item.receipt.slot,
      item.receipt.generation,item.receipt.serial,true);
   delete item.snapshot;
  }
  item={}; // Unknown native resources intentionally quarantined.
 }
 s.f7DisplayGpuDisabled=true;
}
void c03AbandonResidual(State& s)noexcept{
 // DeviceDestroy is too late to call vkGetFenceStatus or vkDestroy*.
 // Leave submitted native owners COM pinned, never release them into
 // an active/unknown Vulkan queue. Process teardown owns their lifetime.
 s.f7DisplayGpu=nullptr;
 for(auto& item:s.f7ResidualFrames)item={};
 s.f7DisplayGpuDisabled=true;
}
#endif
#if defined(LDGF_HOST_C03_SHADOW_DRAW)
// Real Host x64 Draw* shadow render targets are D3D9 images, not
// serialized x86 pointers. Reuse the existing two-source DXVK Vulkan
// copy with its OWN native queue/return-marker fences. These private
// sources do NOT imply that active occlusion queries or all feedback
// and non-Draw backbuffer mutations have been ruled out.
void c03StartShadowNative(State& s,IDirect3DDevice9* device,
                          const ldgf_c03_host_shadow::Receipt& receipt)noexcept{
 if(s.f7ShadowDisabled||!s.f7Shadow||!device||
    !receipt.originalPresentSucceeded||
    !receipt.d3d9ShadowDrawsActuallyIssued)return;
 State::F7ShadowGpuCopy* frame=nullptr;
 for(auto& item:s.f7ShadowGpuCopies)
  if(!item.snapshot&&!item.quarantined){frame=&item;break;}
 if(!frame)return; // explicit bounded backpressure
 auto* owner=new(std::nothrow) ldgf_fsr_snapshot::Snapshot;
 if(!owner){s.f7ShadowDisabled=true;return;}
 IDirect3DSurface9* black=nullptr;
 IDirect3DSurface9* white=nullptr;
 if(!s.f7Shadow->acquire(receipt,&black,&white)){
  delete owner;return;
 }
 frame->snapshot=owner;frame->receipt=receipt;
 try{
  if(f7ReplayTiles&&c25::sample(receipt.serial))owner->requestRegions();
  owner->beginColorPairAsync(device,black,white,
                            receipt.width,receipt.height);
  if(receipt.serial<=8u||receipt.serial%128u==0u)
   std::fprintf(logFile,
     "LDGF_C03_SHADOW_NATIVE_COPY schema=1 device=%u generation=%u epoch=%u source_serial=%llu draw_replay_count=%u black_render_target=1 white_render_target=1 private_dxvk_copy_submitted=1 return_fences_observed=0 occlusion_queries_certified=0 feedback_read_certified=0 alpha_authorized=0 generated_present=0\n",
     s.id,receipt.generation,receipt.epoch,
     static_cast<unsigned long long>(receipt.serial),
     receipt.originalDraws);
 }catch(...){
  // Unknown native submission status: never drop the Snapshot pins.
  frame->quarantined=true;s.f7ShadowDisabled=true;
  std::fprintf(logFile,
     "LDGF_C03_SHADOW_NATIVE_COPY_QUARANTINE schema=1 generation=%u serial=%llu source_fences_unknown=1 native_gpu_owner_retained=1\n",
     receipt.generation,static_cast<unsigned long long>(receipt.serial));
 }
 if(white)white->Release();
 if(black)black->Release();
}
void c03PollShadowNative(State& s,IDirect3DDevice9* device)noexcept{
 if(!device||!s.f7Shadow)return;
 for(auto& item:s.f7ShadowGpuCopies){
  if(!item.snapshot||item.quarantined)continue;
#if defined(LDGF_HOST_C03_SHADOW_ALPHA_JOIN)
  // Three-image research path owns BOTH native copies and the COM
  // leases until the downstream alpha compute fence completes.
  if(f7ShadowAlphaJoinPilot){
   if(item.sceneSnapshot)continue;
   // A matching real scene may still be completing its D3D9 copies.
   // Retain shadow VkImages briefly so a LATER Host Present can attach
   // the exact source. Two newer serials bound this wait to three slots.
   const bool exact=s.f7PreHud&&s.f7PreHud->hasLiveSource(
        item.receipt.generation,item.receipt.epoch,item.receipt.serial,
        item.receipt.stageUid,item.receipt.candidateUid,
        item.receipt.presentUid);
   if(ldgf_c03_deferred::retainShadow(
        item.receipt.generation,s.generation,
        item.receipt.epoch,s.f7ShadowLatestEpoch,
        item.receipt.serial,s.f7ShadowLatestPresentSerial,exact))
    continue;
  }
#endif
  if(!item.snapshot->pollAsync(device)){
   if(item.snapshot->asyncPoisoned()){
    item.quarantined=true;s.f7ShadowDisabled=true;
   }
   continue;
  }
  if(!item.snapshot->asyncReady()){
   item.quarantined=true;s.f7ShadowDisabled=true;continue;
  }
  const auto pixels=item.snapshot->colorPairResources();
  const bool nativeProof=pixels.fullyFenced&&pixels.preAlpha&&
      pixels.finalDisplay&&pixels.preAlpha!=pixels.finalDisplay&&
      pixels.width==item.receipt.width&&
      pixels.height==item.receipt.height;
  const bool released=nativeProof&&s.f7Shadow->releaseGpu(
      item.receipt,true);
  if(!released){
   item.quarantined=true;s.f7ShadowDisabled=true;
   continue;
  }
  if(item.receipt.serial<=8u||item.receipt.serial%128u==0u)
   std::fprintf(logFile,
      "LDGF_C03_SHADOW_NATIVE_FENCED schema=1 device=%u generation=%u epoch=%u serial=%llu black_white_vk_images_distinct=%u real_gpu_copy_fenced=%u source_owners_released=%u native_alpha_inputs_candidate=1 occlusion_query_safety_unproved=1 feedback_safety_unproved=1 exact_ui_alpha_certified=0 sdk_dispatch=0 generated_present=0\n",
      s.id,item.receipt.generation,item.receipt.epoch,
      static_cast<unsigned long long>(item.receipt.serial),
      unsigned(pixels.preAlpha!=pixels.finalDisplay),
      unsigned(nativeProof),unsigned(released));
  delete item.snapshot;item={};
 }
}
void c03CloseShadowNative(State& s,IDirect3DDevice9* device,
                          bool live)noexcept{
 s.f7ShadowDisabled=true;
 if(!live||!device){
  for(auto& item:s.f7ShadowGpuCopies)item={}; // deliberate quarantine
  return;
 }
 c03PollShadowNative(s,device);
 for(auto& item:s.f7ShadowGpuCopies){
  if(!item.snapshot)continue;
  const bool safe=!item.quarantined&&
      item.snapshot->asyncReady()&&
      item.snapshot->nativeMatches(device);
  if(safe){
   if(s.f7Shadow)s.f7Shadow->releaseGpu(item.receipt,true);
   delete item.snapshot;
  }
  item={}; // quarantined owners are intentionally NOT vkDestroyed
 }
}
#if defined(LDGF_HOST_C03_SHADOW_ALPHA_JOIN)
// Join the ACTUAL same-serial x64 Host black/white Draw images with a
// third ORIGINAL PRE-HUD scene candidate, copied by its own TWO fences.
// That third image is NOT generated FSR3 content, so the compute shader
// must force replayProven=0 and its independent Alpha mask to ZERO.
void c03AttachShadowScene(State& s,IDirect3DDevice9* d,
                          const ldgf_c03_prehud::Receipt& scene)noexcept{
 if(!f7ShadowAlphaJoinPilot||s.f7ShadowAlphaDisabled||
    !s.f7Shadow||!s.f7PreHud||!d||
    !scene.originalPresentSucceeded||!scene.d3d9CopyIssued||
    !scene.finalDisplayColorCopied||!scene.gpuCopiesComplete)return;
 State::F7ShadowGpuCopy* item=nullptr;
 for(auto& candidate:s.f7ShadowGpuCopies)
  if(candidate.snapshot&&!candidate.quarantined&&!candidate.sceneSnapshot&&
     candidate.receipt.serial==scene.serial&&
     candidate.receipt.epoch==scene.epoch&&
     candidate.receipt.generation==scene.generation&&
     candidate.receipt.stageUid==scene.stageUid&&
     candidate.receipt.candidateUid==scene.candidateUid&&
     candidate.receipt.presentUid==scene.presentUid){
   item=&candidate;break;
  }
 if(!item)return;
 IDirect3DSurface9* pre=nullptr;
 IDirect3DSurface9* final=nullptr;
 if(!s.f7PreHud->acquireColors(scene.slot,scene.generation,
        scene.serial,&pre,&final))return;
 auto* capture=new(std::nothrow) ldgf_fsr_snapshot::Snapshot;
 if(!capture){
  s.f7PreHud->releaseColors(scene.slot,scene.generation,
       scene.serial,true); // no GPU copy was submitted
  if(pre)pre->Release();
  if(final)final->Release();
  return;
 }
 item->sceneSnapshot=capture;
 item->sceneReceipt=scene;
 try{
  if(f7ReplayTiles&&c25::sample(scene.serial))capture->requestRegions();
  capture->beginColorPairAsync(d,pre,final,scene.width,scene.height);
  if(scene.serial<=8u||scene.serial%128u==0u)
   std::fprintf(logFile,
     "LDGF_C03_ALPHA_JOIN_SOURCE schema=1 generation=%u epoch=%u serial=%llu shadow_draws=%u original_prehud_source=1 scene_is_generated=0 native_copy_submitted=1 alpha_allowed=0 sdk_dispatch=0 native_present=0\n",
     scene.generation,scene.epoch,
     static_cast<unsigned long long>(scene.serial),
     item->receipt.originalDraws);
 }catch(...){
  item->quarantined=true;s.f7ShadowAlphaDisabled=true;
  std::fprintf(logFile,
     "LDGF_C03_ALPHA_JOIN_QUARANTINE stage=third_gpu_source generation=%u serial=%llu native_fences_unknown=1\n",
     scene.generation,static_cast<unsigned long long>(scene.serial));
 }
 if(pre)pre->Release();
 if(final)final->Release();
}
// Historical source identity only. Never pass either ticket back to a Layer.
bool c34Match(const State& s,const State::F7StreamPending& stream,
              const State::F7ShadowGpuCopy& color,c34::Frame& key)noexcept{
 const auto& a=stream.sources.current;
 const auto& b=color.sceneReceipt;
 const auto& src=color.alphaSource;
 const auto uid=stream.sources.privateEarlyConversion?
    stream.sources.expectedCurrentPresentUid:a.presentUid;
 if(!stream.active||!stream.copying||!color.alphaSubmitted||color.quarantined||
    !color.snapshot||!color.sceneSnapshot||!src.fourInputs()||
    !a.exactTicketRequeried||!a.exactConsumerQueueObserved||!b.nativeTicketExactlyRequeried||
    !b.originalPresentSucceeded||!b.gpuCopiesComplete||b.beforePresentUid!=b.presentUid||
    b.generation!=s.generation||src.serial!=b.serial||src.epoch!=b.epoch||
    src.generation!=b.generation||src.width!=b.width||src.height!=b.height||
    src.device!=stream.native.device||src.queue!=stream.native.queue||
    src.physical!=stream.native.physical||src.family!=stream.native.family||
    a.observedTicket.device!=ldgf_c03_shadow_alpha_host::token(src.device))return false;
 key={a.generation,a.sourceEpoch,a.stageUid,uid,a.width,a.height,a.serial,a.observedTicket};
 return c34::sameOrigin(key,{b.generation,b.epoch,b.stageUid,b.presentUid,
                              b.width,b.height,b.serial,b.nativeTicket});
}
void c03ServiceShadowAlpha(State& s,IDirect3DDevice9* d,bool allowHold=false)noexcept{
 if(!f7ShadowAlphaJoinPilot||!d||!s.f7Shadow)return;
 if(!s.f7PreHud){
  // A rejected/missing Type10 pre-HUD capture must not permanently
  // occupy 3 real black/white slots. They still retire on both fences.
  c03PollShadowNative(s,d);
  return;
 }
 for(auto& item:s.f7ShadowGpuCopies){
  if(!item.snapshot||!item.sceneSnapshot||item.quarantined)continue;
  if(!item.alphaSubmitted){
   if(!item.snapshot->pollAsync(d)||
      !item.sceneSnapshot->pollAsync(d)){
    if(item.snapshot->asyncPoisoned()||
       item.sceneSnapshot->asyncPoisoned()){
     item.quarantined=true;s.f7ShadowAlphaDisabled=true;
    }
    continue;
   }
   if(!item.snapshot->asyncReady()||
      !item.sceneSnapshot->asyncReady()){
    item.quarantined=true;s.f7ShadowAlphaDisabled=true;
    continue;
   }
   const auto s0=item.snapshot->colorPairResources();
   const auto s1=item.sceneSnapshot->colorPairResources();
   const auto source=ldgf_c03_shadow_alpha_host::source(
      item.receipt,item.sceneReceipt,s0,s1);
   if(!source.privateResearchValid()){
    // No VkQueueSubmit has happened at this stage, but the mismatch
    // is a structural error: keep native source owners quarantined.
    item.quarantined=true;s.f7ShadowAlphaDisabled=true;
    continue;
   }
   if(f7ReplayTiles&&!item.replayReported&&c25::sample(source.serial)){
    item.replayReported=true;
    c27_replay::Tiles replay{},scene{};
    const auto& r=item.sceneReceipt;
    const bool observed=r.stageUid<r.candidateUid&&r.candidateUid<r.presentUid&&
       r.presentUid==r.beforePresentUid&&item.snapshot->readReplayTiles(replay)&&
       item.sceneSnapshot->readReplayTiles(scene);
    c27_replay::Overlay overlay{};
    const auto result=observed?c27_replay::check(replay,scene,&overlay):c27_replay::Result{};
    unsigned covered=0;
    for(unsigned i=3;i<sizeof overlay.rgba;i+=4)covered+=overlay.rgba[i]!=0;
    std::fprintf(logFile,"LDGF_C31_OVERLAY generation=%u epoch=%u serial=%llu observed=%u partial=%u opaque=%u retained_pixels=%u hud_certified=0\n",
       r.generation,r.epoch,static_cast<unsigned long long>(r.serial),unsigned(observed),result.partial,result.opaque,covered);
    std::fprintf(logFile,
      "LDGF_C27_REPLAY device=%u generation=%u epoch=%u serial=%llu stage=%u draw=%u present=%u observed=%u pixels=%u changed=%u explained=%u invalid=%u mismatch=%u peak=%u hud_certified=0 display=0\n",
      s.id,r.generation,r.epoch,static_cast<unsigned long long>(r.serial),r.stageUid,
      r.candidateUid,r.presentUid,unsigned(observed),observed?64u*c25::count:0u,
      result.changed,result.explained,result.invalid,result.mismatch,result.peak);
   }
   if(!s.f7ShadowAlphaGpu)
    s.f7ShadowAlphaGpu=new(std::nothrow)
      ldgf_c03_blackwhite_gpu::Converter;
   if(!s.f7ShadowAlphaGpu){
    item.quarantined=true;s.f7ShadowAlphaDisabled=true;
    continue;
   }
   std::uint32_t slot=UINT32_MAX;
   const auto result=ldgf_c03_shadow_alpha_host::submit(
      *s.f7ShadowAlphaGpu,d,source,slot);
   if(result==ldgf_c03_blackwhite_gpu::Result::Backpressure)
    continue;
   if(result!=ldgf_c03_blackwhite_gpu::Result::Submitted){
    item.quarantined=true;s.f7ShadowAlphaDisabled=true;
    std::fprintf(logFile,
      "LDGF_C03_ALPHA_JOIN_QUARANTINE stage=compute_submit generation=%u serial=%llu result=%u\n",
      source.generation,
      static_cast<unsigned long long>(source.serial),unsigned(result));
    continue;
   }
   item.alphaSource=source;item.alphaSlot=slot;
   item.alphaSubmitted=true;
   if(source.serial<=8u||source.serial%128u==0u)
    std::fprintf(logFile,
      "LDGF_C03_ALPHA_JOIN_GPU_SUBMITTED schema=1 generation=%u epoch=%u serial=%llu source_three_images_fenced=1 third_is_original_prehud=1 gpu_alpha_push_replay_proven=0 offscreen_only=1\n",
      source.generation,source.epoch,
      static_cast<unsigned long long>(source.serial));
   continue;
  }
  ldgf_c03_blackwhite_gpu::Output out{};
  if(!s.f7ShadowAlphaGpu||
     (!s.f7ShadowAlphaGpu->inspect(item.alphaSlot,out)&&
      !s.f7ShadowAlphaGpu->poll(item.alphaSlot,item.alphaSource)))continue;
  const bool checked=s.f7ShadowAlphaGpu->inspect(item.alphaSlot,out)&&
      out.fenceComplete&&out.researchPreviewOnly&&
      out.thirdInputIsOriginalPreHud&&!out.alphaAuthorized&&
      !out.gameDrawsVerified&&!out.nativeLayerSubmitted&&
      !out.generatedPresent&&out.validMask&&out.premultipliedUi&&
      out.composite;
  if(checked&&out.uiFormat==VK_FORMAT_R8G8B8A8_UNORM&&item.alphaSource.fourInputs()&&
     (out.serial<=8u||out.serial%128u==0u))
   std::fprintf(logFile,"LDGF_C33_REPLAY generation=%u epoch=%u serial=%llu width=%u height=%u four_images=1 rgba8_preview=1 compute_fenced=1 pixel_readback=0 hud_certified=0 native_submit=0\n",
    out.generation,out.epoch,static_cast<unsigned long long>(out.serial),out.width,out.height);
  if(allowHold&&checked&&f7PrivateJoin&&!s.f7StreamDisabled&&!s.f7ShadowAlphaDisabled){
   c34::Frame key{};
   bool hold=false;
   for(const auto& stream:s.f7StreamPending)
    if(c34Match(s,stream,item,key)){
     hold=item.alphaBudget.defer(key,s.generation,s.f7ShadowLatestEpoch,s.f7ShadowLatestPresentSerial);
     break;
    }
   if(hold)continue;
  }
  const bool retired=checked&&
      s.f7ShadowAlphaGpu->retire(item.alphaSlot,item.alphaSource);
  const bool released=retired&&
      s.f7Shadow->releaseGpu(item.receipt,true)&&
      s.f7PreHud->releaseColors(item.sceneReceipt.slot,
         item.sceneReceipt.generation,item.sceneReceipt.serial,true);
  if(!released){
   item.quarantined=true;s.f7ShadowAlphaDisabled=true;
   continue;
  }
  const auto serial=item.receipt.serial;
  const auto generation=item.receipt.generation;
  // Both producer return fences AND independent compute consumer
  // fence are retired. Now—and only now—drop private VkImage owners.
  delete item.sceneSnapshot;
  delete item.snapshot;
  item={};
  if(serial<=8u||serial%128u==0u)
   std::fprintf(logFile,
      "LDGF_C03_ALPHA_JOIN_GPU_RETIRED schema=1 generation=%u serial=%llu real_shadow_gpu_copy=1 independent_prehud_gpu_copy=1 compute_fence=1 source_leases_released=1 alpha_proven_zero=1 original_scene_only=1 sdk_dispatch=0 generated_present=0\n",
      generation,static_cast<unsigned long long>(serial));
 }
 // If no matching pre-HUD scene was captured, fall back to the proven
 // shadow-only fenced retirement instead of clogging the 3-slot ring.
 c03PollShadowNative(s,d);
}
void c03CloseShadowAlpha(State& s,IDirect3DDevice9* d,
                         bool live)noexcept{
 if(!live||!d){
  // Never VkDestroy or query fence after Host DeviceDestroy.
  s.f7ShadowAlphaGpu=nullptr;
  for(auto& item:s.f7ShadowGpuCopies)
   if(item.sceneSnapshot)item.quarantined=true;
  s.f7ShadowAlphaDisabled=true;return;
 }
 c03ServiceShadowAlpha(s,d);
 if(s.f7ShadowAlphaGpu){
  const auto liveGpu=ldgf_f7_stream_host::native(d);
  const bool same=s.f7ShadowAlphaGpu->matchesNative(
      liveGpu.device,liveGpu.queue);
  if(s.f7ShadowAlphaGpu->closeOnLiveDevice(same))
   delete s.f7ShadowAlphaGpu;
  s.f7ShadowAlphaGpu=nullptr; // outstanding GPU owners quarantined
 }
 for(auto& item:s.f7ShadowGpuCopies){
  if(!item.sceneSnapshot)continue;
  const bool safe=!item.quarantined&&
       !item.alphaSubmitted&&item.snapshot&&
       item.snapshot->asyncReady()&&
       item.sceneSnapshot->asyncReady()&&
       item.sceneSnapshot->nativeMatches(d);
  if(safe){
   s.f7PreHud->releaseColors(item.sceneReceipt.slot,
      item.sceneReceipt.generation,item.sceneReceipt.serial,true);
   delete item.sceneSnapshot;
   item.sceneSnapshot=nullptr;
  }else item.quarantined=true;
 }
 s.f7ShadowAlphaDisabled=true;
}
#endif

#endif


// The previous GPU depth diagnostic waits synchronously for Vulkan/D3D9
// fences. It can be enabled explicitly for controlled profiling, but
// must not contaminate the next baseline-vs-semantic FG comparison.
bool syncDepthPilot=false;
#if defined(LDGF_HOST_WIRE_PRESENT)
bool wirePresentPilot=false;
// Host-only configuration lives alongside the DLL, not in the game process.
// Explicit INI values override legacy environment variables; absent/malformed
// values fail closed. Only the research wire receipt observes Present IDs.
bool requestedWirePresentPilot() noexcept {
 wchar_t dllPath[32768]{};
 const DWORD n=GetModuleFileNameW(module,dllPath,32768);
 if(n&&n<32768){
  wchar_t* slash=wcsrchr(dllPath,L'\\');
  if(slash&&wcscpy_s(slash+1,32768-static_cast<size_t>(slash+1-dllPath),
                     L"hostplugin.ini")==0){
   wchar_t value[8]{};
   const DWORD len=GetPrivateProfileStringW(
     L"LDGF",L"WirePresent",L"",value,8,dllPath);
   if(len)return len==1&&value[0]==L'1';
  }
 }
 wchar_t value[3]{};
 const DWORD size=GetEnvironmentVariableW(L"LDGF_HOST_WIRE_PRESENT",value,3);
 return size==1&&value[0]==L'1'&&value[1]==L'\0';
}
#endif
#if defined(LDGF_HOST_FSR_WORLD_PHASE_AUDIT)
bool worldPhaseAuditPilot=false;
bool requestedWorldPhaseAudit() noexcept {
 wchar_t v[3]{};
 const DWORD n=GetEnvironmentVariableW(
     L"LDGF_HOST_FSR_WORLD_PHASE_AUDIT",v,3);
 return n==1u&&v[0]==L'1'&&v[1]==L'\0';
}
#endif
#if defined(LDGF_HOST_FSR_PHASE_SURFACE)
bool phaseSurfacePilot=false;
bool liveBindingPilot=false;
bool f7StagePilot=false,f7ContinuousWire=false;
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
bool f7GpuSnapshotPilot=false,f7DepthTemporalPilot=false;
bool f7CameraAuditPilot=false;
bool f7AdjacentMotionPilot=false,f7SceneGpuConvertPilot=false;
bool f7SceneSdkPilot=false,f7AsyncGpuPilot=false,f7StreamConvertPilot=false;
bool f7ClonePilot=false,f7TicketPilot=false,f7EarlyConvertPilot=false;
bool f7GpuOrderedPilot=false,f7EarlyQueuedClonePilot=false;
bool f7NativeV2SessionPilot=false;
static bool c38Field=false,c39Field=false,c40Field=false;
static std::atomic<bool> c36Enabled{false};
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT) && defined(LDGF_HOST_FSR_PHASE_SURFACE) && defined(LDGF_HOST_FSR_WORLD_PHASE_AUDIT)
static SRWLOCK c36Lock=SRWLOCK_INIT;
static ldgf_c01::TicketObserver c36Early{};
static bool c36Claimed=false;
#endif
bool f7PreHudPilot=false,f7ShadowPilot=false;
bool f7ColorTicketPilot=false;
bool f7DisplayResidualPilot=false;
bool requestedF7StreamConvertPilot(const wchar_t* key=L"F7StreamConvert") noexcept {
 wchar_t path[32768]{};
 const DWORD n=GetModuleFileNameW(module,path,32768);
 if(!n||n>=32768)return false;
 wchar_t* slash=wcsrchr(path,L'\\');
 if(!slash||wcscpy_s(slash+1,32768-static_cast<size_t>(slash+1-path),
                     L"hostplugin.ini")!=0)return false;
 return GetPrivateProfileIntW(L"LDGF",key,0,path)==1;
}

bool requestedF7AsyncGpuPilot() noexcept {
 wchar_t path[32768]{};
 const DWORD n=GetModuleFileNameW(module,path,32768);
 if(!n||n>=32768)return false;
 wchar_t* slash=wcsrchr(path,L'\\');
 if(!slash||wcscpy_s(slash+1,32768-static_cast<size_t>(slash+1-path),
                     L"hostplugin.ini")!=0)return false;
 return GetPrivateProfileIntW(L"LDGF",L"F7AsyncGpu",0,path)==1;
}

bool requestedF7SceneSdkPilot() noexcept {
 wchar_t path[32768]{};
 const DWORD n=GetModuleFileNameW(module,path,32768);
 if(!n||n>=32768)return false;
 wchar_t* slash=wcsrchr(path,L'\\');
 if(!slash||wcscpy_s(slash+1,32768-static_cast<size_t>(slash+1-path),
                       L"hostplugin.ini")!=0)return false;
 return GetPrivateProfileIntW(L"LDGF",L"F7SceneSdkPrivate",0,path)==1;
}
bool requestedF7SceneGpuConvertPilot() noexcept {
 wchar_t path[32768]{};
 const DWORD n=GetModuleFileNameW(module,path,32768);
 if(!n||n>=32768)return false;
 wchar_t* slash=wcsrchr(path,L'\\');
 if(!slash||wcscpy_s(slash+1,32768-static_cast<size_t>(slash+1-path),
                     L"hostplugin.ini")!=0)return false;
 return GetPrivateProfileIntW(L"LDGF",L"F7SceneGpuConvert",0,path)==1;
}
bool requestedF7AdjacentMotionPilot() noexcept {
 wchar_t path[32768]{};
 const DWORD n=GetModuleFileNameW(module,path,32768);
 if(!n||n>=32768)return false;
 wchar_t* slash=wcsrchr(path,L'\\');
 if(!slash||wcscpy_s(slash+1,32768-static_cast<size_t>(slash+1-path),
                     L"hostplugin.ini")!=0)return false;
 return GetPrivateProfileIntW(L"LDGF",L"F7AdjacentMotion",0,path)==1;
}
bool requestedF7CameraAuditPilot() noexcept {
 wchar_t path[32768]{};
 const DWORD n=GetModuleFileNameW(module,path,32768);
 if(!n||n>=32768)return false;
 wchar_t* slash=wcsrchr(path,L'\\');
 if(!slash||wcscpy_s(slash+1,32768-static_cast<size_t>(slash+1-path),
                     L"hostplugin.ini")!=0)return false;
 return GetPrivateProfileIntW(L"LDGF",L"F7CameraAudit",0,path)==1;
}
bool requestedF7DepthTemporalPilot() noexcept {
 wchar_t path[32768]{};
 const DWORD n=GetModuleFileNameW(module,path,32768);
 if(!n||n>=32768)return false;
 wchar_t* slash=wcsrchr(path,L'\\');
 if(!slash||wcscpy_s(slash+1,32768-static_cast<size_t>(slash+1-path),
                     L"hostplugin.ini")!=0)return false;
 return GetPrivateProfileIntW(L"LDGF",L"F7DepthTemporal",0,path)==1;
}
bool requestedF7GpuSnapshotPilot() noexcept {
 wchar_t path[32768]{};
 const DWORD n=GetModuleFileNameW(module,path,32768);
 if(!n||n>=32768)return false;
 wchar_t* slash=wcsrchr(path,L'\\');
 if(!slash||wcscpy_s(slash+1,32768-static_cast<size_t>(slash+1-path),
                     L"hostplugin.ini")!=0)return false;
 return GetPrivateProfileIntW(L"LDGF",L"F7GpuSnapshot",0,path)==1;
}
#endif
bool requestedF7ContinuousWire() noexcept {
 wchar_t path[32768]{};
 const DWORD n=GetModuleFileNameW(module,path,32768);
 if(!n||n>=32768)return false;
 wchar_t* slash=wcsrchr(path,L'\\');
 if(!slash||wcscpy_s(slash+1,32768-static_cast<size_t>(slash+1-path),
                     L"hostplugin.ini")!=0)return false;
 return GetPrivateProfileIntW(L"LDGF",L"F7ContinuousWire",0,path)==1;
}
bool requestedF7StagePilot() noexcept {
 wchar_t path[32768]{};
 const DWORD n=GetModuleFileNameW(module,path,32768);
 if(!n||n>=32768)return false;
 wchar_t* slash=wcsrchr(path,L'\\');
 if(!slash||wcscpy_s(slash+1,32768-static_cast<size_t>(slash+1-path),
                    L"hostplugin.ini")!=0)return false;
 return GetPrivateProfileIntW(L"LDGF",L"F7StageProbe",0,path)==1;
}
bool requestedLiveBindingPilot() noexcept {
 // Explicit opt-in from the same adjacent research-only INI as UID receipts.
 // Strictly default OFF; never enable with a producer-provided phase claim.
 wchar_t path[32768]{};
 const DWORD len=GetModuleFileNameW(module,path,32768);
 if(!len||len>=32768)return false;
 wchar_t* slash=wcsrchr(path,L'\\');
 if(!slash||wcscpy_s(slash+1,32768-static_cast<size_t>(slash+1-path),
                     L"hostplugin.ini")!=0)return false;
 return GetPrivateProfileIntW(L"LDGF",L"LiveBindingProbe",0,path)==1u;
}

bool requestedPhaseSurfacePilot() noexcept {
 wchar_t v[3]{};
 const DWORD n=GetEnvironmentVariableW(
     L"LDGF_HOST_FSR_PHASE_SURFACE",v,3);
 return n==1u&&v[0]==L'1'&&v[1]==L'\0';
}
#endif
#if defined(LDGF_HOST_FSR_ASYNC_PRESENT)
bool asyncPresentPilot=false,markerRetirePilot=false,fastMarkerPilot=false;
bool observedWarmupPilot=false;
bool requestedObservedWarmupPilot() noexcept {
#if defined(LDGF_HOST_FSR_ASYNC_OBSERVED_WARMUP)
 wchar_t v[3]{};
 const DWORD n=GetEnvironmentVariableW(
   L"LDGF_HOST_FSR_ASYNC_OBSERVED_WARMUP",v,3);
 return n==1u&&v[0]==L'1'&&v[1]==L'\0';
#else
 return false;
#endif
}
bool requestedFastMarkerPilot() noexcept {
#if defined(LDGF_HOST_FSR_ASYNC_FAST_MARKER)
 wchar_t v[3]{};
 const DWORD n=GetEnvironmentVariableW(
    L"LDGF_HOST_FSR_ASYNC_FAST_MARKER",v,3);
 return n==1u&&v[0]==L'1'&&v[1]==L'\0';
#else
 return false;
#endif
}
bool requestedMarkerRetirePilot() noexcept {
#if defined(LDGF_HOST_FSR_ASYNC_MARKER_RETIRE)
 wchar_t v[3]{};
 const DWORD n=GetEnvironmentVariableW(
   L"LDGF_HOST_FSR_ASYNC_MARKER_RETIRE",v,3);
 return n==1u&&v[0]==L'1'&&v[1]==L'\0';
#else
 return false;
#endif
}
bool requestedAsyncPresentPilot() noexcept {
 wchar_t v[3]{};
 const DWORD n=GetEnvironmentVariableW(L"LDGF_HOST_FSR_ASYNC_PRESENT",v,3);
 return n==1u&&v[0]==L'1'&&v[1]==L'\0';
}
#endif
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
bool gpuSnapshotPilot=false;
bool requestedGpuSnapshotPilot() noexcept {
 wchar_t v[3]{};
 DWORD n=GetEnvironmentVariableW(L"LDGF_HOST_FSR_GPU_SNAPSHOT",v,3);
 return n==1u&&v[0]==L'1'&&v[1]==L'\0';
}
// Retire only if both Vulkan fence and DXVK source layout return completed.
// Quarantined owners are deliberately detached at Reset/Destroy so they are
// NEVER touched after VkDevice retirement (bounded to one attempted frame).
void retireF7PrivateSnapshot(State& s,bool liveDevice) noexcept {
#if defined(LDGF_HOST_FSR_PHASE_SURFACE)
 auto* p=s.f7PrivateSnapshot;
 if(!p)return;
 if(liveDevice)p->pollRetiredFence();
 if(p->gpuPending()){
  s.f7CopyQuarantined=true;
  std::fprintf(logFile,
   "LDGF_F7_GPU_QUARANTINE device=%u generation=%u pending=1 detached=%u gpu_copy_authority=0 sdk_dispatch=0\n",
    s.id,s.generation,unsigned(!liveDevice));
  // Never free or re-query this pointer after a dying D3D9/Vulkan device.
  if(!liveDevice)s.f7PrivateSnapshot=nullptr;
  return;
 }
 delete p;s.f7PrivateSnapshot=nullptr;
 std::fprintf(logFile,
  "LDGF_F7_GPU_RETIRED device=%u generation=%u fence_and_source_return=1 sdk_dispatch=0\n",
  s.id,s.generation);
#else
 (void)s;(void)liveDevice;
#endif
}
// A native converter may still read BOTH adjacent F7 depth owners.
void retireF7SceneResources(State& s,bool liveDevice,
                            bool detachOnPending=false) noexcept {
 if(!f7SceneGpuConvertPilot)return;
 if(liveDevice){
  if(s.f7SceneConverter)s.f7SceneConverter->pollRetiredFence();
  if(s.f7OutputConsumer)s.f7OutputConsumer->pollRetiredFence();
  if(s.f7SdkProbe)s.f7SdkProbe->pollRetiredFence();
  for(auto* output:s.f7PinnedOutput)if(output)output->pollRetiredFence();
  if(s.f7PrivateSnapshot)s.f7PrivateSnapshot->pollRetiredFence();
  if(s.f7PreviousGpuSnapshot)s.f7PreviousGpuSnapshot->pollRetiredFence();
 }
 const bool pending=(s.f7SceneConverter&&s.f7SceneConverter->gpuPending())||
   (s.f7OutputConsumer&&s.f7OutputConsumer->gpuPending())||
   (s.f7SdkProbe&&s.f7SdkProbe->gpuPending())||
   (s.f7PinnedOutput[0]&&s.f7PinnedOutput[0]->gpuPending())||
   (s.f7PinnedOutput[1]&&s.f7PinnedOutput[1]->gpuPending())||
   (s.f7PrivateSnapshot&&s.f7PrivateSnapshot->gpuPending())||
   (s.f7PreviousGpuSnapshot&&s.f7PreviousGpuSnapshot->gpuPending());
 if(pending){
  s.f7CopyQuarantined=true;
  std::fprintf(logFile,
   "LDGF_F7_SCENE_QUARANTINE device=%u generation=%u pending=1 detached=%u sdk_dispatch=0\n",
   s.id,s.generation,unsigned(detachOnPending||!liveDevice));
  if(detachOnPending||!liveDevice){
   s.f7SceneConverter=nullptr;s.f7PrivateSnapshot=nullptr;
   s.f7PreviousGpuSnapshot=nullptr;
   s.f7PinnedOutput[0]=s.f7PinnedOutput[1]=nullptr;
   s.f7OutputConsumer=nullptr;s.f7SdkProbe=nullptr;
   s.f7PinnedOutputCount=s.f7OutputTailRemaining=0;
  }
  return;
 }
 delete s.f7SceneConverter;s.f7SceneConverter=nullptr;
 // Consumer resources must retire before either image it borrowed.
 delete s.f7OutputConsumer;s.f7OutputConsumer=nullptr;
 delete s.f7SdkProbe;s.f7SdkProbe=nullptr;
 for(auto*& output:s.f7PinnedOutput){delete output;output=nullptr;}
 s.f7PinnedOutputCount=s.f7OutputTailRemaining=0;
 delete s.f7PreviousGpuSnapshot;s.f7PreviousGpuSnapshot=nullptr;
 delete s.f7PrivateSnapshot;s.f7PrivateSnapshot=nullptr;
}
void retireTrialSnapshot(State& s,bool pollFences=false) noexcept {
 // A converter timeout may leave GPU commands reading all four owned
 // private snapshot images. Never free any part of this dependency graph
 // unless every submitted fence has retired. This is a bounded one-shot
 // research pilot; on live-device callbacks we may query fence status
 // without waiting. DeviceDestroy must NOT query a potentially dead VkDevice.
 if(pollFences){
  if(s.trialConverter)s.trialConverter->pollRetiredFence();
  if(s.trialSnapshot)s.trialSnapshot->pollRetiredFence();
  if(s.trialPreviousSnapshot)s.trialPreviousSnapshot->pollRetiredFence();
  if(s.trialPresentColor)s.trialPresentColor->pollRetiredFence();
  if(s.trialPreviousPresentColor)s.trialPreviousPresentColor->pollRetiredFence();
 }
 const ldgf_fsr_retire::Pending owners{
     s.trialConverter&&s.trialConverter->gpuPending(),
     s.trialSnapshot&&s.trialSnapshot->gpuPending(),
     s.trialPreviousSnapshot&&s.trialPreviousSnapshot->gpuPending(),
     s.trialPresentColor&&s.trialPresentColor->gpuPending(),
     s.trialPreviousPresentColor&&s.trialPreviousPresentColor->gpuPending()};
 const bool inFlight=ldgf_fsr_retire::quarantine(owners);
 if(inFlight){
   s.trialSnapshotPoisoned=true;
   // Retain all owners for a later nonblocking fence check.
   // An unretired graph cannot be destroyed or replaced.
   s.trialSnapshotAttempts=2;
   return;
 }
 delete s.trialConverter;s.trialConverter=nullptr;
 delete s.trialSnapshot;s.trialSnapshot=nullptr;
 delete s.trialPreviousSnapshot;s.trialPreviousSnapshot=nullptr;
 delete s.trialPresentColor;s.trialPresentColor=nullptr;
 delete s.trialPreviousPresentColor;s.trialPreviousPresentColor=nullptr;
}
// Present-time color must come from the primary swapchain's backbuffer,
// not from whichever render target happened to remain bound after a camera
// callback. A private color copy survives the original Present and is fenced.
void captureTrialPresentColor(State& s,IDirect3DDevice9* device,
                              uint32_t presentUid) {
 if(!gpuSnapshotPilot||s.trialSnapshotPoisoned||
    !s.trialPendingValid||!device||
    s.trialPair.exhausted()||s.trialSnapshotAttempts>2)return;
 try{
  ldgf_depth::Ref<IDirect3DSurface9> backbuffer;
  ldgf_depth::require(SUCCEEDED(device->GetBackBuffer(
      0,0,D3DBACKBUFFER_TYPE_MONO,backbuffer.put()))&&backbuffer.p,
      "FSR present backbuffer unavailable");
  D3DSURFACE_DESC desc{};
  ldgf_depth::require(SUCCEEDED(backbuffer.p->GetDesc(&desc))&&
      desc.Width==s.trialPending.width&&
      desc.Height==s.trialPending.height&&
      desc.MultiSampleType==D3DMULTISAMPLE_NONE,
      "FSR primary backbuffer extent/MSAA mismatch");
  auto* fresh=new ldgf_fsr_snapshot::Snapshot;
  try{
   const auto copy=fresh->once(device,backbuffer.p,nullptr,
      desc.Width,desc.Height,true);
   ldgf_depth::require(copy.privateGpuComplete,
                       "FSR present GPU color copy incomplete");
  }catch(...){delete fresh;throw;}
  delete s.trialPreviousPresentColor;
  s.trialPreviousPresentColor=s.trialPresentColor;
  s.trialPresentColor=fresh;
  std::fprintf(logFile,
    "LDGF_FSR_PRESENT_COLOR generation=%u view=%u present_uid=%u copied=1 gpu_fenced=1 authoritative_preui=0 sdk_dispatch=0\n",
    s.generation,s.trialPending.view,presentUid);
 }catch(const std::exception& e){
  std::fprintf(logFile,
    "LDGF_FSR_PRESENT_COLOR_REFUSED generation=%u view=%u present_uid=%u reason=%s sdk_dispatch=0\n",
    s.generation,s.trialPending.view,presentUid,e.what());
  retireTrialSnapshot(s);
  s.trialSnapshotAttempts=2;
  s.trialPendingValid=false;
 }
}
void captureTrialSnapshot(State& s,const ldgf_bridge::Camera& c,
                          IDirect3DDevice9* d,uint32_t uid) {
 if(!gpuSnapshotPilot||s.trialSnapshotPoisoned||
    s.trialPair.exhausted()||
    s.trialSnapshotAttempts>=2||!d)return;
 if(!samePhase(c.kind,c.call,c.flags,2,1,1))return;
 if(s.trialPendingValid){
  // Refuse overlapping scenes before the preceding Present completes.
  s.trialSnapshotAttempts=2;
  s.trialPendingValid=false;
  retireTrialSnapshot(s);
  return;
 }
 if(c.view==s.trialSnapshotLastView)return;
 ++s.trialSnapshotAttempts;
 s.trialSnapshotLastView=c.view; // Never retry a partial Vulkan submission.
 ldgf_depth::Ref<IDirect3DSurface9> color,depth;
 try {
  ldgf_depth::require(SUCCEEDED(d->GetRenderTarget(0,color.put()))&&color.p,
                      "snapshot color target absent");
  ldgf_depth::require(SUCCEEDED(d->GetDepthStencilSurface(depth.put()))&&depth.p,
                      "snapshot depth target absent");
  D3DVIEWPORT9 vp{};
  ldgf_depth::require(SUCCEEDED(d->GetViewport(&vp))&&
    vp.X==0&&vp.Y==0&&vp.MinZ==0.f&&vp.MaxZ==1.f&&
    vp.Width==c.width&&vp.Height==c.height,"snapshot viewport mismatch");
  // Hold the two completed GPU images until both have been observed.
  // They are NOT exposed to FidelityFX and have no producer/consumer lease.
  if(s.trialSnapshot){
   delete s.trialPreviousSnapshot;
   s.trialPreviousSnapshot=s.trialSnapshot;
   s.trialSnapshot=nullptr;
  }
  s.trialSnapshot=new ldgf_fsr_snapshot::Snapshot();
  const auto r=s.trialSnapshot->once(d,color.p,depth.p,c.width,c.height);
  // Pair admission must wait for this exact camera frame's successful
  // ordered primary Present; a fenced copy alone is insufficient.
  s.trialPending={s.generation,c.view,uid,r.width,r.height,
    r.colorFormat,r.depthFormat,r.privateGpuComplete,r.privateGpuComplete};
  s.trialPendingValid=true;
  std::memcpy(s.trialPendingClip,c.clip,sizeof(c.clip));
  std::fprintf(logFile,
   "LDGF_FSR_GPU_COPY device=%u generation=%u uid=%u view=%u extent=%u,%u color_format=%u depth_format=%u fence_complete=%u elapsed_ms=%.3f source_qualified=0 fsr_inputs_ready=0 sdk_dispatch=0\n",
   s.id,s.generation,uid,c.view,r.width,r.height,r.colorFormat,
   r.depthFormat,unsigned(r.privateGpuComplete),r.elapsedMs);
 }catch(const std::exception& e){
  std::fprintf(logFile,
   "LDGF_FSR_GPU_COPY_REFUSED device=%u uid=%u view=%u reason=%s permanent=1\n",
   s.id,uid,c.view,e.what());
  retireTrialSnapshot(s);
  s.trialPendingValid=false;
  s.trialSnapshotAttempts=2;
 }catch(...){
  std::fprintf(logFile,
   "LDGF_FSR_GPU_COPY_REFUSED device=%u uid=%u view=%u reason=unknown permanent=1\n",
   s.id,uid,c.view);
  retireTrialSnapshot(s);
  s.trialPendingValid=false;
  s.trialSnapshotAttempts=2;
 }
 std::fflush(logFile);
}
#endif
#if defined(LDGF_HOST_FSR_ASYNC_PRESENT)
void reportAsyncCpuTiming(State& s,const ldgf_fsr_async_present::Capture& owner) noexcept {
 // Sums in microseconds across successful/attempted bounded source stages.
 // These are CPU-side API/queue costs, not GPU frame times or FSR3 output.
 std::fprintf(logFile,
  "LDGF_ASYNC_COLOR_CPU device=%u generation=%u captures=%u source_flush_us=%llu copy_lock_us=%llu copy_submit_us=%llu return_flush_us=%llu marker_lock_us=%llu marker_submit_us=%llu dxvk_busy_query_us=%llu dxvk_busy_query_calls=%u poll_cpu_us=%llu copy_lock_samples=%u copy_lock_first_us=%llu copy_lock_rest_us=%llu copy_lock_p50_us=%llu copy_lock_p95_us=%llu copy_lock_max_us=%llu copy_lock_slow1ms=%u gpu_duration_measured=0 sdk_dispatch=0\n",
  s.id,s.generation,owner.captures(),
  static_cast<unsigned long long>(owner.sourceFlushUs()),
  static_cast<unsigned long long>(owner.copyLockUs()),
  static_cast<unsigned long long>(owner.copySubmitUs()),
  static_cast<unsigned long long>(owner.returnFlushUs()),
  static_cast<unsigned long long>(owner.markerLockUs()),
  static_cast<unsigned long long>(owner.markerSubmitUs()),
  static_cast<unsigned long long>(owner.busyQueryUs()),
  owner.busyQueryCalls(),
  static_cast<unsigned long long>(owner.pollCpuUs()),
  owner.copyLockSamples(),
  static_cast<unsigned long long>(owner.copyLockFirstUs()),
  static_cast<unsigned long long>(owner.copyLockRestUs()),
  static_cast<unsigned long long>(owner.copyLockP50Us()),
  static_cast<unsigned long long>(owner.copyLockP95Us()),
  static_cast<unsigned long long>(owner.copyLockMaxUs()),
  owner.copyLockSlow1ms());
 for(uint32_t i=0;i<owner.copyLockSamples();++i){
  const auto observation=owner.copyLockObservation(i);
  std::fprintf(logFile,
    "LDGF_ASYNC_COLOR_LOCK device=%u generation=%u capture_index=%u frame=%u present_uid=%llu slot=%u other_owners=%u elapsed_ns=%llu gpu_duration_measured=0 sdk_dispatch=0\n",
    s.id,s.generation,i+1u,observation.view,
    static_cast<unsigned long long>(observation.uid),
    observation.slot,observation.otherOwners,
    static_cast<unsigned long long>(observation.durationNs));
 }
}
void dropAsyncPresent(State& s,bool liveDevice,
                      IDirect3DDevice9* current=nullptr) noexcept {
 if(!s.asyncPresent)return;
 auto* owner=s.asyncPresent;
 // BeforeReset is the only guaranteed point to query a live VkDevice.
 // DeviceDestroy may already invalidate the native queue; do NOT poll.
 if(liveDevice&&owner->liveDeviceMatches(current))owner->poll();
 const bool safe=liveDevice&&owner->drained();
 std::fprintf(logFile,
  "LDGF_ASYNC_COLOR_STOP device=%u generation=%u copied=%u retired=%u dropped=%u outstanding=%u quarantine=%u wait_copy=%u wait_return=%u wait_dxvk=%u polls_copy=%u polls_return=%u polls_dxvk=%u marker_retire=%u fast_marker=%u busy_probe_skipped=%u retired_while_dxvk_busy=%u sdk_dispatch=0\n",
  s.id,s.generation,owner->captures(),owner->retired(),
  owner->drops(),owner->outstanding(),unsigned(!safe),
  owner->waitingCopy(),owner->waitingReturn(),owner->waitingDXVK(),
  owner->copyNotReadyPolls(),owner->returnNotReadyPolls(),
  owner->dxvkBusyPolls(),unsigned(owner->markerRetirement()),
  unsigned(owner->fastMarkerRetirement()),owner->skippedDXVKBusyProbes(),
  owner->markerRetiresWhileBusy());
 reportAsyncCpuTiming(s,*owner);
 if(safe)delete owner;
 // Otherwise intentionally detach and quarantine the entire owner,
 // including COM refs and Vulkan memory; never destroy uncertain work.
 s.asyncPresent=nullptr;s.asyncDisabled=true;
}
void captureAsyncPresent(State& s,IDirect3DDevice9* d,uint32_t uid) noexcept {
 if(!asyncPresentPilot||s.asyncDisabled)return;
 const uint32_t physicalOrdinal=s.frames+1u;
 if(observedWarmupPilot){
  const auto admission=s.asyncWarmup.before(uid);
  if(admission==ldgf_fsr_observed_warmup::Before::Observe)
   return; // Only an existing application Present can advance the gate.
  if(admission==ldgf_fsr_observed_warmup::Before::Refused){
   s.asyncDisabled=true;
   std::fprintf(logFile,
     "LDGF_ASYNC_COLOR_REFUSED device=%u generation=%u reason=warmup_before_unpaired sdk_dispatch=0\n",
     s.id,s.generation);
   return;
  }
 }
 const uint32_t observed=s.asyncWarmup.successful();
 if(physicalOrdinal<=observed){
  s.asyncDisabled=true;
  std::fprintf(logFile,
    "LDGF_ASYNC_COLOR_REFUSED device=%u generation=%u reason=warmup_physical_ordinal sdk_dispatch=0\n",
    s.id,s.generation);
  return;
 }
 const uint32_t captureOrdinal=physicalOrdinal-observed;
 try {
  if(!s.asyncPresent)s.asyncPresent=
     new ldgf_fsr_async_present::Capture(markerRetirePilot,fastMarkerPilot);
  const auto result=s.asyncPresent->beforePresent(
      d,s.generation,captureOrdinal,uid);
  if(result==ldgf_fsr_async_present::Outcome::Refused)
   s.asyncDisabled=true;
  if(result!=ldgf_fsr_async_present::Outcome::Disabled) {
   std::fprintf(logFile,
    "LDGF_ASYNC_COLOR device=%u generation=%u frame=%u physical_present=%u present_uid=%u state=%u copied=%u retired=%u dropped=%u outstanding=%u source_preui_verified=0 depth_verified=0 sdk_dispatch=0 reason=%s\n",
    s.id,s.generation,captureOrdinal,physicalOrdinal,uid,unsigned(result),
    s.asyncPresent->captures(),s.asyncPresent->retired(),
    s.asyncPresent->drops(),s.asyncPresent->outstanding(),
    s.asyncPresent->refusal());
  }
 }catch(...){
  s.asyncDisabled=true;
  std::fprintf(logFile,
   "LDGF_ASYNC_COLOR_REFUSED device=%u generation=%u reason=host_exception sdk_dispatch=0\n",
   s.id,s.generation);
 }
}
void pollAsyncPresent(State& s) noexcept {
 if(!s.asyncPresent)return;
 s.asyncPresent->poll();
 if(s.asyncPresent->failed()){
  s.asyncDisabled=true;
  if(s.asyncPresent->drained()){
   std::fprintf(logFile,
    "LDGF_ASYNC_COLOR_ABORT device=%u generation=%u copied=%u retired=%u dropped=%u outstanding=0 sdk_dispatch=0\n",
    s.id,s.generation,s.asyncPresent->captures(),
    s.asyncPresent->retired(),s.asyncPresent->drops());
   // The failed pilot has no outstanding native owners. This callback
   // still has a valid device, so release now rather than at Destroy.
   delete s.asyncPresent;s.asyncPresent=nullptr;
  }
  return;
 }
 if(!s.asyncSummaryLogged&&s.asyncPresent->exhausted()&&
    s.asyncPresent->drained()){
  s.asyncSummaryLogged=true;
  std::fprintf(logFile,
   "LDGF_ASYNC_COLOR_SUMMARY device=%u generation=%u captured=%u dropped=%u retired=%u outstanding=0 marker_retire=%u fast_marker=%u busy_probe_skipped=%u retired_while_dxvk_busy=%u source_qualified=0 sdk_dispatch=0\n",
   s.id,s.generation,s.asyncPresent->captures(),
   s.asyncPresent->drops(),s.asyncPresent->retired(),
   unsigned(s.asyncPresent->markerRetirement()),
   unsigned(s.asyncPresent->fastMarkerRetirement()),
   s.asyncPresent->skippedDXVKBusyProbes(),
   s.asyncPresent->markerRetiresWhileBusy());
  reportAsyncCpuTiming(s,*s.asyncPresent);
  // This callback still owns a live VkDevice. All native copies and
  // returns have retired: promptly destroy private GPU allocations
  // instead of leaking them at a later DeviceDestroy callback.
  delete s.asyncPresent;
  s.asyncPresent=nullptr;
  s.asyncDisabled=true;
 }
}
#endif
bool requestedSyncDepthPilot() noexcept {
 wchar_t value[3]{};
 const DWORD n=GetEnvironmentVariableW(L"LDGF_HOST_SYNC_DEPTH_PILOT",value,3);
 return n==1u && value[0]==L'1' && value[1]==L'\0';
}
void retireGpu(State& s){delete s.gpu;s.gpu=nullptr;s.gpuHistory={};}
void clearHistory(State& s){s.trackCamera={};s.oldTrackCamera={};retireGpu(s);s.currentPose.clear();s.previousPose.clear();}
State* find(uint32_t id,bool create=false){
 if(!id)return nullptr;
 for(auto& s:states)if(s.id==id)return &s;
 if(create)for(auto& s:states)if(!s.id){s=State{};s.id=id;return &s;}
 return nullptr;
}
#if defined(LDGF_HOST_FSR_SOURCE_RECEIPT)
// Only a bounded, read-only descriptor/QI probe. No colors, depth pixels,
// Vulkan commands, game hooks, generated frames or image leases are exported.
bool trialImage(IDirect3DSurface9* surface, uint32_t width, uint32_t height,
                bool depth, VkImage& image, VkImageLayout& layout,
                VkImageCreateInfo& info) {
 if(!surface)return false;
 ldgf_depth::Ref<ID3D9VkInteropTexture> tex;
 if(FAILED(surface->QueryInterface(__uuidof(ID3D9VkInteropTexture),
    reinterpret_cast<void**>(tex.put())))||!tex.p)return false;
 info={VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
 if(FAILED(tex->GetVulkanImageInfo(&image,&layout,&info))||!image)
  return false;
 return info.imageType==VK_IMAGE_TYPE_2D &&
        info.extent.width==width && info.extent.height==height &&
        info.extent.depth==1 && info.mipLevels==1 &&
        info.arrayLayers==1 && info.samples==VK_SAMPLE_COUNT_1_BIT &&
        layout!=VK_IMAGE_LAYOUT_UNDEFINED &&
        (info.usage&VK_IMAGE_USAGE_TRANSFER_SRC_BIT)!=0 &&
        (depth ? (info.format==VK_FORMAT_D24_UNORM_S8_UINT ||
                  info.format==VK_FORMAT_D32_SFLOAT_S8_UINT ||
                  info.format==VK_FORMAT_D32_SFLOAT)
               : info.format!=VK_FORMAT_UNDEFINED);
}
#if defined(LDGF_HOST_FSR_PHASE_SURFACE)
// Only D3D9 RT/DS getters and DXVK interop metadata are queried. Neither
// image is transferred, transitioned, leased, locked or submitted to GPU.
// Any image handles are opaque ephemeral IDs: no log contains raw handles.
struct BoundReadDiagnostic {
 ldgf_live_binding::ReadReason reason=ldgf_live_binding::ReadReason::NullDevice;
 HRESULT viewportHr=D3DERR_INVALIDCALL,rtHr=D3DERR_INVALIDCALL;
 HRESULT depthHr=D3DERR_INVALIDCALL;
 HRESULT colorDescHr=D3DERR_INVALIDCALL,depthDescHr=D3DERR_INVALIDCALL;
 D3DVIEWPORT9 vp{};
 D3DSURFACE_DESC colorDesc{},depthDesc{};
 ldgf_f7_meta::ImageDescription colorMeta{},depthMeta{};
};
ldgf_phase_surface::Pair readBoundPhasePair(
    IDirect3DDevice9* device,BoundReadDiagnostic* debug=nullptr) {
 ldgf_phase_surface::Pair result{};
 BoundReadDiagnostic local{};
 auto& d=debug?*debug:local;
 d=BoundReadDiagnostic{};
 if(!device)return result;
 d.viewportHr=device->GetViewport(&d.vp);
 if(FAILED(d.viewportHr)){
  d.reason=ldgf_live_binding::ReadReason::ViewportApi;return result;
 }
 const auto& vp=d.vp;
 if(!ldgf_live_binding::viewportBounds(vp.X,vp.Y,vp.Width,vp.Height)){
  d.reason=ldgf_live_binding::ReadReason::ViewportBounds;return result;
 }
 if(!ldgf_live_binding::depthRange(vp.MinZ,vp.MaxZ)){
  d.reason=ldgf_live_binding::ReadReason::ViewportDepthRange;return result;
 }
 ldgf_depth::Ref<IDirect3DSurface9> color,depth;
 d.rtHr=device->GetRenderTarget(0,color.put());
 if(FAILED(d.rtHr)||!color.p){
  d.reason=ldgf_live_binding::ReadReason::RenderTargetApi;return result;
 }
 d.depthHr=device->GetDepthStencilSurface(depth.put());
 if(FAILED(d.depthHr)||!depth.p){
  d.reason=ldgf_live_binding::ReadReason::DepthStencilApi;return result;
 }
 // D3D9 descriptions are read independently of Vulkan qualification.
 d.colorDescHr=color.p->GetDesc(&d.colorDesc);
 d.depthDescHr=depth.p->GetDesc(&d.depthDesc);
 VkImage colorHandle{},depthHandle{};
 VkImageLayout colorLayout=VK_IMAGE_LAYOUT_UNDEFINED;
 VkImageLayout depthLayout=VK_IMAGE_LAYOUT_UNDEFINED;
 VkImageCreateInfo colorInfo{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
 VkImageCreateInfo depthInfo{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
 const bool colorOk=trialImage(color.p,vp.Width,vp.Height,false,
                               colorHandle,colorLayout,colorInfo);
 const bool depthOk=trialImage(depth.p,vp.Width,vp.Height,true,
                               depthHandle,depthLayout,depthInfo);
 auto describe=[](ldgf_f7_meta::ImageDescription& dst,
                  const VkImageCreateInfo& ci,VkImageLayout layout,
                  bool qualified,HRESULT descHr,const D3DSURFACE_DESC& dd){
   dst.nativeQualified=qualified;dst.surfaceDescOk=SUCCEEDED(descHr);
   dst.vkFormat=uint32_t(ci.format);dst.vkLayout=uint32_t(layout);
   dst.vkUsage=uint32_t(ci.usage);dst.vkSamples=uint32_t(ci.samples);
   dst.vkFlags=uint32_t(ci.flags);dst.vkTiling=uint32_t(ci.tiling);
   dst.vkWidth=ci.extent.width;dst.vkHeight=ci.extent.height;
   dst.vkDepth=ci.extent.depth;dst.vkMipLevels=ci.mipLevels;
   dst.vkLayers=ci.arrayLayers;
   if(dst.surfaceDescOk){
    dst.d3dFormat=uint32_t(dd.Format);dst.d3dWidth=dd.Width;
    dst.d3dHeight=dd.Height;dst.d3dMsaa=uint32_t(dd.MultiSampleType);
    dst.d3dQuality=dd.MultiSampleQuality;
   }
 };
 describe(d.colorMeta,colorInfo,colorLayout,colorOk,d.colorDescHr,d.colorDesc);
 describe(d.depthMeta,depthInfo,depthLayout,depthOk,d.depthDescHr,d.depthDesc);
 d.reason=colorOk?(depthOk?ldgf_live_binding::ReadReason::Complete:
                      ldgf_live_binding::ReadReason::DepthInterop):
                 (depthOk?ldgf_live_binding::ReadReason::ColorInterop:
                          ldgf_live_binding::ReadReason::BothInterop);
 auto encode=[](VkImage handle)->uint64_t {
  uint64_t opaque=0;
  static_assert(sizeof(handle)<=sizeof(opaque),"VkImage identity size");
  std::memcpy(&opaque,&handle,sizeof(handle));
  return opaque;
 };
 result.color={colorOk?encode(colorHandle):0,
    unsigned(colorInfo.format),unsigned(colorLayout),
    colorInfo.extent.width,colorInfo.extent.height,colorOk};
 result.depth={depthOk?encode(depthHandle):0,
    unsigned(depthInfo.format),unsigned(depthLayout),
    depthInfo.extent.width,depthInfo.extent.height,depthOk};
 return result;
}
void liveBoundReadLog(const State& s,const char* stage,uint32_t view,
                      uint32_t uid,const BoundReadDiagnostic& d) {
 if(!logFile)return;
 std::fprintf(logFile,
  "LDGF_LIVE_BINDING_READ schema=2 device=%u generation=%u stage=%s view=%u uid=%u reason=%u viewport_hr=%08x rt_hr=%08x depth_hr=%08x viewport=%u,%u,%u,%u z=%.6g,%.6g world_verified=0 prehud_verified=0 depth_pixels_verified=0 gpu_lease=0 sdk_dispatch=0\n",
  s.id,s.generation,stage,view,uid,unsigned(d.reason),
  unsigned(d.viewportHr),unsigned(d.rtHr),unsigned(d.depthHr),
  d.vp.X,d.vp.Y,d.vp.Width,d.vp.Height,
  double(d.vp.MinZ),double(d.vp.MaxZ));
}

// No GPU work and no raw native image/pointer identifiers leave this callback.
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
// Three bounded, separate F7 GPU copies, each using its own completed fence.
// Between captures the prior private owner is destroyed only after a
// confirmed fence AND DXVK source return. No overlap or GPU buffering.
// A confirmed PRIMARY Present is mandatory before scene-only GPU
// conversion. The F7 snapshot was fenced earlier, but not yet a paired
// frame. This function never touches the Present color image.
void finishF7SceneAfterPresent(State& s,IDirect3DDevice9* d,
                               uint32_t presentUid) noexcept {
 if(!f7SceneGpuConvertPilot)return;
 const uint32_t seq=s.f7CopyAttempts;
 if(s.f7CopyDisabled||!seq||seq>3u||!s.f7PrivateSnapshot||
    !s.f7PendingGpuSerial||s.f7PrivateSnapshot->gpuPending()){
  s.f7CopyDisabled=true;s.f7Adjacent.stop();
  std::fprintf(logFile,
   "LDGF_F7_SCENE_REFUSED schema=2 device=%u generation=%u present_uid=%u seq=%u reason=missing_paired_current no_retry=1 sdk_dispatch=0\n",
   s.id,s.generation,presentUid,seq);
  retireF7SceneResources(s,true);
  return;
 }
 try{
  if(seq>1u){
   ldgf_depth::require(s.f7PreviousGpuSnapshot&&
     !s.f7PreviousGpuSnapshot->gpuPending()&&!s.f7SceneConverter&&
     s.f7PreviousGpuSerial+1u==s.f7PendingGpuSerial,
     "F7 converter previous private owner or serial absent");
   s.f7SceneConverter=new ldgf_fsr_convert::Converter;
   const auto converted=s.f7SceneConverter->runSceneOnly(
     d,s.f7PreviousGpuSnapshot->resources(),
     s.f7PrivateSnapshot->resources(),s.f7PreviousGpuClip.data(),
     s.f7PendingGpuClip.data(),s.f7PreviousSparse.words.data());
   ldgf_depth::require(converted.shaderCompleted&&converted.historyUsed&&
                       !s.f7SceneConverter->gpuPending(),
                       "F7 scene converter fence incomplete");
   ldgf_depth::require(converted.sampleReadback&&converted.sampleCount==1600&&
    converted.depthAgree==converted.depthMid&&converted.depthDisagree==0&&
    converted.motionInvalid==0,"F7 output pixel sample not validated");
   ldgf_depth::require(s.f7SceneConverter->detachCompletedSceneSources(),
    "F7 GPU output still owns source image views");
   const auto retained=s.f7SceneConverter->outputs();
   ldgf_depth::require(s.f7PinnedOutputCount<2u&&retained.fenceComplete&&
    retained.historyUsed&&retained.previousDepth&&retained.currentDepth&&
    retained.motion&&retained.sceneColorsConverted&&
     retained.previousColor&&retained.currentColor&&
     retained.sceneColorFormat==VK_FORMAT_R8G8B8A8_UNORM&&
     retained.sceneColorLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
     retained.width==converted.width&&
    retained.height==converted.height&&
    retained.convertedDepthLayout==VK_IMAGE_LAYOUT_GENERAL&&
    retained.motionLayout==VK_IMAGE_LAYOUT_GENERAL,
    "F7 output pin ownership/format invalid");
   ++s.f7SceneConversions;
   std::fprintf(logFile,
    "LDGF_F7_SCENE_OUTPUT_SAMPLE schema=1 device=%u generation=%u present_uid=%u seq=%u count=%u mid_depth=%u depth_agree=%u depth_disagree=%u motion_nonzero=%u motion_invalid=%u motion_max_px=%.5g bytes=19200 readback=%u source_d24_patches=25 dynamic_motion_verified=0 world_verified=0 sdk_dispatch=0\n",
    s.id,s.generation,presentUid,seq,converted.sampleCount,
    converted.depthMid,converted.depthAgree,converted.depthDisagree,
    converted.motionNonzero,converted.motionInvalid,
    double(converted.maxMotionPx),unsigned(converted.sampleReadback));
   std::fprintf(logFile,
    "LDGF_F7_SCENE_GPU_CONVERT schema=2 device=%u generation=%u present_uid=%u seq=%u prior_serial=%llu serial=%llu extent=%u,%u private_depth_r32f=1 private_motion_rg32f=1 gpu_fenced=1 depth_pixel_sampled=1 motion_pixel_sampled=1 dynamic_motion=0 scene_only=1 hud_verified=0 sdk_dispatch=0\n",
    s.id,s.generation,presentUid,seq,
    static_cast<unsigned long long>(s.f7PreviousGpuSerial),
    static_cast<unsigned long long>(s.f7PendingGpuSerial),
    converted.width,converted.height);
   const auto outputSlot=s.f7PinnedOutputCount++;
   s.f7PinnedOutput[outputSlot]=s.f7SceneConverter;
   s.f7SceneConverter=nullptr;
   std::fprintf(logFile,
    "LDGF_F7_OUTPUT_PIN schema=1 device=%u generation=%u present_uid=%u seq=%u slot=%u owners=%u source_views_detached=1 depth_r32f=1 motion_rg32f=1 gpu_fence=1 consumer_attached=0 sdk_lease=0 sdk_dispatch=0\n",
    s.id,s.generation,presentUid,seq,outputSlot,s.f7PinnedOutputCount);
   std::fprintf(logFile,
    "LDGF_F7_SCENE_COLOR_PIN schema=1 device=%u generation=%u present_uid=%u seq=%u owners=%u hdr16f_source=1 private_rgba8_pair=1 clamped_not_tonemapped=1 gpu_fenced=1 source_retired_later=1 hud_verified=0 sdk_dispatch=0\n",
    s.id,s.generation,presentUid,seq,s.f7PinnedOutputCount);
   delete s.f7PreviousGpuSnapshot;s.f7PreviousGpuSnapshot=nullptr;
  }
  s.f7PreviousGpuSnapshot=s.f7PrivateSnapshot;
  s.f7PrivateSnapshot=nullptr;
  s.f7PreviousGpuClip=s.f7PendingGpuClip;
  s.f7PreviousGpuSerial=s.f7PendingGpuSerial;
  s.f7PendingGpuSerial=0;
  if(seq==3u){
   const bool complete=s.f7SceneConversions==2u&&
    s.f7PinnedOutputCount==2u&&s.f7PinnedOutput[0]&&
    s.f7PinnedOutput[1]&&
    s.f7PinnedOutput[0]->sceneSourcesDetached()&&
    s.f7PinnedOutput[1]->sceneSourcesDetached()&&
    !s.f7CopyQuarantined;
   ldgf_depth::require(complete,"F7 GPU output slots not owned");
   // The completed converter outputs no longer hold any source views.
   delete s.f7PreviousGpuSnapshot;s.f7PreviousGpuSnapshot=nullptr;
   s.f7OutputTailRemaining=2u;s.f7CopyDisabled=true;
   std::fprintf(logFile,
    "LDGF_F7_SCENE_COMPLETE schema=2 device=%u generation=%u primary_present_uid=%u paired=3 conversions=%u private_owners=0 gpu_fences_ok=1 gpu_pixels_sampled=1 sdk_dispatch=0\n",
    s.id,s.generation,presentUid,s.f7SceneConversions);
   std::fprintf(logFile,
    "LDGF_F7_OUTPUT_WINDOW_READY schema=1 device=%u generation=%u seq=3 pinned_outputs=%u future_primary_presents=%u sources_retired=1 consumers=0 sdk_lease=0 sdk_dispatch=0\n",
    s.id,s.generation,s.f7PinnedOutputCount,s.f7OutputTailRemaining);
  }
 }catch(const std::exception& err){
  s.f7CopyDisabled=true;s.f7Adjacent.stop();
  std::fprintf(logFile,
   "LDGF_F7_SCENE_REFUSED schema=2 device=%u generation=%u present_uid=%u seq=%u reason=%s no_retry=1 sdk_dispatch=0\n",
   s.id,s.generation,presentUid,seq,err.what());
  retireF7SceneResources(s,true);
 }catch(...){
  s.f7CopyDisabled=true;s.f7Adjacent.stop();
  std::fprintf(logFile,
   "LDGF_F7_SCENE_REFUSED schema=2 device=%u generation=%u present_uid=%u seq=%u reason=unknown no_retry=1 sdk_dispatch=0\n",
   s.id,s.generation,presentUid,seq);
  retireF7SceneResources(s,true);
 }
}
void tryF7TemporalGpuCopy(State& s,IDirect3DDevice9* device,uint32_t uid,
                          const ldgf_bridge::F7StageWitness& witness,
                          const ldgf_phase_surface::Pair& pair,
                          const BoundReadDiagnostic& diagnostic) noexcept {
 const uint32_t maximum=f7DepthTemporalPilot?3u:1u;
 if(!f7GpuSnapshotPilot||s.f7CopyAttempts>=maximum||
    s.f7CopyQuarantined||s.f7CopyDisabled)return;
 // Only compare ordered callbacks from the same producer epoch. The x86
 // producer already spaces observations by at least 45 valid main scenes.
 if(f7AdjacentMotionPilot){
  if(s.f7CopyAttempts>0&&
     (s.f7LastEpoch!=witness.epoch||
      s.f7LastSourceThread!=witness.thread||
      s.f7LastSourceWidth!=witness.width||
      s.f7LastSourceHeight!=witness.height)){
   s.f7CopyDisabled=true;s.f7Adjacent.stop();
   std::fprintf(logFile,
    "LDGF_F7_ADJACENT_REFUSED schema=1 device=%u generation=%u uid=%u reason=source_epoch_thread_extent_changed no_gpu_copy=1 sdk_dispatch=0\n",
    s.id,s.generation,uid);
   return;
  }
  const auto decision=s.f7Adjacent.inspect(
   s.generation,uid,witness.serial,s.frames);
  if(decision!=ldgf_f7_adjacent::Reason::First&&
     decision!=ldgf_f7_adjacent::Reason::Adjacent){
   // Fail closed; a continuous input pair cannot use skipped Present IDs.
   s.f7CopyDisabled=true;s.f7Adjacent.stop();
   std::fprintf(logFile,
    "LDGF_F7_ADJACENT_REFUSED schema=1 device=%u generation=%u uid=%u reason=%u attempted=%u sdk_dispatch=0\n",
    s.id,s.generation,uid,unsigned(decision),s.f7CopyAttempts);
   return;
  }
 }else if(s.f7LastEpoch&&
    (s.f7LastEpoch!=witness.epoch||
     witness.serial<=s.f7LastSerial||
     witness.serial-s.f7LastSerial<45u))return;
 ++s.f7CopyAttempts; // Mark before first native/D3D9 operation.
 s.f7LastEpoch=witness.epoch;
 s.f7LastSerial=witness.serial;
 s.f7LastSourceThread=witness.thread;
 s.f7LastSourceWidth=witness.width;
 s.f7LastSourceHeight=witness.height;
 const uint32_t sequence=s.f7CopyAttempts;
 // Independent F7 producer's type 9 must precede THIS type 8 on the same
 // producer serial/thread/extent, not an earlier Studio camera observation.
 const auto& native=s.f7PendingEngineCamera;
 const bool wireMatch=s.f7PendingEngine&&
   s.f7PendingEngineUid<uid&&uid-s.f7PendingEngineUid<=4u&&
   native.epoch==witness.epoch&&native.serial==witness.serial&&
   native.thread==witness.thread&&native.width==witness.width&&
   native.height==witness.height;
 const bool nativeReady=wireMatch&&
   native.status==ldgf_bridge::F7EngineCameraReady;
 if(f7AdjacentMotionPilot&&!nativeReady){
  // This trial cannot certify a motion pair without two same-stage cameras.
  s.f7CopyDisabled=true;s.f7Adjacent.stop();
  std::fprintf(logFile,
   "LDGF_F7_ADJACENT_REFUSED schema=1 device=%u generation=%u uid=%u reason=missing_exact_stage_camera no_gpu_copy=1 sdk_dispatch=0\n",
   s.id,s.generation,uid);
  return;
 }
 ldgf_f7_camera::Observation nativeObs{};
 if(nativeReady){
  nativeObs.viewRead=nativeObs.projectionRead=true;
  std::memcpy(nativeObs.view.data(),native.worldToView,sizeof(native.worldToView));
  std::memcpy(nativeObs.projection.data(),native.worldToScreen,sizeof(native.worldToScreen));
 }
 const auto nativeQuality=ldgf_f7_camera::evaluate(nativeObs);
 const bool nonidentity=nativeReady&&nativeQuality.viewFinite&&
   nativeQuality.projectionFinite&&
   !nativeQuality.viewIdentity&&!nativeQuality.projectionIdentity;
 ldgf_f7_camera::Delta nativeDelta{};
 if(nativeReady&&s.f7HasPreviousEngine)
  nativeDelta=ldgf_f7_camera::compare(s.f7PreviousEngine,nativeObs);
 if(f7CameraAuditPilot){
  std::fprintf(logFile,
   "LDGF_F7_ENGINE_CAMERA_SAMPLE schema=1 device=%u generation=%u uid=%u seq=%u wire_matched=%u wire_uid_gap=%u engine_status=%u candidate_ready=%u finite=%u nonidentity=%u view_hash=%08x world_to_screen_hash=%08x exact_stage_serial=%llu real_shader_camera_verified=0 gpu_lease=0 sdk_dispatch=0\n",
   s.id,s.generation,uid,sequence,unsigned(wireMatch),
   wireMatch?uid-s.f7PendingEngineUid:0u,
   wireMatch?native.status:0u,unsigned(nativeReady),
   unsigned(nativeQuality.viewFinite&&nativeQuality.projectionFinite),
   unsigned(nonidentity),nativeQuality.viewDigest,
   nativeQuality.projectionDigest,
   static_cast<unsigned long long>(witness.serial));
  if(nativeReady&&s.f7HasPreviousEngine)
   std::fprintf(logFile,
    "LDGF_F7_ENGINE_CAMERA_DELTA schema=1 uid=%u seq=%u comparable=%u engine_view_changed=%u engine_screen_changed=%u engine_view_delta=%.7g engine_screen_delta=%.7g geometry_certified=0 sdk_dispatch=0\n",
    uid,sequence,unsigned(nativeDelta.comparable),
    unsigned(nativeDelta.viewChanged),unsigned(nativeDelta.projectionChanged),
    double(nativeDelta.viewMaxAbsolute),
    double(nativeDelta.projectionMaxAbsolute));
 }
 // Consume even failed camera metadata. It can NEVER be used on a later
 // F7 message, even if that message has a different producer serial.
 s.f7PendingEngine=false;
 // D3D9 fixed-function state is merely a CANDIDATE for the shader camera.
 // It is sampled on exactly the same Host command boundary as the F7 copy.
 ldgf_f7_camera::Observation camera{};
 ldgf_f7_camera::Quality camQuality{};
 ldgf_f7_camera::Delta camDelta{};
 if(f7CameraAuditPilot){
  D3DMATRIX view{},projection{};
  const HRESULT hv=device->GetTransform(D3DTS_VIEW,&view);
  const HRESULT hp=device->GetTransform(D3DTS_PROJECTION,&projection);
  camera.viewRead=SUCCEEDED(hv);
  camera.projectionRead=SUCCEEDED(hp);
  static_assert(sizeof(D3DMATRIX)==sizeof(ldgf_f7_camera::Matrix),
                "D3D9 matrices must be exactly 16 floats");
  if(camera.viewRead)std::memcpy(camera.view.data(),&view,sizeof(view));
  if(camera.projectionRead)
   std::memcpy(camera.projection.data(),&projection,sizeof(projection));
  camQuality=ldgf_f7_camera::evaluate(camera);
  if(s.f7HasPreviousCamera)
   camDelta=ldgf_f7_camera::compare(s.f7PreviousCamera,camera);
  std::fprintf(logFile,
   "LDGF_F7_CAMERA_SAMPLE schema=1 device=%u generation=%u uid=%u seq=%u source_serial=%llu view_hr=%08x projection_hr=%08x view_finite=%u projection_finite=%u view_identity=%u projection_identity=%u view_affine_candidate=%u perspective_candidate=%u fixed_function_candidate=%u view_digest=%08x projection_digest=%08x shader_camera_verified=0 gpu_copy_submitted=0 sdk_dispatch=0\n",
   s.id,s.generation,uid,sequence,
   static_cast<unsigned long long>(witness.serial),
   static_cast<uint32_t>(hv),static_cast<uint32_t>(hp),
   unsigned(camQuality.viewFinite),unsigned(camQuality.projectionFinite),
   unsigned(camQuality.viewIdentity),unsigned(camQuality.projectionIdentity),
   unsigned(camQuality.viewAffineCandidate),
   unsigned(camQuality.projectionPerspectiveCandidate),
   unsigned(camQuality.fixedFunctionCandidate),
   camQuality.viewDigest,camQuality.projectionDigest);
  if(s.f7HasPreviousCamera)std::fprintf(logFile,
   "LDGF_F7_CAMERA_DELTA schema=1 device=%u generation=%u uid=%u seq=%u comparable=%u view_changed=%u projection_changed=%u view_max_abs=%.7g projection_max_abs=%.7g fixed_function_only=1 shader_camera_verified=0 sdk_dispatch=0\n",
   s.id,s.generation,uid,sequence,unsigned(camDelta.comparable),
   unsigned(camDelta.viewChanged),unsigned(camDelta.projectionChanged),
   double(camDelta.viewMaxAbsolute),double(camDelta.projectionMaxAbsolute));
 }
 // No private image may be allocated while an earlier owner is pending.
 if(s.f7PrivateSnapshot){
  retireF7PrivateSnapshot(s,true);
  if(s.f7PrivateSnapshot){
   s.f7CopyDisabled=true;
   std::fprintf(logFile,
    "LDGF_F7_TEMPORAL_REFUSED device=%u generation=%u uid=%u seq=%u reason=prior_owner_in_flight sdk_dispatch=0\n",
    s.id,s.generation,uid,sequence);
   return;
  }
 }
 const auto review=ldgf_f7_meta::inspect(diagnostic.colorMeta,
                                           diagnostic.depthMeta);
 const bool eligible=pair.full()&&review.metadataCandidate&&
   diagnostic.vp.X==0&&diagnostic.vp.Y==0&&
   diagnostic.vp.Width==witness.width&&
   diagnostic.vp.Height==witness.height&&
   diagnostic.colorMeta.vkFormat==uint32_t(VK_FORMAT_R16G16B16A16_SFLOAT)&&
   diagnostic.depthMeta.vkFormat==uint32_t(VK_FORMAT_D24_UNORM_S8_UINT)&&
   witness.width<=2560&&witness.height<=1440;
 if(!eligible){
  s.f7CopyDisabled=true;
  std::fprintf(logFile,
   "LDGF_F7_GPU_COPY_REFUSED schema=2 device=%u generation=%u uid=%u seq=%u preflight=%08x eligible=0 no_retry=1 sdk_dispatch=0\n",
   s.id,s.generation,uid,sequence,review.refusal);
  return;
 }
 try {
  ldgf_depth::Ref<IDirect3DSurface9> color,depth;
  ldgf_depth::require(SUCCEEDED(device->GetRenderTarget(0,color.put()))&&color.p,
                      "F7 color surface changed");
  ldgf_depth::require(SUCCEEDED(device->GetDepthStencilSurface(depth.put()))&&depth.p,
                      "F7 depth surface changed");
  auto* owner=new ldgf_fsr_snapshot::Snapshot;
  s.f7PrivateSnapshot=owner;
  const auto copy=owner->once(device,color.p,depth.p,witness.width,witness.height,
                              false,true);
  ldgf_depth::require(copy.privateGpuComplete&&!owner->gpuPending(),
                      "F7 GPU copy fence/source return incomplete");
  ++s.f7CopySuccess;
  std::fprintf(logFile,
   "LDGF_F7_GPU_COPY schema=2 device=%u generation=%u uid=%u seq=%u max=%u captured=1 private_gpu_fenced=1 source_returned=1 extent=%u,%u color_format=%u depth_format=%u elapsed_ms=%.3f world_pixels_verified=0 sdk_dispatch=0\n",
   s.id,s.generation,uid,sequence,maximum,copy.width,copy.height,
   copy.colorFormat,copy.depthFormat,copy.elapsedMs);
  try {
   ldgf_f7_sparse::Words depthWords{};
   const auto stats=owner->readTinyDepthPixels(&depthWords);
   std::fprintf(logFile,
    "LDGF_F7_DEPTH_PIXELS schema=2 device=%u generation=%u uid=%u seq=%u source_serial=%llu count=%u tiles=25 tile_size=8 min24=%u max24=%u zero=%u full=%u mid=%u varied_tiles=%u quant_buckets=%u nonflat=%u nontrivial=%u readback_bytes=6400 gpu_fenced=1 source_returned=1 world_geometry_verified=0 temporal_verified=0 sdk_dispatch=0\n",
    s.id,s.generation,uid,sequence,
    static_cast<unsigned long long>(witness.serial),
    stats.count,stats.min,stats.max,stats.zero,stats.full,
    stats.intermediate,stats.variedTiles,stats.buckets,
    unsigned(stats.nonFlat),unsigned(stats.nontrivial));
   for(uint32_t row=0;row<ldgf_f7_pixels::Grid;++row){
    const uint32_t t=row*ldgf_f7_pixels::Grid;
    std::fprintf(logFile,
     "LDGF_F7_TILE_GRID schema=1 uid=%u seq=%u row=%u means24=%u,%u,%u,%u,%u mid_count=%u,%u,%u,%u,%u world_verified=0\n",
     uid,sequence,row,
     stats.tileMean24[t],stats.tileMean24[t+1],
     stats.tileMean24[t+2],stats.tileMean24[t+3],
     stats.tileMean24[t+4],
     unsigned(stats.tileMid[t]),unsigned(stats.tileMid[t+1]),
     unsigned(stats.tileMid[t+2]),unsigned(stats.tileMid[t+3]),
     unsigned(stats.tileMid[t+4]));
   }
   if(s.f7HasPrevious){
    const auto delta=ldgf_f7_pixels::compare(s.f7Previous,stats);
    std::fprintf(logFile,
     "LDGF_F7_TEMPORAL_DELTA schema=1 device=%u generation=%u uid=%u seq=%u source_serial=%llu comparable=%u changed_mean_tiles=%u changed_coverage_tiles=%u increased_mean_tiles=%u decreased_mean_tiles=%u max_mean_delta24=%u temporal_geometry_verified=0 motion_vectors=0 sdk_dispatch=0\n",
     s.id,s.generation,uid,sequence,
     static_cast<unsigned long long>(witness.serial),
     unsigned(delta.comparable),delta.changedMeanTiles,
     delta.changedCoverageTiles,delta.greaterMeanTiles,
     delta.lesserMeanTiles,delta.maxMeanDelta24);
   }
   if(f7CameraAuditPilot&&s.f7HasPrevious&&s.f7HasPreviousCamera){
    const auto depthDelta=ldgf_f7_pixels::compare(s.f7Previous,stats);
    std::fprintf(logFile,
     "LDGF_F7_CAMERA_DEPTH_CORRELATION schema=1 device=%u generation=%u uid=%u seq=%u fixed_function_candidate=%u comparable_camera=%u view_changed=%u projection_changed=%u depth_mean_changed_tiles=%u depth_coverage_changed_tiles=%u stationary_depth=%u potential_stale_if_view_changed=%u world_geometry_verified=0 shader_camera_verified=0 motion_vectors=0 sdk_dispatch=0\n",
     s.id,s.generation,uid,sequence,
     unsigned(camQuality.fixedFunctionCandidate&&
              ldgf_f7_camera::evaluate(s.f7PreviousCamera).fixedFunctionCandidate),
     unsigned(camDelta.comparable),unsigned(camDelta.viewChanged),
     unsigned(camDelta.projectionChanged),depthDelta.changedMeanTiles,
     depthDelta.changedCoverageTiles,
     unsigned(depthDelta.changedMeanTiles==0&&depthDelta.changedCoverageTiles==0),
     unsigned(camDelta.comparable&&camDelta.viewChanged&&
              depthDelta.changedMeanTiles==0&&
              depthDelta.changedCoverageTiles==0));
   }
   if(f7CameraAuditPilot&&nativeReady){
    if(s.f7HasPreviousEngine&&s.f7PreviousSparse.valid){
     ldgf_f7_sparse::Frame now{};
     now.words=depthWords;now.width=witness.width;
     now.height=witness.height;now.valid=true;
     const auto geometry=ldgf_f7_sparse::assess(
         s.f7PreviousSparse,s.f7PreviousWorldClip,now,
         nativeObs.projection);
     std::fprintf(logFile,
      "LDGF_F7_SPARSE_REPROJECT schema=1 device=%u generation=%u uid=%u seq=%u model=row_major_d3d_0_1_y_down invertible=%u comparable=%u nonclear_current=%u projected_inside=%u overlap=%u agree=%u disagree=%u covered_tiles=%u coverage_sufficient=%u mae_depth=%.8g max_depth_error=%.8g overlap_insufficient=%u world_geometry_verified=0 view_projection_verified=0 motion_vectors=0 sdk_dispatch=0\n",
      s.id,s.generation,uid,sequence,unsigned(geometry.invertible),
      unsigned(geometry.comparable),geometry.nonClearCurrent,
      geometry.projectedInside,geometry.overlap,geometry.agree,
      geometry.disagree,geometry.coveredTiles,
      unsigned(geometry.coverageSufficient),
      geometry.meanAbsoluteDepthError,geometry.maxAbsoluteDepthError,
      unsigned(!geometry.coverageSufficient));
     if(f7AdjacentMotionPilot){
      std::fprintf(logFile,
       "LDGF_F7_SPARSE_MOTION schema=1 device=%u generation=%u uid=%u seq=%u present_adjacent_candidate=1 depth_agree_pixels=%u overlap_pixels=%u covered_tiles=%u rigid_candidate=%u mean_dx_px=%.5g mean_dy_px=%.5g max_magnitude_px=%.5g dynamic_object_motion_verified=0 full_frame_motion=0 fsr3_dispatch=0\n",
       s.id,s.generation,uid,sequence,geometry.motionMatches,
       geometry.overlap,geometry.coveredTiles,
       unsigned(geometry.rigidMotionCandidate),
       geometry.meanMotionXPixels,geometry.meanMotionYPixels,
       geometry.maxMotionPixels);
     }
    }
    if(s.f7HasPreviousEngine){
     const auto dd=ldgf_f7_pixels::compare(s.f7Previous,stats);
     std::fprintf(logFile,
      "LDGF_F7_ENGINE_DEPTH_CORRELATION schema=1 uid=%u seq=%u camera_comparable=%u engine_view_changed=%u engine_screen_changed=%u depth_mean_changed_tiles=%u depth_coverage_changed_tiles=%u candidate_camera_only=1 world_geometry_verified=0 motion_vectors=0 sdk_dispatch=0\n",
      uid,sequence,unsigned(nativeDelta.comparable),
      unsigned(nativeDelta.viewChanged),
      unsigned(nativeDelta.projectionChanged),
      dd.changedMeanTiles,dd.changedCoverageTiles);
    }
    s.f7PreviousEngine=nativeObs;s.f7HasPreviousEngine=true;
    s.f7PreviousSparse.words=depthWords;
    s.f7PreviousSparse.width=witness.width;
    s.f7PreviousSparse.height=witness.height;
    s.f7PreviousSparse.valid=true;
    s.f7PreviousWorldClip=nativeObs.projection;
   }else{
    s.f7HasPreviousEngine=false;
    s.f7PreviousSparse.valid=false;
   }
   s.f7Previous=stats;
   s.f7HasPrevious=true;
   if(f7CameraAuditPilot){
    s.f7PreviousCamera=camera;
    s.f7HasPreviousCamera=true;
   }
  }catch(const std::exception& err){
   s.f7CopyDisabled=true;
   std::fprintf(logFile,
    "LDGF_F7_DEPTH_PIXELS_REFUSED schema=2 device=%u generation=%u uid=%u seq=%u reason=%s gpu_copy_submitted=1 no_retry=1 sdk_dispatch=0\n",
    s.id,s.generation,uid,sequence,err.what());
  }
  if(f7SceneGpuConvertPilot&&!s.f7CopyDisabled){
   // Hold current image until THIS exact F7 stage is accepted at primary
   // AfterPresent. Never issue compute on an unpaired or failed Present.
   if(!nativeReady||!nonidentity||!s.f7PrivateSnapshot||
      s.f7PrivateSnapshot->gpuPending()){
    s.f7CopyDisabled=true;s.f7Adjacent.stop();
    std::fprintf(logFile,
     "LDGF_F7_SCENE_REFUSED schema=2 device=%u generation=%u uid=%u seq=%u reason=invalid_current_scene no_retry=1 sdk_dispatch=0\n",
     s.id,s.generation,uid,sequence);
    retireF7SceneResources(s,true);
   }else{
    s.f7PendingGpuClip=nativeObs.projection;
    s.f7PendingGpuSerial=witness.serial;
    std::fprintf(logFile,
     "LDGF_F7_SCENE_HOLD schema=2 device=%u generation=%u uid=%u seq=%u gpu_owners=%u fence=1 source_returned=1 awaiting_primary_present=1 sdk_dispatch=0\n",
     s.id,s.generation,uid,sequence,
     s.f7PreviousGpuSnapshot?2u:1u);
   }
  }else if(!f7SceneGpuConvertPilot){
   retireF7PrivateSnapshot(s,true);
  }else{
   retireF7SceneResources(s,true);
  }
  // A retained scene snapshot is the EXPECTED ownership state until the
  // exact stage's primary Present is confirmed. The legacy temporal path
  // retired this snapshot immediately and must not disable scene-only mode.
  const bool expectedSceneHold=f7SceneGpuConvertPilot&&
    !s.f7CopyDisabled&&s.f7PrivateSnapshot&&
    !s.f7PrivateSnapshot->gpuPending()&&
    s.f7PendingGpuSerial==witness.serial;
  if(s.f7CopyQuarantined||(s.f7PrivateSnapshot&&!expectedSceneHold))
   s.f7CopyDisabled=true;
  // Register the Present receipt EVEN WHILE the GPU owner is retained;
  // otherwise AfterPresent never calls finishF7SceneAfterPresent(), leaving
  // the pilot permanently stuck after the first successful copy.
  if(f7AdjacentMotionPilot&&!s.f7CopyDisabled&&
     (expectedSceneHold||!s.f7PrivateSnapshot)&&s.f7HasPreviousEngine){
   s.f7Adjacent.captured(s.generation,uid,witness.serial);
   if(expectedSceneHold)std::fprintf(logFile,
    "LDGF_F7_SCENE_AWAIT_PRESENT schema=1 device=%u generation=%u stage_uid=%u seq=%u source_serial=%llu private_owner_retained=1 receipt_registered=1 sdk_dispatch=0\n",
    s.id,s.generation,uid,sequence,
    static_cast<unsigned long long>(witness.serial));
  }
 }catch(const std::exception& e){
  const bool unsafe=s.f7PrivateSnapshot&&s.f7PrivateSnapshot->gpuPending();
  if(unsafe)s.f7CopyQuarantined=true;
  else{delete s.f7PrivateSnapshot;s.f7PrivateSnapshot=nullptr;}
  s.f7CopyDisabled=true;
  std::fprintf(logFile,
   "LDGF_F7_GPU_COPY_REFUSED schema=2 device=%u generation=%u uid=%u seq=%u reason=%s quarantine=%u no_retry=1 sdk_dispatch=0\n",
   s.id,s.generation,uid,sequence,e.what(),unsigned(unsafe));
 }catch(...){
  const bool unsafe=s.f7PrivateSnapshot&&s.f7PrivateSnapshot->gpuPending();
  if(unsafe)s.f7CopyQuarantined=true;
  else{delete s.f7PrivateSnapshot;s.f7PrivateSnapshot=nullptr;}
  s.f7CopyDisabled=true;
  std::fprintf(logFile,
   "LDGF_F7_GPU_COPY_REFUSED schema=2 device=%u generation=%u uid=%u seq=%u reason=unknown quarantine=%u no_retry=1 sdk_dispatch=0\n",
   s.id,s.generation,uid,sequence,unsigned(unsafe));
 }
 std::fflush(logFile);
}
#endif
void f7MetadataLog(const State& s,const char* stage,uint32_t uid,
                   const BoundReadDiagnostic& d){
 const auto emit=[&](const char* aspect,
                     const ldgf_f7_meta::ImageDescription& m,
                     HRESULT descHr){
  std::fprintf(logFile,
   "LDGF_F7_IMAGE_META schema=2 device=%u generation=%u stage=%s uid=%u aspect=%s reason=%u d3d_hr=%08x d3d_format=%u d3d_extent=%u,%u d3d_msaa=%u d3d_quality=%u vk_qualified=%u vk_format=%u vk_extent=%u,%u,%u vk_samples=%u vk_usage=%08x vk_flags=%08x vk_tiling=%u vk_layout=%u vk_mips=%u vk_layers=%u gpu_lease=0 sdk_dispatch=0\n",
   s.id,s.generation,stage,uid,aspect,unsigned(d.reason),
   static_cast<uint32_t>(descHr),
   m.d3dFormat,m.d3dWidth,m.d3dHeight,m.d3dMsaa,m.d3dQuality,
   unsigned(m.nativeQualified),m.vkFormat,m.vkWidth,m.vkHeight,m.vkDepth,
   m.vkSamples,m.vkUsage,m.vkFlags,m.vkTiling,m.vkLayout,
   m.vkMipLevels,m.vkLayers);
 };
 emit("color",d.colorMeta,d.colorDescHr);
 emit("depth",d.depthMeta,d.depthDescHr);
 const auto g=ldgf_f7_meta::inspect(d.colorMeta,d.depthMeta);
 std::fprintf(logFile,
  "LDGF_F7_COPY_PREFLIGHT schema=1 device=%u generation=%u stage=%s uid=%u metadata_candidate=%u refuse_mask=%08x stage_authenticated=0 world_verified=0 prehud_verified=0 depth_pixels_verified=0 gpu_lease=0 gpu_copy_submitted=0 sdk_dispatch=0\n",
  s.id,s.generation,stage,uid,unsigned(g.metadataCandidate),g.refusal);
}
void phaseSurfaceLog(State& s,const char* stage,uint32_t uid,
                     const ldgf_phase_surface::Pair& pair,
                     const ldgf_phase_surface::Comparison& comparison,
                     uint32_t view,uint64_t frame) {
 std::fprintf(logFile,
  "LDGF_WORLD_SURFACE device=%u host_generation=%u stage=%s uid=%u view=%u producer_frame=%llu color=%u depth=%u complete=%u sampled=%u ordered=%u same_color=%u same_depth=%u same_extent=%u same_formats=%u same_layouts=%u world_render_verified=0 prehud_verified=0 depth_pixels_verified=0 gpu_lease=0 sdk_dispatch=0\n",
  s.id,s.generation,stage,uid,view,
  static_cast<unsigned long long>(frame),
  unsigned(pair.color.available),unsigned(pair.depth.available),
  unsigned(pair.full()),unsigned(comparison.sampled),
  unsigned(comparison.ordered),unsigned(comparison.sameColor),
  unsigned(comparison.sameDepth),unsigned(comparison.sameExtent),
  unsigned(comparison.sameFormats),unsigned(comparison.sameLayouts));
}
#endif
void trialGpuReadOnly(State& s, IDirect3DDevice9* device, uint32_t uid,
                      bool cameraPhase, uint32_t view) {
 if(s.trialGpuChecks>=24 || !device || !logFile){
  if(cameraPhase)s.trialSurfaces.clear();
  return;
 }
 ++s.trialGpuChecks;
 ldgf_depth::Ref<IDirect3DSurface9> color,depth;
 D3DVIEWPORT9 vp{};
 bool viewport=SUCCEEDED(device->GetViewport(&vp))&&
     vp.X==0&&vp.Y==0&&vp.Width>=64&&vp.Height>=64&&
     vp.Width<=4096&&vp.Height<=4096&&
     vp.MinZ==0.f&&vp.MaxZ==1.f;
 bool gotColor=SUCCEEDED(device->GetRenderTarget(0,color.put()))&&color.p;
 bool gotDepth=SUCCEEDED(device->GetDepthStencilSurface(depth.put()))&&depth.p;
 VkImage cImage{},dImage{};
 VkImageLayout cLayout=VK_IMAGE_LAYOUT_UNDEFINED,dLayout=VK_IMAGE_LAYOUT_UNDEFINED;
 VkImageCreateInfo cInfo{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
 VkImageCreateInfo dInfo{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
 bool cOk=viewport&&gotColor&&trialImage(color.p,vp.Width,vp.Height,
                                          false,cImage,cLayout,cInfo);
 bool dOk=viewport&&gotDepth&&trialImage(depth.p,vp.Width,vp.Height,
                                          true,dImage,dLayout,dInfo);
 // Borrowed Vulkan handles are compared for this frame only; never
 // transferred to the FSR3 backend and never printed as raw identifiers.
 auto toId=[](VkImage h) -> uint64_t {
  static_assert(sizeof(VkImage)<=sizeof(uint64_t),"opaque VkImage size");
  uint64_t id=0;std::memcpy(&id,&h,sizeof(h));return id;
 };
 auto describe=[&](VkImage image,const VkImageCreateInfo& ci,
                   VkImageLayout layout,bool ok) {
  ldgf_fsr_surface::Image out{};
  out.id=ok?toId(image):0;out.format=unsigned(ci.format);
  out.layout=unsigned(layout);out.width=ci.extent.width;
  out.height=ci.extent.height;out.valid=ok;return out;
 };
 const auto colorIdentity=describe(cImage,cInfo,cLayout,cOk);
 const auto depthIdentity=describe(dImage,dInfo,dLayout,dOk);
 if(cameraPhase){
  s.trialSurfaces.capture({colorIdentity,depthIdentity,s.generation,view,uid});
 }else{
  const auto match=s.trialSurfaces.compare(s.generation,view,uid,
                                          colorIdentity,depthIdentity);
  std::fprintf(logFile,
   "LDGF_FSR_PHASE_MATCH generation=%u view=%u present_uid=%u compared=%u same_color=%u same_depth=%u same_extent=%u same_formats=%u same_layouts=%u source_qualified=0 gpu_leased=0\n",
   s.generation,view,uid,unsigned(match.qualifiedObservation),
   unsigned(match.sameColor),unsigned(match.sameDepth),
   unsigned(match.sameExtent),unsigned(match.sameFormats),
   unsigned(match.sameLayouts));
 }
 // Final Present-bound RT can contain HUD, and currently bound depth can
 // be stale or absent: neither is proof of the authoritative scene phase.
 std::fprintf(logFile,
  "LDGF_FSR_SURFACE uid=%u generation=%u viewport=%u,%u valid_viewport=%u color=%u depth=%u image_pair=%u color_format=%u depth_format=%u color_layout=%u depth_layout=%u source_qualified=0 gpu_owned=0 color_pixels=0 world_depth_certified=0\n",
  uid,s.generation,vp.Width,vp.Height,unsigned(viewport),unsigned(cOk),
  unsigned(dOk),unsigned(cOk&&dOk&&cImage!=dImage),
  unsigned(cInfo.format),unsigned(dInfo.format),
  unsigned(cLayout),unsigned(dLayout));
 std::fflush(logFile);
}
#endif
void report(const char* event,const State& s,uint32_t uid,int32_t result=0){
 if(!logFile)return;
 std::fprintf(logFile,"LDGF_HOST event=%s device=%u generation=%u uid=%u hr=%08x view=%u frames=%u cameras=%u poses=%u rejected=%u orphan=%u camera_since=%u pose_since=%u depth_ok=%u depth=%u,%u,%u\n",
 event,s.id,s.generation,uid,uint32_t(result),s.view,s.frames,s.cameras,s.poses,s.rejected,s.orphan,s.cameraSince,s.poseSince,s.depthOk,s.depthWidth,s.depthHeight,s.depthFormat);
 std::fflush(logFile);
}
#if defined(LDGF_HOST_WIRE_PRESENT)
void reportWireStop(const State& s){
 std::fprintf(logFile,
   "LDGF_HOST_WIRE_STOP schema=1 device=%u host_generation=%u observed=%u logged=%u unpaired=%u truncated=%u native_gpu_executed=0 world_verified=0 prehud_verified=0 depth_pixels_verified=0 sdk_dispatch=0\n",
   s.id,s.generation,s.wireSeen,s.wireLogged,s.wireUnpaired,
   unsigned(s.wireSeen>s.wireLogged));
 std::fflush(logFile);
}
#endif
bool primary(const ldb_host::Event& e){
 if(!(e.flags&ldb_host::SwapChain))return true;
 if(!e.swapchain)return false;
 IDirect3DSwapChain9* chain=nullptr;
 const bool ok=SUCCEEDED(e.device->GetSwapChain(0,&chain))&&chain==e.swapchain;
 if(chain)chain->Release();return ok;
}
void WINAPI onEvent(const ldb_host::Event* e){
 if(!e||e->size!=sizeof(*e)||e->version!=ldb_host::Version||!e->device)return;
 auto* s=find(e->deviceId,e->kind==ldb_host::DeviceCreated);if(!s)return;
 switch(e->kind){
 case ldb_host::DeviceCreated:
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
  // Register the already-loaded Layer before the first Acquire when possible.
  // No ownership transfer until queryExact and exact consumer verification.
  if(f7NativeV2SessionPilot){
   if(c36Enabled.load(std::memory_order_acquire)){
    AcquireSRWLockExclusive(&c36Lock);
    if(!c36Claimed&&!s->ticketObserver.registration&&c36Early.registration){
     s->ticketObserver=c36Early;
     c36Early={}; // Transfer both the registration and the HMODULE reference.
    }
    c36Claimed=true;
    ReleaseSRWLockExclusive(&c36Lock);
   }
   const bool connected=s->ticketObserver.connect();
   std::fprintf(logFile,"LDGF_C27_OBSERVER device=%u generation=%u phase=create connected=%u reason=%s native_submit=0\n",
    s->id,s->generation,unsigned(connected),connected?"registered":s->ticketObserver.reason);
  }
#endif
#if defined(LDGF_HOST_C03_SHADOW_DRAW)
  if(f7ShadowPilot){
   s->f7Shadow=new(std::nothrow) ldgf_c03_host_shadow::Capture;
   if(s->f7Shadow)s->f7Shadow->enableDepthClearPilot(c39Field);
   const bool tracked=s->f7Shadow&&
      ldgf_c03_query::Hooks::get().install(e->device,s->f7Shadow);
   if(tracked)s->f7Shadow->bindQueryTracker(
      &ldgf_c03_query::Hooks::get().tracker());
   const bool drew=tracked&&
      ldgf_c03_host_shadow::Hook::get().install(e->device,s->f7Shadow);
   const bool guarded=drew&&
      ldgf_c03_shadow_mutation::MutatorHooks::get().install(
          e->device,s->f7Shadow);
   const bool installed=tracked&&drew&&guarded;
   if(installed)ldgf_c03_host_shadow::Hook::get().trace.store(c40Field);
   if(!installed){
    if(guarded)
     ldgf_c03_shadow_mutation::MutatorHooks::get().detach(e->device);
    if(drew)ldgf_c03_host_shadow::Hook::get().detach(e->device);
    if(tracked)ldgf_c03_query::Hooks::get().detach(e->device);
   }
   s->f7ShadowDisabled=!installed;
   if(!installed){delete s->f7Shadow;s->f7Shadow=nullptr;}
   std::fprintf(logFile,
     "LDGF_C03_SHADOW_HOOK schema=4 device=%u installed=%u four_real_d3d9_methods=1 six_non_draw_mutators_guarded=%u settexture_original_serialized=%u query_create_issue_tracked=%u active_queries_required_zero=1 original_draw_once=1 shadow_offscreen_only=1 preexisting_query_certified=0 ui_alpha_certified=0 native_present=0\n",
     s->id,unsigned(installed),unsigned(guarded),unsigned(guarded),unsigned(tracked));
  }
#endif
#if defined(LDGF_HOST_FSR_PHASE_SURFACE)
  s->phaseDevice=e->device;
#endif
#if defined(LDGF_HOST_FSR_SOURCE_RECEIPT)
  s->trialSource.reset(s->generation);
  s->trialGpuChecks=0;
  s->trialSurfaces.clear();
#endif
  report("created",*s,e->uid);break;
 case ldb_host::DeviceDestroy:
#if defined(LDGF_HOST_FSR_PHASE_SURFACE)
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
#ifdef LDGF_C42_READER
  if(c49::enabled)s->flow49.report(logFile);
  s->early49=nullptr; // no Vulkan calls or retirement at device loss
  // No device calls at DeviceDestroy. Retain uncertain owners until process exit.
  if(s->c42Reader){
   std::fprintf(logFile,"LDGF_C42_END submitted=%u pending=%u device_destroy=1\n",
      s->c42Reader->submitted,unsigned(s->c42Reader->reader.owner!=nullptr));
   if(!s->c42Reader->reader.device)delete s->c42Reader;
   s->c42Reader=nullptr;
  }
#endif
  if(s->f7NativeV2Provider){
   // DeviceDestroy is already too late to trust the GPU device/fence;
   // only a real BeforeReset with live native objects can unregister.
   const bool resetLive=e->kind==ldb_host::BeforeReset;
   const bool closed=resetLive&&
     s->ticketObserver.closeWithNativeProvider(*s->f7NativeV2Provider);
   std::fprintf(logFile,
     "LDGF_C03_NATIVE_V2_SINGLETON_RESET schema=1 device=%u generation=%u device_live=%u closed=%u pending_gpu_readers=%u outstanding_callbacks=%u quarantine=%u generated_present=0\n",
     s->id,s->generation,unsigned(resetLive),unsigned(closed),
     s->f7NativeV2Provider->pendingNativeGpuReaders(),
     s->f7NativeV2Provider->outstandingLeases(),
     unsigned(!closed));
   if(closed)delete s->f7NativeV2Provider;
   // A refusal preserves BOTH Provider and pinned Layer module through
   // process reclamation; no stale VkDevice call or unsafe auto-cleanup.
   s->f7NativeV2Provider=nullptr;
  }else s->ticketObserver.close();
#if defined(LDGF_HOST_C03_SHADOW_ALPHA_JOIN)
  c03CloseShadowAlpha(*s,e->device,
      e->kind==ldb_host::BeforeReset);
#endif
#if defined(LDGF_HOST_C03_SHADOW_DRAW)
  if(s->f7Shadow){
   ldgf_c03_query::Hooks::get().detach(e->device);
   ldgf_c03_shadow_mutation::MutatorHooks::get().detach(e->device);
   ldgf_c03_host_shadow::Hook::get().detach(e->device);
   c03CloseShadowNative(*s,e->device,false);
   // DeviceDestroy has no trustworthy pending VkFence; preserve any
   // unresolved native owners, do not destroy a live COM device.
   s->f7Shadow->stop(false);
   s->f7Shadow=nullptr; // intentionally process-lifetime quarantine
  }
#endif
  c03AbandonResidual(*s);
  if(s->f7PreHud){
   s->f7PreHud->clear();
   delete s->f7PreHud;s->f7PreHud=nullptr;
  }
  if(s->f7StreamConverter){
   const auto* converter=s->f7StreamConverter;
   std::fprintf(logFile,
    "LDGF_F7_STREAM_CONVERTER_DESTROY schema=1 device=%u generation=%u submitted=%u retired=%u reused=%u output_slots=%u unresolved_gpu_quarantined=1 generated_present=0\n",
    s->id,s->generation,converter->submitted(),converter->retired(),
    converter->reused(),converter->occupied());
   // Never call VkDevice functions after a possibly late DeviceDestroy.
   delete s->f7StreamConverter;s->f7StreamConverter=nullptr;
  }
  if(f7AsyncGpuPilot&&s->f7AsyncGpu){
   const auto c=s->f7AsyncGpu->counters();
   std::fprintf(logFile,
    "LDGF_F7_ASYNC_GPU_STOP schema=1 device=%u generation=%u submitted=%u completed=%u retired=%u dropped=%u refused=%u quarantined=%u pending=%u sdk_dispatch=0 native_present=0\n",
    s->id,s->generation,c.submitted,c.completed,c.retired,c.dropped,
    c.refused,c.quarantined,s->f7AsyncGpu->occupied());
   s->f7AsyncGpu->reset();delete s->f7AsyncGpu;s->f7AsyncGpu=nullptr;
  }
#endif
  if(f7ContinuousWire){
   const auto c=s->f7Continuous.counts();
   std::fprintf(logFile,
    "LDGF_F7_CONTINUOUS_STOP schema=1 device=%u generation=%u offered=%u accepted=%u invalid=%u duplicate=%u interrupted=%u gap_resets=%u backpressure=%u released=%u failed_present=%u live_slots=%u world_verified=0 hud_verified=0 native_present=0 sdk_dispatch=0\n",
    s->id,s->generation,c.offered,c.accepted,c.invalid,c.duplicates,
    c.interrupted,c.gapResets,c.backpressure,c.released,
    c.failedPresent,s->f7Continuous.liveSlots());
   s->f7Continuous.stop();
  }
  if(f7StagePilot)std::fprintf(logFile,
   "LDGF_F7_STAGE_STOP schema=1 device=%u generation=%u offered=%u paired=%u complete=%u invalid=%u gpu_lease=0 sdk_dispatch=0\n",
   s->id,s->generation,s->f7Stage.offered(),s->f7Stage.paired(),
   s->f7Stage.complete(),s->f7Stage.invalid());
  if(liveBindingPilot)std::fprintf(logFile,
   "LDGF_LIVE_BINDING_STOP schema=1 device=%u generation=%u sampled=%u complete=%u changed_depth=%u world_verified=0 prehud_verified=0 gpu_lease=0 sdk_dispatch=0\n",
   s->id,s->generation,s->liveBinding.sampled(),
   s->liveBinding.complete(),s->liveBinding.changedDepth());
  if(phaseSurfacePilot)std::fprintf(logFile,
   "LDGF_WORLD_SURFACE_STOP device=%u host_generation=%u calls=%u samples=%u complete_pairs=%u invalid=%u world_render_verified=0 prehud_verified=0 depth_pixels_verified=0 gpu_lease=0 sdk_dispatch=0\n",
   s->id,s->generation,s->phaseSurfaceCalls,
   s->phaseSurface.samples(),s->phaseSurface.complete(),
   s->phaseSurface.invalid());
  s->phaseSurface.clear();s->phaseDevice=nullptr;
#endif
#if defined(LDGF_HOST_FSR_WORLD_PHASE_AUDIT)
  if(worldPhaseAuditPilot)std::fprintf(logFile,
   "LDGF_WORLD_PHASE_STOP device=%u host_generation=%u cameras=%u packets=%u transport_pairs=%u rejected=%u producer_authenticated=0 world_render_verified=0 native_color=0 native_depth=0 sdk_dispatch=0\n",
   s->id,s->generation,s->phaseAudit.cameras(),
   s->phaseAudit.packets(),s->phaseAudit.completed(),
   s->phaseAudit.rejected());
#endif
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
  if(f7SceneGpuConvertPilot)retireF7SceneResources(*s,false,true);
  else retireF7PrivateSnapshot(*s,false);
  retireTrialSnapshot(*s);
#endif
#if defined(LDGF_HOST_FSR_ASYNC_PRESENT)
  dropAsyncPresent(*s,false);
#endif
  std::fprintf(logFile,"LDGF_GPU_SUMMARY device=%u bursts=%u attempted=%u completed=%u accepted=%u skipped=%u disabled=%u\n",s->id,s->gpuBursts,s->gpuAttempts,s->gpuCompleted,s->gpuAccepted,s->gpuSkipped,unsigned(s->gpuDisabled));
#if defined(LDGF_HOST_WIRE_PRESENT)
  if(wirePresentPilot)reportWireStop(*s);
#endif
  report("destroy",*s,e->uid);clearHistory(*s);*s=State{};break;
 case ldb_host::BeforeReset:
  s->pace43=c43::Pace{};
#if defined(LDGF_HOST_FSR_PHASE_SURFACE)
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
#ifdef LDGF_C42_READER
  if(s->early49){
   if(s->early49->close(e->device))delete s->early49;
   s->early49=nullptr;s->flow49.attempts=8;
  }
  c47Drop(*s,e->device);
  if(auto* field=s->c42Reader){
   const auto live=ldgf_f7_stream_host::native(e->device);
   if(field->same(live)){field->poll(live,logFile);field->reader.close();}
   std::fprintf(logFile,"LDGF_C42_RESET submitted=%u retained=%u\n",field->submitted,unsigned(field->reader.device!=VK_NULL_HANDLE));
   if(!field->reader.device)delete field;
   s->c42Reader=nullptr;s->c42Stopped=true;
  }
#endif
#if defined(LDGF_HOST_C03_SHADOW_ALPHA_JOIN) && defined(LDGF_HOST_C03_SHADOW_DRAW)
  // Keep the original hook chain and Query tracker only before first use.
  // No reinstallation, device handles, active captures or leases cross Reset.
  s->shadowStartup.before(s->id,s->generation,e->uid,
    c38Field&&f7ShadowAlphaJoinPilot&&
    e->device&&e->device==s->phaseDevice&&s->f7Shadow&&
    !s->f7ShadowDisabled&&!s->f7ShadowAlphaDisabled&&
    !s->shadowTouched&&!s->f7Shadow->disabled()&&s->f7Shadow->idle()&&
    !s->f7ShadowAlphaGpu&&!s->f7StreamConverter&&!s->f7StreamDisabled&&
    !s->f7Continuous.counts().offered&&!s->f7Continuous.liveSlots()&&c23::idle(*s));
#endif
  s->c23Startup.before(s->id,s->generation,e->uid,
   f7DisplayResidualPilot&&f7AsyncGpuPilot&&f7ContinuousWire&&
   e->device&&s->phaseDevice==e->device&&!s->f7DisplayGpuDisabled&&
   !s->f7Continuous.counts().offered&&!s->f7Continuous.liveSlots()&&
   !s->c23Copies&&c23::idle(*s));
#endif
  if(f7StagePilot)std::fprintf(logFile,
   "LDGF_F7_STAGE_STOP schema=1 device=%u generation=%u offered=%u paired=%u complete=%u invalid=%u gpu_lease=0 sdk_dispatch=0\n",
   s->id,s->generation,s->f7Stage.offered(),s->f7Stage.paired(),
   s->f7Stage.complete(),s->f7Stage.invalid());
  if(liveBindingPilot)std::fprintf(logFile,
   "LDGF_LIVE_BINDING_STOP schema=1 device=%u generation=%u sampled=%u complete=%u changed_depth=%u world_verified=0 prehud_verified=0 gpu_lease=0 sdk_dispatch=0\n",
   s->id,s->generation,s->liveBinding.sampled(),
   s->liveBinding.complete(),s->liveBinding.changedDepth());
  if(phaseSurfacePilot)std::fprintf(logFile,
   "LDGF_WORLD_SURFACE_STOP device=%u host_generation=%u calls=%u samples=%u complete_pairs=%u invalid=%u world_render_verified=0 prehud_verified=0 depth_pixels_verified=0 gpu_lease=0 sdk_dispatch=0\n",
   s->id,s->generation,s->phaseSurfaceCalls,
   s->phaseSurface.samples(),s->phaseSurface.complete(),
   s->phaseSurface.invalid());
  s->phaseSurface.clear();s->phaseDevice=nullptr;
#endif
#if defined(LDGF_HOST_FSR_WORLD_PHASE_AUDIT)
  if(worldPhaseAuditPilot)std::fprintf(logFile,
   "LDGF_WORLD_PHASE_STOP device=%u host_generation=%u cameras=%u packets=%u transport_pairs=%u rejected=%u producer_authenticated=0 world_render_verified=0 native_color=0 native_depth=0 sdk_dispatch=0\n",
   s->id,s->generation,s->phaseAudit.cameras(),
   s->phaseAudit.packets(),s->phaseAudit.completed(),
   s->phaseAudit.rejected());
#endif
#if defined(LDGF_HOST_FSR_ASYNC_PRESENT)
  s->asyncDisabled=true; // no new capture generation after a Reset
  s->asyncWarmup.abandon();
  dropAsyncPresent(*s,true,e->device);
#endif
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
  if(s->f7NativeV2Provider){
   // DeviceDestroy is already too late to trust the GPU device/fence;
   // only a real BeforeReset with live native objects can unregister.
   const bool resetLive=e->kind==ldb_host::BeforeReset;
   const bool closed=resetLive&&
     s->ticketObserver.closeWithNativeProvider(*s->f7NativeV2Provider);
   std::fprintf(logFile,
     "LDGF_C03_NATIVE_V2_SINGLETON_RESET schema=1 device=%u generation=%u device_live=%u closed=%u pending_gpu_readers=%u outstanding_callbacks=%u quarantine=%u generated_present=0\n",
     s->id,s->generation,unsigned(resetLive),unsigned(closed),
     s->f7NativeV2Provider->pendingNativeGpuReaders(),
     s->f7NativeV2Provider->outstandingLeases(),
     unsigned(!closed));
   if(closed)delete s->f7NativeV2Provider;
   // A refusal preserves BOTH Provider and pinned Layer module through
   // process reclamation; no stale VkDevice call or unsafe auto-cleanup.
   s->f7NativeV2Provider=nullptr;
  }else if(s->ticketObserver.keepForIdleReset(
      c36Enabled.load(std::memory_order_acquire)&&f7NativeV2SessionPilot,
      !s->f7StreamDisabled&&!s->f7StreamConverter&&!s->f7AsyncGpu&&!s->f7PreHud)){
   s->c37Held=s->ticketObserver.registration;
   std::fprintf(logFile,"LDGF_C37_RESET phase=before generation=%u retained=1 submit=0\n",s->generation);
  }else s->ticketObserver.close();
#if defined(LDGF_HOST_C03_SHADOW_ALPHA_JOIN)
  if(s->shadowStartup.uid){
   s->f7ShadowDisabled=s->f7ShadowAlphaDisabled=true;
  }else
#endif
  {
#if defined(LDGF_HOST_C03_SHADOW_ALPHA_JOIN)
  c03CloseShadowAlpha(*s,e->device,
      e->kind==ldb_host::BeforeReset);
#endif
#if defined(LDGF_HOST_C03_SHADOW_DRAW)
  if(s->f7Shadow){
   ldgf_c03_query::Hooks::get().detach(e->device);
   ldgf_c03_shadow_mutation::MutatorHooks::get().detach(e->device);
   ldgf_c03_host_shadow::Hook::get().detach(e->device);
   c03CloseShadowNative(*s,e->device,true);
   s->f7Shadow->stop(true);
   if(s->f7Shadow->idle())delete s->f7Shadow;
   s->f7Shadow=nullptr;
   s->f7ShadowDisabled=true;
  }
#endif
  }
  c03CloseResidual(*s,e->device);
  s->f7ResidualWatermark.reset();
  s->f7ShadowLatestPresentSerial=0;
  s->f7ShadowLatestEpoch=0;
  if(s->f7PreHud){
   s->f7PreHud->clear();
   delete s->f7PreHud;s->f7PreHud=nullptr;
  }
  if(s->f7StreamConverter){
   const auto live=ldgf_f7_stream_host::native(e->device);
   const bool same=s->f7StreamConverter->matchesNative(
       live.device,live.queue);
   const bool closed=s->f7StreamConverter->closeOnLiveDevice(same);
   std::fprintf(logFile,
    "LDGF_F7_STREAM_CONVERTER_RESET schema=1 device=%u generation=%u submitted=%u retired=%u reused=%u native_identical=%u closed=%u still_owned=%u quarantine_pending_gpu=1 generated_present=0\n",
    s->id,s->generation,s->f7StreamConverter->submitted(),
    s->f7StreamConverter->retired(),s->f7StreamConverter->reused(),
    unsigned(same),unsigned(closed),s->f7StreamConverter->occupied());
   delete s->f7StreamConverter;s->f7StreamConverter=nullptr;
   s->f7StreamDisabled=true;f7StreamConvertPilot=false;
  }
  if(f7AsyncGpuPilot&&s->f7AsyncGpu){
   // BeforeReset still has a live native device; free only already
   // fenced idle slots whose Vulkan/queue identity still matches.
   // Submitted, mismatched and unknown owners remain quarantined.
   const uint32_t freed=s->f7AsyncGpu->closeLive(e->device);
   const auto c=s->f7AsyncGpu->counters();
   std::fprintf(logFile,
    "LDGF_F7_ASYNC_GPU_RESET schema=1 device=%u generation=%u submitted=%u completed=%u retired=%u reused=%u live_native_freed=%u pending=%u quarantine_without_native_poll=1 sdk_dispatch=0\n",
    s->id,s->generation,c.submitted,c.completed,c.retired,
    c.reused,freed,s->f7AsyncGpu->occupied());
   s->f7AsyncGpu->reset();delete s->f7AsyncGpu;s->f7AsyncGpu=nullptr;
   f7AsyncGpuPilot=false; // no new GPU submission after Reset
  }
  if(f7SceneGpuConvertPilot)retireF7SceneResources(*s,true,true);
  else retireF7PrivateSnapshot(*s,true); // Active generation.
  if(f7ContinuousWire)s->f7Continuous.stop();
  s->f7HasPrevious=false; // Never compare depth summaries across Reset.
  s->f7HasPreviousCamera=false;
  s->f7HasPreviousEngine=false;
  s->f7PreviousSparse.valid=false;
  s->f7Adjacent.stop(); // Reset cannot reauthorize an old sample pair.
  s->f7PendingEngine=false;
  s->f7PendingEngineUid=0;
  s->f7LastEpoch=0;s->f7LastSerial=0;
  // Quarantine any uncertain source owner instead of ever carrying it into Reset.
  if(s->f7PrivateSnapshot||s->f7PreviousGpuSnapshot||s->f7SceneConverter||
     s->f7OutputConsumer||s->f7SdkProbe||
      s->f7PinnedOutput[0]||s->f7PinnedOutput[1]) {
   s->f7CopyQuarantined=true;
   s->f7PrivateSnapshot=nullptr;s->f7PreviousGpuSnapshot=nullptr;
   s->f7SceneConverter=nullptr;
   s->f7PinnedOutput[0]=s->f7PinnedOutput[1]=nullptr;
   s->f7OutputConsumer=nullptr;s->f7SdkProbe=nullptr;
   s->f7PinnedOutputCount=s->f7OutputTailRemaining=0;
   // Quarantine all uncertain ownership through old device lifetime.
  }
  retireTrialSnapshot(*s,true); // BeforeReset, VkDevice still live
  s->trialPendingValid=false;
  s->trialPair.reset();
  s->trialCadence.reset();
  s->trialStream.reset();
  s->trialNear.reset();
  // The same device cannot safely restart a one-shot pilot after a
  // timed-out queue submit, including across an ordinary D3D9 Reset.
  s->trialSnapshotAttempts=s->trialSnapshotPoisoned?2u:0u;
  s->trialSnapshotLastView=0;
  s->trialContextAttempted=false;
#endif
#if defined(LDGF_HOST_WIRE_PRESENT)
  if(wirePresentPilot)reportWireStop(*s);
  s->wireSeen=s->wireLogged=s->wireUnpaired=0;
#endif
  report("before_reset",*s,e->uid);++s->generation;
#if defined(LDGF_HOST_FSR_PHASE_SURFACE)
  if(f7ContinuousWire){
   const bool rearmed=s->f7Continuous.reset(s->generation);
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
   s->c23Startup.ledger=rearmed;
#if defined(LDGF_HOST_C03_SHADOW_ALPHA_JOIN) && defined(LDGF_HOST_C03_SHADOW_DRAW)
   s->shadowStartup.ledger=rearmed;
#endif
#endif
   std::fprintf(logFile,
    "LDGF_F7_CONTINUOUS_RESET schema=1 device=%u generation=%u rearmed=%u gpu_source_reused=0 native_present=0\n",
    s->id,s->generation,unsigned(rearmed));
  }
#endif
  s->view=0;s->before=false;s->cameraSince=s->poseSince=0;s->observedViews.reset();s->studioDraw.reset();clearHistory(*s);
#if defined(LDGF_HOST_FSR_SOURCE_RECEIPT)
  s->trialSource.reset(s->generation);
  s->trialSurfaces.clear();
#if defined(LDGF_HOST_FSR_WORLD_PHASE_AUDIT)
  s->phaseAudit.reset();
#if defined(LDGF_HOST_FSR_PHASE_SURFACE)
  s->liveBinding.reset();
  s->f7Stage.reset();
  s->phaseSurface.reset();
  s->phaseSurfaceCalls=s->phaseLastView=0;s->phaseLastFrame=0;
  s->phaseDevice=e->device;
#endif
#endif
#endif
  // Keep session-wide attempt and burst caps across Reset; a new generation
  // cannot reuse a previous view/phase/texture.
  s->gpuBase=s->gpuBurstAttempts=s->gpuLastAttemptView=s->gpuPhaseKind=s->gpuPhaseCall=s->gpuPhaseFlags=s->gpuChecks=s->gpuViewAttempts=0;break;
 case ldb_host::AfterReset:
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
#if defined(LDGF_HOST_C03_SHADOW_ALPHA_JOIN) && defined(LDGF_HOST_C03_SHADOW_DRAW)
  if(s->shadowStartup.uid){
   const bool ok=s->shadowStartup.finish(s->id,s->generation,e->uid,e->result==S_OK,
      e->device&&e->device==s->phaseDevice&&s->f7Shadow&&
      !s->shadowTouched&&s->f7Shadow->idle()&&!s->f7Shadow->disabled()&&
      !s->f7ShadowAlphaGpu&&!s->f7StreamConverter&&!s->f7StreamDisabled&&
      !s->f7Continuous.liveSlots()&&!s->f7Continuous.counts().offered&&c23::idle(*s)&&
      ldgf_c03_query::Hooks::get().installed());
   if(ok)s->f7ShadowDisabled=s->f7ShadowAlphaDisabled=false;
   std::fprintf(logFile,"LDGF_C38_SHADOW generation=%u resumed=%u query_safe=%u old_images=0 submit=0\n",
     s->generation,unsigned(ok),unsigned(ok&&s->f7Shadow->querySafe()));
  }
#endif
  if(s->c37Held){
   const bool same=s->ticketObserver.registration==s->c37Held;
   std::fprintf(logFile,"LDGF_C37_RESET phase=after generation=%u success=%u same_registration=%u submit=0\n",
     s->generation,unsigned(e->result==S_OK),unsigned(same));
   s->c37Held=0;
   s->c37Samples=0;
   if(e->result!=S_OK||!same)s->ticketObserver.close();
  }
  // Never restart a stopped converter or a quarantined provider.
  if(f7NativeV2SessionPilot&&e->result==S_OK&&f7AsyncGpuPilot&&f7StreamConvertPilot&&
     !s->f7StreamDisabled&&!s->f7NativeV2Provider&&!s->ticketObserver.registration&&
     !s->ticketObserver.quarantined){
   const bool connected=s->ticketObserver.connect();
   std::fprintf(logFile,"LDGF_C27_OBSERVER device=%u generation=%u phase=reset connected=%u reason=%s native_submit=0\n",
    s->id,s->generation,unsigned(connected),connected?"registered":s->ticketObserver.reason);
  }
#endif
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
#if defined(LDGF_HOST_FSR_PHASE_SURFACE)
  if(f7DisplayResidualPilot){
   const bool armed=s->c23Startup.uid!=0;
   const bool clean=c23::idle(*s)&&!s->f7Continuous.liveSlots()&&
      !s->f7Continuous.counts().offered&&s->f7DisplayGpuDisabled&&
      f7AsyncGpuPilot&&e->device&&s->phaseDevice==e->device;
   const bool reopen=s->c23Startup.finish(s->id,s->generation,e->uid,e->result==S_OK,clean);
   if(reopen)s->f7DisplayGpuDisabled=false;
   std::fprintf(logFile,"LDGF_C23_RESET device=%u generation=%u uid=%u startup=%u clean=%u reopened=%u old_resources_reused=0 generated_present=0\n",
    s->id,s->generation,e->uid,unsigned(armed),unsigned(clean),unsigned(reopen));
   std::fflush(logFile);
  }
#endif
  if(f7AdjacentMotionPilot){
   // The ordinary startup Reset happens before the first F7 image: the
   // old 'stop forever' policy made reason=7 on source_serial=1.
   const bool rearmed=e->result==S_OK&&
      s->f7Adjacent.rearmAfterSuccessfulReset(
       s->f7CopyAttempts,s->f7CopyDisabled||s->f7CopyQuarantined||
       s->f7PrivateSnapshot!=nullptr||
       s->f7PreviousGpuSnapshot!=nullptr||s->f7SceneConverter!=nullptr||
      s->f7OutputConsumer!=nullptr||s->f7SdkProbe!=nullptr||
      s->f7PinnedOutputCount!=0);
   std::fprintf(logFile,
    "LDGF_F7_ADJACENT_RESET schema=1 device=%u generation=%u uid=%u hr=%08x rearmed=%u attempted=%u disabled=%u quarantined=%u sdk_dispatch=0\n",
    s->id,s->generation,e->uid,
    static_cast<unsigned>(e->result),unsigned(rearmed),s->f7CopyAttempts,
    unsigned(s->f7CopyDisabled),unsigned(s->f7CopyQuarantined));
  }
#endif
  report("after_reset",*s,e->uid,e->result);break;
 case ldb_host::BeforePresent:{
  if(!primary(*e))break;
  if(c43::enabled)s->pace43.begin=c43::now();
  if(s->before){++s->orphan;clearHistory(*s);}
  s->before=true;s->lastBefore=e->uid;
#if defined(LDGF_HOST_FSR_PHASE_SURFACE)
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
  if(c36Enabled.load(std::memory_order_acquire)&&s->ticketObserver.registration&&
     !s->ticketObserver.quarantined&&!s->f7StreamDisabled){
   static std::atomic<unsigned> ticks{0};
   const auto n=ticks.fetch_add(1u,std::memory_order_relaxed);
   if(s->c37Samples++<8u||n%256u==0u){
    const auto live=ldgf_f7_stream_host::native(e->device);
    ldgf_asteria_v2::Ticket exact{};
    const bool found=live.device&&s->ticketObserver.queryExact(reinterpret_cast<uintptr_t>(live.device),exact);
    std::fprintf(logFile,"LDGF_C37_BIND generation=%u before=%u exact=%u swap_generation=%llu provider_owned=%u submit=0\n",
     s->generation,e->uid,unsigned(found),static_cast<unsigned long long>(exact.generation),
     unsigned(s->ticketObserver.nativeProviderOwnsRegistration));
    std::fprintf(logFile,"LDGF_C36_TICKET device=%u before=%u exact=%u frame=%llu acquire=%llu reason=%s submit=0\n",
     s->id,e->uid,unsigned(found),static_cast<unsigned long long>(exact.frame),
     static_cast<unsigned long long>(exact.acquireId),found?"matched":live.device?s->ticketObserver.reason:"dxvk_unavailable");
    std::fflush(logFile);
   }
  }
#endif
  const bool f7SourceBefore=f7ContinuousWire&&
    s->phaseDevice==e->device&&
    s->f7Continuous.before(s->generation,e->uid);
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
#if defined(LDGF_HOST_C03_SHADOW_DRAW)
  ldgf_c03_host_shadow::Receipt sealedReplay{};
  if(f7ShadowPilot&&s->f7Shadow&&!s->f7ShadowDisabled){
   // Always close the shadow candidate even when the F7 source
   // window was rejected; otherwise a failed frame remains armed.
   const auto mutation=s->f7Shadow->mutationStatus();
   const bool sealed=s->f7Shadow->beforePresent(
       e->device,s->generation,e->uid,f7SourceBefore,&sealedReplay);
#if defined(LDGF_HOST_C03_SHADOW_ALPHA_JOIN)
   if(c39Field&&f7SourceBefore&&mutation.serial&&mutation.serial!=s->c39LoggedSerial&&
      (mutation.serial<=8u||mutation.serial%128u==0u)){
    s->c39LoggedSerial=mutation.serial;
    if(c40Field&&s->c40Serial==mutation.serial){
     const auto& hook=ldgf_c03_host_shadow::Hook::get();
     const auto end=hook.counts();
     const auto& start=s->c40Begin;
     std::fprintf(logFile,"LDGF_C40_DRAW generation=%u serial=%llu uid=%u target_mask=%u before=%llu window=%llu indexed=%llu nested=%llu mismatch=%llu gate_busy=%llu armed_entry=%llu sealed=%u submit=0\n",
       s->generation,static_cast<unsigned long long>(mutation.serial),e->uid,hook.targetMask(e->device),
       start.total-s->c40End.total,end.total-start.total,end.indexed-start.indexed,
       end.nested-start.nested,end.mismatch-start.mismatch,end.busy-start.busy,end.active-start.active,unsigned(sealed));
    }
    std::fprintf(logFile,"LDGF_C39_SHADOW serial=%llu clear_flags=%u accepted_depth=%u draws=%u refused_at=%u blocked=%u sealed=%u hud_verified=0\n",
      static_cast<unsigned long long>(mutation.serial),mutation.clearFlags,mutation.depthClears,
      mutation.draws,mutation.refusalStage,unsigned(mutation.last),unsigned(sealed));
   }
#endif
#if defined(LDGF_HOST_C03_SHADOW_ALPHA_JOIN)
   if(c40Field)s->c40End=ldgf_c03_host_shadow::Hook::get().counts();
#endif
   if(!sealed&&mutation.blocked&&
      (mutation.serial<=8u||mutation.serial%128u==0u))
    std::fprintf(logFile,
      "LDGF_C03_SHADOW_MUTATION_REFUSED schema=1 device=%u generation=%u serial=%llu mutation_kind=%u original_op_forwarded=1 private_shadow_refused=1 active_query_unknown=1 alpha_certified=0 generated_present=0\n",
      s->id,s->generation,
      static_cast<unsigned long long>(mutation.serial),
      unsigned(mutation.last));
   if(!sealed&&f7SourceBefore&&mutation.serial&&(mutation.serial<=8u||mutation.serial%128u==0u))
    std::fprintf(logFile,
      "LDGF_C03_SHADOW_BEFORE_PRESENT schema=1 uid=%u sealed=0 shadow_frame_incomplete_or_unmatched=1 original_present_unchanged=1\n",
      e->uid);
  }
#endif
  ldgf_c16::observePrimaryBeforePresent(s->id,s->generation);
  if(f7PreHudPilot&&s->f7PreHud){
   const bool finalCopied=f7SourceBefore&&
     s->f7PreHud->captureFinal(e->device,s->generation,e->uid);
   if(finalCopied&&ldgf_c16::wantsFinalViewport(s->id,s->generation)){
    ldgf_c16::finalViewportUid=e->uid;
    ldgf_c16::page->rows[1].viewportKnown=0;
    ldgf_c16::viewport(ldgf_c16::page->rows[1],e->device);
   }
   if((!finalCopied&&!c46::enabled)||e->uid<=8u||e->uid%128u==0u)
    std::fprintf(logFile,
     "LDGF_C03_FINAL_DISPLAY_COPY schema=1 device=%u generation=%u before_present_uid=%u f7_stage_before=%u host_d3d9_stretchrect_submitted=%u source_present_returned=0 scene_ui_separation_certified=0 final_tonemap_verified=0 native_layer_lease=0 sdk_dispatch=0 generated_present=0\n",
     s->id,s->generation,e->uid,unsigned(f7SourceBefore),
     unsigned(finalCopied));
  }
  if(f7AsyncGpuPilot&&s->f7AsyncGpu&&
     !s->f7AsyncGpu->beforePresent(s->generation,e->uid))
   std::fprintf(logFile,
    "LDGF_F7_ASYNC_GPU_REFUSED schema=1 stage=before_present device=%u uid=%u reason=missing_matching_stage sdk_dispatch=0\n",s->id,e->uid);
  // One Layer query for this real source BeforePresent, shared by F7
  // depth/motion and C03 colors; never invent a second acquisition from
  // numeric Host UID or by querying again after original Present.
  const bool f7DepthTicket=(f7TicketPilot||f7ColorTicketPilot)&&
      !s->f7StreamDisabled&&s->f7AsyncGpu;
  const bool c03ColorTicket=f7ColorTicketPilot&&f7SourceBefore&&s->f7PreHud;
  ldgf_c03_prehud::Receipt c03TicketSource{};
  bool c03TicketBound=false;
  if(f7DepthTicket||c03ColorTicket){
   const auto live=ldgf_f7_stream_host::native(e->device);
   ldgf_asteria_v2::Ticket ticket{};
   const bool exact=s->ticketObserver.queryExact(
     reinterpret_cast<uintptr_t>(live.device),ticket);
   if(f7DepthTicket)s->f7AsyncGpu->attachObservedTicket(
     s->generation,e->uid,ticket,s->ticketObserver.reason,exact);
   // Real already-loaded Asteria Layer: one singleton registration
   // shared between the exact-Ticket observer and V2 callback owner.
   // Ownership transfers ONLY after a native Acquire requery. There
   // is NO V2 Submit here: world/HUD/dynamic MV are still uncertified.
   if(f7NativeV2SessionPilot&&exact&&!s->f7NativeV2Provider){
    const auto functions=s->ticketObserver.nativeFunctions();
    if(functions.complete()){
     auto* candidate=new(std::nothrow) ldgf_asteria_v2::Provider(functions);
     if(candidate){
      if(s->ticketObserver.attachNativeProvider(*candidate,ticket))
       s->f7NativeV2Provider=candidate;
      else delete candidate;
     }
    }
   }
   if(f7NativeV2SessionPilot&&
      (exact||e->uid<=8u||e->uid%128u==0u)){
    ldgf_asteria_v2::Ticket requery{};
    const bool same=exact&&s->f7NativeV2Provider&&
      s->f7NativeV2Provider->query(
        ticket.generation,ticket.frame,
        ticket.width,ticket.height,requery)&&
      ldgf_c03_exact_ticket::equalIdentity(ticket,requery);
    if(!c43::bounded44||s->frames<16||s->frames%128==0)std::fprintf(logFile,
     "LDGF_C03_HOST_NATIVE_V2_SINGLETON schema=1 device=%u generation=%u before_uid=%u exact_acquire=%u native_registration_adopted=%u registration=%llu same_acquire_requery=%u source_present_returned=0 real_layer_submit=0 sdk_dispatch=0 generated_present=0\n",
     s->id,s->generation,e->uid,unsigned(exact),
     unsigned(s->f7NativeV2Provider!=nullptr),
     static_cast<unsigned long long>(
       s->f7NativeV2Provider?s->f7NativeV2Provider->registration():0ull),
     unsigned(same));
   }
   // V1 consumer information is device-scoped and may refer to the WRONG
   // native swapchain. Only the optional V2 query, revalidated for THIS
   // exact Acquire before the source Present returns, can inform clone
   // VkImage sharing mode. Even this is NOT execution/memory sync proof.
   // Clone research opts into each native ticket's lookup; color-only
   // diagnostics keep low-frequency sampling to avoid extra Layer locks.
   if((f7ClonePilot&&f7DepthTicket)||
      (f7ColorTicketPilot&&(e->uid<=8u||e->uid%128u==0u))){
    ldgf_c03_consumer_family::Observation consumer{};
    const bool observed=exact&&s->ticketObserver.queryConsumerExact(
       ticket,consumer);
    const auto topology=ldgf_c03_consumer_family::assess(
       consumer,reinterpret_cast<uintptr_t>(live.device),live.family);
    const std::uint32_t physicalQueueFamilies=
      observed?ldgf_f7_stream_host::physicalQueueFamilyCount(live):0u;
    const auto sharing=ldgf_c03_queue_sharing::derive(
       consumer,reinterpret_cast<uintptr_t>(live.device),live.family,
       physicalQueueFamilies);
    const bool attached=f7DepthTicket&&sharing.valid()&&
      s->f7AsyncGpu->attachExactConsumerQueue(
        s->generation,e->uid,ticket,sharing);
    if(e->uid<=8u||e->uid%128u==0u){
     std::fprintf(logFile,
      "LDGF_C03_LAYER_QUEUE_SHARING schema=2 device=%u before_uid=%u ticket_exact=%u consumer_exact_acquire_observed=%u source_scope_attached=%u physical_queue_family_count=%u decision=%u clone_plan_valid=%u clone_concurrent_required=%u family_count=%u producer_family=%u clone_family_1=%u clone_family_2=%u interqueue_memory_sync_proven=0 native_layer_final_gpu_use_fence=0 native_submit=0 generated_present=0\n",
      s->id,e->uid,unsigned(exact),unsigned(observed),unsigned(attached),
      physicalQueueFamilies,unsigned(sharing.decision),
      unsigned(sharing.valid()),unsigned(sharing.concurrent()),
      sharing.count,sharing.producerFamily,
      sharing.count>1?sharing.families[1]:UINT32_MAX,
      sharing.count>2?sharing.families[2]:UINT32_MAX);
     std::fprintf(logFile,
      "LDGF_C03_LAYER_CONSUMER schema=2 device=%u generation=%u before_uid=%u ticket_exact=%u consumer_observed=%u native_device=%llu producer_family=%u graphics_family=%u async_family=%u async_enabled=%u topology_decision=%u same_family_candidate=%u cross_family_clone_required=%u ownership_barrier_verified=0 final_gpu_use_fence_verified=0 same_swapchain_consumer_proven=%u scene_ui_certified=0 submit_attempted=0 generated_present=0\n",
      s->id,s->generation,e->uid,unsigned(exact),unsigned(observed),
      static_cast<unsigned long long>(
        reinterpret_cast<uintptr_t>(live.device)),
      live.family,consumer.graphics,consumer.asyncCompute,
      unsigned((consumer.flags&ldgf_c03_consumer_family::AsyncEnabled)!=0),
      unsigned(topology),
      unsigned(topology==
        ldgf_c03_consumer_family::Decision::SameFamilyCandidate),
      unsigned(sharing.concurrent()),unsigned(observed));
    }
   }
   if(c03ColorTicket){
    c03TicketBound=s->f7PreHud->attachNativeTicket(
       s->generation,e->uid,ticket,exact,&c03TicketSource);
    const bool bound=c03TicketBound;
    const auto& source=c03TicketSource;
    if(bound||e->uid<=8u||e->uid%128u==0u)
     if(!c43::bounded44||s->frames<16||s->frames%128==0)std::fprintf(logFile,
      "LDGF_C03_COLOR_TICKET schema=1 device=%u generation=%u epoch=%u serial=%llu before_uid=%u alpha_uid=%u native_ticket_exact=%u same_source_color=%u native_swapchain=%llu native_generation=%llu native_frame=%llu native_acquire=%llu image_index=%u before_present_unreturned=1 native_submit=0 generated_present=0\n",
      s->id,s->generation,source.epoch,
      static_cast<unsigned long long>(source.serial),
      e->uid,source.candidateUid,unsigned(exact),unsigned(bound),
      static_cast<unsigned long long>(bound?ticket.swapchain:0ull),
      static_cast<unsigned long long>(bound?ticket.generation:0ull),
      static_cast<unsigned long long>(bound?ticket.frame:0ull),
      static_cast<unsigned long long>(bound?ticket.acquireId:0ull),
      bound?ticket.imageIndex:UINT32_MAX);
   }
  }
  // C03 evidence-only: a pre-Present GPU fence can complete even when
  // the AfterPresent-only capture state machine never observed it.
  // Never call SDK Submit or grant an early consumer lease from here.
  if(f7AsyncGpuPilot&&s->f7AsyncGpu){
   const auto probe=s->f7AsyncGpu->probeBeforePresent(
       e->device,s->generation,e->uid,f7GpuOrderedPilot);
   if(f7ColorTicketPilot&&c03TicketBound&&
      probe.status!=ldgf_f7_async_gpu::EarlyStatus::NoWaiting){
    const ldgf_c03_deferred::WindowIdentity f7Identity{
      probe.generation,probe.epoch,probe.presentUid,probe.serial,
      probe.nativeCurrentFrame,probe.nativeCurrentAcquire,
      probe.nativeSwapchain,probe.ticketPairCandidate};
    const auto& t=c03TicketSource.nativeTicket;
    const ldgf_c03_deferred::WindowIdentity colorIdentity{
      c03TicketSource.generation,c03TicketSource.epoch,
      c03TicketSource.beforePresentUid,c03TicketSource.serial,
      t.frame,t.acquireId,t.swapchain,
      c03TicketSource.nativeTicketExactlyRequeried};
    const bool joined=ldgf_c03_deferred::sameWindow(
       f7Identity,colorIdentity);
    if((joined&&!c49::enabled)||probe.serial<=8u||probe.serial%128u==0u)
     std::fprintf(logFile,
      "LDGF_C03_F7_COLOR_LAYER_JOIN schema=1 device=%u generation=%u epoch=%u serial=%llu before_uid=%u f7_ticket_pair=%u color_ticket_exact=1 same_layer_acquire=%u previous_native_frame=%llu current_native_frame=%llu current_acquire=%llu swapchain=%llu source_present_returned=0 gpu_color_ready=0 world_hud_certified=0 native_submission_authorized=0 sdk_dispatch=0 generated_present=0\n",
       s->id,probe.generation,probe.epoch,
       static_cast<unsigned long long>(probe.serial),e->uid,
       unsigned(probe.ticketPairCandidate),unsigned(joined),
       static_cast<unsigned long long>(probe.nativePreviousFrame),
       static_cast<unsigned long long>(probe.nativeCurrentFrame),
       static_cast<unsigned long long>(probe.nativeCurrentAcquire),
       static_cast<unsigned long long>(probe.nativeSwapchain));
   }
   if(c49::enabled){
    auto& f=s->flow49;
    f.previous=probe.status==ldgf_f7_async_gpu::EarlyStatus::Queued?1u:
      probe.status==ldgf_f7_async_gpu::EarlyStatus::Fenced?2u:0u;
   }
   if(probe.status!=ldgf_f7_async_gpu::EarlyStatus::NoWaiting&&
      (!c49::enabled||probe.serial<=8u||probe.serial%128u==0u||!s->flow49.previous))
    std::fprintf(logFile,
     "LDGF_C03_EARLY_FENCE schema=1 device=%u generation=%u epoch=%u stage_uid=%u present_uid=%u serial=%llu slot=%u probe_status=%u copy_and_return_fenced=%u adjacent_previous_serial=%llu adjacent_pair_candidate=%u gpu_ordered_pair_candidate=%u ticket_reason=%u ticket_pair_candidate=%u native_old_frame=%llu native_frame=%llu native_acquire=%llu native_swapchain=%llu source_present_returned=0 native_window=unobserved scene_verified=0 ui_verified=0 layer_submission_authorized=0 sdk_dispatch=0 generated_present=0\n",
     s->id,probe.generation,probe.epoch,probe.stageUid,probe.presentUid,
     static_cast<unsigned long long>(probe.serial),probe.slot,
     unsigned(probe.status),
     unsigned(probe.status==ldgf_f7_async_gpu::EarlyStatus::Fenced),
     static_cast<unsigned long long>(probe.previousSerial),
     unsigned(probe.adjacentPairCandidate),
     unsigned(probe.gpuOrderedPairCandidate),unsigned(probe.ticketReason),
     unsigned(probe.ticketPairCandidate),
     static_cast<unsigned long long>(probe.nativePreviousFrame),
     static_cast<unsigned long long>(probe.nativeCurrentFrame),
     static_cast<unsigned long long>(probe.nativeCurrentAcquire),
     static_cast<unsigned long long>(probe.nativeSwapchain));
   // C03 private-only early conversion. All three prerequisites are
   // independently tested in this SAME owning BeforePresent callback:
   // two fenced private source images, exact Layer ticket pair and
   // still-unreturned current source. The GPU output remains private.
   if(f7EarlyConvertPilot&&!s->f7StreamDisabled&&
      ((probe.status==ldgf_f7_async_gpu::EarlyStatus::Fenced&&
        probe.adjacentPairCandidate)||
       (f7GpuOrderedPilot&&
        probe.status==ldgf_f7_async_gpu::EarlyStatus::Queued&&
        probe.gpuOrderedPairCandidate))&&
      probe.ticketPairCandidate){
    ldgf_f7_async_gpu::Pair early{};
    if(s->f7AsyncGpu->pairBeforePresent(probe,e->device,early)){
     if(!s->f7StreamConverter)
      s->f7StreamConverter=
        new(std::nothrow) ldgf_f7_stream_convert::Converter;
     const bool pinned=s->f7StreamConverter&&
         s->f7AsyncGpu->retainEarlyPair(early);
     bool submitted=false;
     uint32_t outputSlot=UINT32_MAX;
     auto result=ldgf_f7_stream_convert::Result::Invalid;
     if(pinned){
      result=ldgf_f7_stream_host::submit(
        *s->f7StreamConverter,e->device,early,outputSlot);
      if(result==ldgf_f7_stream_convert::Result::Invalid&&
         s->f7StreamConverter->resetHistoryIfDrained(
           ldgf_f7_stream_host::source(early)))
       result=ldgf_f7_stream_host::submit(
         *s->f7StreamConverter,e->device,early,outputSlot);
      submitted=result==ldgf_f7_stream_convert::Result::Submitted&&
          outputSlot<ldgf_f7_stream_convert::Slots&&
          !s->f7StreamPending[outputSlot].active;
      if(submitted){
       auto& entry=s->f7StreamPending[outputSlot];
       entry.active=true;entry.copying=false;
       entry.cloneQueuedBeforePresent=false;
       entry.outputSlot=outputSlot;entry.sources=early;
       entry.wantClone43=s->pace43.allow()||(c50::enabled&&s->flow49.attempts<8&&
          c50::sample(early.current.serial)&&!s->pace43.measuring());if(c43::enabled)s->pace43.source();
       entry.native=ldgf_f7_stream_host::source(early);
       s->f7StreamLastSubmittedSerial=early.current.serial;
       // The actual Host BEFORE source Present: the converter's real
       // VkQueueSubmit was just issued. The second real clone submission
       // is GPU-ordered on the SAME DXVK VkQueue, without a CPU fence wait.
       // Only an authenticated exact V2 consumer FAMILY/Acquire plan
       // authorizes the PRIVATE copy. Nothing here calls Layer Submit.
       const bool fencedEarly=c38Field&&!early.currentGpuOrderedQueued&&
           entry.native.currentCopyFenced&&entry.native.currentReturnFenced;
       if(entry.wantClone43&&f7EarlyQueuedClonePilot&&(early.currentGpuOrderedQueued||fencedEarly)){
        const bool sampleEarly=++s->earlyChecks<=12u||s->earlyChecks%128u==0;
        const auto& current=early.current;
        const auto& plan=current.exactConsumerQueuePlan;
        const auto& ticket=current.observedTicket;
        const auto live=ldgf_f7_stream_host::native(e->device);
        const bool exact=current.exactTicketRequeried&&
          current.exactConsumerQueueObserved&&
          current.generation==s->generation&&
          current.sourceEpoch==entry.native.epoch&&
          current.serial==entry.native.newSerial&&
          ticket.acquireId&&ticket.registration&&ticket.swapchain&&
          ticket.device==reinterpret_cast<uintptr_t>(live.device)&&
          plan.valid()&&plan.device==ticket.device&&
          plan.producerFamily==live.family&&
          live.match(entry.native)&&entry.native.valid()&&
          entry.native.currentPrePresentQualified&&
          (entry.native.currentGpuOrderedQueued||fencedEarly)&&!entry.native.currentPresented;
        bool queued=false;
        ldgf_c03_consumer_family::Observation beforeRoles{};
        const bool canClone=exact&&(!f7NativeV2SessionPilot||
           (s->ticketObserver.queryConsumerExact(ticket,beforeRoles)&&
            ldgf_c03_queue_sharing::stableRoles(plan,beforeRoles,beforeRoles)));
        if(canClone)
         queued=s->f7StreamConverter->startCloneQueued(
          outputSlot,entry.native,plan,
          &ldgf_f7_stream_host::queueLock,
          &ldgf_f7_stream_host::queueUnlock,live.dxvk.p);
        if(sampleEarly)
         std::fprintf(logFile,"LDGF_C38_WINDOW serial=%llu uid=%u fenced=%u exact=%u stable_roles=%u queued=%u concurrent=%u reader_proven=0 submit=0\n",
           static_cast<unsigned long long>(current.serial),e->uid,unsigned(fencedEarly),
           unsigned(exact),unsigned(canClone),unsigned(queued),unsigned(plan.concurrent()));
        if(queued){
         entry.copying=true;entry.cloneQueuedBeforePresent=true;if(c43::enabled)++s->pace43.created;
         VkImage depth{},motion{};
         VkSemaphore graphics{},interpolation{};
         if(!s->f7StreamConverter->queuedCloneHandles(
               outputSlot,entry.native,depth,motion,graphics,interpolation)||
            !depth||!motion||depth==motion||
            !graphics||!interpolation||graphics==interpolation)
          s->f7StreamDisabled=true;
         // Native V2 PRE-SUBMIT gate in the actual Host BeforePresent.
         // All GPU handles and exact Layer Acquire are independently
         // observed. Missing game-world, tone-map, HUD and dynamic
         // motion/camera evidence MUST remain FALSE. NO native Submit.
         if(!s->f7StreamDisabled&&f7NativeV2SessionPilot&&
            s->f7NativeV2Provider){
          ldgf_asteria_v2::Ticket fresh{};
          ldgf_c03_consumer_family::Observation afterRoles{};
          const bool same=s->f7NativeV2Provider->query(
               ticket.generation,ticket.frame,ticket.width,
               ticket.height,fresh)&&
            ldgf_c03_exact_ticket::equalIdentity(fresh,ticket)&&
            s->ticketObserver.queryConsumerExact(fresh,afterRoles)&&
            ldgf_c03_queue_sharing::stableRoles(plan,beforeRoles,afterRoles);
          ldgf_c03_layer_ready_window::Input w{};
          w.generation=current.generation;w.epoch=current.sourceEpoch;
          w.serial=current.serial;w.sourceStageUid=current.stageUid;
          w.beforePresentUid=e->uid;
          w.observedLayerGeneration=ticket.generation<=UINT32_MAX?
             static_cast<uint32_t>(ticket.generation):0u;
          w.currentBeforePresentActive=s->before&&s->lastBefore==e->uid;
          w.originalPresentReturned=current.presentConfirmed;
          w.exactLayerV2Observed=current.exactTicketRequeried&&
             current.exactConsumerQueueObserved&&same;
          w.actualPrivateCopyQueued=queued;
          w.captured=ticket;w.live=fresh;w.sharing=plan;
          w.graphicsReadySemaphore=
            ldgf_c03_native_ready::nativeHandle(graphics);
          w.interpolationReadySemaphore=
            ldgf_c03_native_ready::nativeHandle(interpolation);
          auto& proof=w.proof;
          proof.producerGpuQueuedOnExactQueue=queued;
          proof.producerReadySignalsSubmitted=queued;
          proof.nativeReadyWaitsSupported=
            s->ticketObserver.module&&
            GetProcAddress(s->ticketObserver.module,
                           "AsteriaArmFrameInputReadyV1");
          proof.graphicsReadySemaphore=w.graphicsReadySemaphore;
          proof.interpolationReadySemaphore=w.interpolationReadySemaphore;
          proof.queueOwnershipResolved=plan.valid();
          proof.nativeAcquireAuthenticated=same;
          proof.explicitUserOptIn=f7NativeV2SessionPilot;
          ldgf_asteria_v2::Submission resources{};
          const bool bound=ldgf_c03_native_ready::bindQueuedResources(
             *s->f7StreamConverter,outputSlot,entry.native,w,resources);
          const auto cameraResult=bound?c27_camera::derive(
             c27_camera::sample(early.previous),c27_camera::sample(current),
             true,resources):c27_camera::Result::Missing;
          c27_join::Shadow replay{};
#if defined(LDGF_HOST_C03_SHADOW_DRAW)
          replay=c27_join::replay(sealedReplay);
#endif
          const auto& color=c03TicketSource;
          const c27_join::Key depthKey{current.generation,current.sourceEpoch,
              current.stageUid,0,early.expectedCurrentPresentUid,current.width,current.height,0,current.serial};
          const c27_join::Key colorKey{color.generation,color.epoch,color.stageUid,
              color.candidateUid,color.beforePresentUid,color.width,color.height,color.format,color.serial};
          const bool eventWindow=bound&&same&&c03TicketBound&&s->f7PreHud&&
              w.currentBeforePresentActive&&!w.originalPresentReturned&&
              early.expectedCurrentPresentUid==e->uid&&c27_join::matches(depthKey,colorKey);
          const auto joinedInputs=bound&&c03TicketBound&&color.d3d9CopyIssued&&
            color.finalDisplayColorCopied&&color.nativeTicketExactlyRequeried?
            c27_join::assess(depthKey,colorKey,replay,ticket,color.nativeTicket,fresh,
              w.currentBeforePresentActive&&!w.originalPresentReturned&&
              !color.originalPresentSucceeded&&early.expectedCurrentPresentUid==e->uid,
              cameraResult==c27_camera::Result::Candidate):c27_join::Status::Missing;
          auto metadata=c27_metadata::Result::Missing;
          const auto inspectColors=[&](IDirect3DSurface9* pre,IDirect3DSurface9* composite)noexcept{
           if(!sampleEarly&&current.serial>8u&&current.serial%128u!=0u)return;
           auto inspect=[&](IDirect3DSurface9* black,IDirect3DSurface9* white)noexcept{
            metadata=ldgf_fsr_snapshot::Snapshot::inspectColors(e->device,pre,composite,
                      black,white,current.width,current.height);
           };
#if defined(LDGF_HOST_C03_SHADOW_DRAW)
           if((joinedInputs==c27_join::Status::Aligned||joinedInputs==c27_join::Status::NoCamera)&&
              s->f7Shadow&&s->f7Shadow->inspectSealed(e->device,sealedReplay,inspect))return;
#endif
           inspect(nullptr,nullptr);
          };
          const auto schedule49=[&](IDirect3DSurface9* a,IDirect3DSurface9* b)noexcept{
#ifdef LDGF_C42_READER
           if(!c49::enabled||!eventWindow||!exact||!same||!bound||
              (s->early49&&(s->early49->stopped||s->early49->pending))||
              !s->flow49.reserve(current.serial))return;
           const auto begin49=c43::now();
           if(!s->early49)s->early49=new(std::nothrow)c49::Early;
           auto* x=s->early49;
           if(!x){s->flow49.attempts=8;return;}
           x->gen=current.generation;x->epoch=current.sourceEpoch;x->serial=current.serial;
           x->uid=e->uid;x->acquire=ticket.acquireId;
           ldgf_f7_stream_convert::Push camera50{};
           x->camera=ldgf_f7_stream_host::cameraPush(early,camera50);
           std::memcpy(x->rows50,camera50.rows,sizeof(x->rows50));
           x->stage50=color.stageUid;x->candidate50=color.candidateUid;x->post50=0;
           auto* mid=c50::enabled?s->f7PreHud->middle50(color.slot,e->uid,x->post50):nullptr;
           const bool submitted49=x->start(live,e->device,a,b,depth,motion,current.width,current.height,outputSlot,
             s->ticketObserver.module,fresh,plan,afterRoles.asyncCompute,mid);
           ldgf_asteria_v2::Ticket check49{};
           ldgf_c03_consumer_family::Observation roles49{};
           x->accepted=submitted49&&s->before&&s->lastBefore==e->uid&&
              s->f7NativeV2Provider->query(ticket.generation,ticket.frame,ticket.width,ticket.height,check49)&&
              ldgf_c03_exact_ticket::equalIdentity(check49,ticket)&&
              s->ticketObserver.queryConsumerExact(check49,roles49)&&
              ldgf_c03_queue_sharing::stableRoles(plan,beforeRoles,roles49);
           std::fprintf(logFile,"LDGF_C49_QUEUE generation=%u epoch=%u serial=%llu uid=%u acquire=%llu queued=%u same_after=%u attempt=%u cpu_us=%lld borrowed=0 submit=0\n",
              x->gen,x->epoch,x->serial,x->uid,x->acquire,unsigned(submitted49),unsigned(x->accepted),
              s->flow49.attempts,static_cast<long long>(c43::now()-begin49));
#else
           (void)a;(void)b;
#endif
          };
          const auto copyEvent=eventWindow?s->f7PreHud->observeBeforeEvent(
              color.slot,colorKey,fresh,eventWindow,inspectColors,schedule49):c27_event::State::Unobserved;
          // SourceProof{world,tonemap,preHud,ui,motion,camera,lease}
          // defaults FALSE because no source provenance was certified.
          const auto gate=
             ldgf_c03_layer_ready_window::assessBeforeSubmit(w);
          if(c48::enabled&&(current.serial<=192||(c50::enabled&&c50::sample(current.serial))))std::fprintf(logFile,
           "LDGF_C48_WINDOW generation=%u epoch=%u serial=%llu uid=%u acquire=%llu open=%u exact=%u bound=%u event_scope=%u event=%u camera=%u gate=%u submit=0\n",
           current.generation,current.sourceEpoch,static_cast<unsigned long long>(current.serial),e->uid,
           static_cast<unsigned long long>(ticket.acquireId),unsigned(w.currentBeforePresentActive&&!w.originalPresentReturned),
           unsigned(same),unsigned(bound),unsigned(eventWindow),unsigned(copyEvent),unsigned(cameraResult),unsigned(gate));
          if(c45Field&&sampleEarly)std::fprintf(logFile,
           "LDGF_C45_ADMISSION serial=%llu gate=%u same_acquire=%u sync=%u queues=%u world=%u tonemap=%u prehud=%u ui=%u motion=%u depth=%u camera=%u lease=%u submit=0\n",
           static_cast<unsigned long long>(current.serial),unsigned(gate),unsigned(proof.nativeAcquireAuthenticated),
           unsigned(proof.gpuReadyForNativeSubmit()),unsigned(proof.queueOwnershipResolved),unsigned(proof.trueWorldPhase),
           unsigned(proof.gameCorrectToneMap),unsigned(proof.verifiedPreHudBoundary),unsigned(proof.uiOverlayFromSameFrame),
           unsigned(proof.dynamicMotionCertified),unsigned(proof.sceneDepthMatchesFrame),unsigned(proof.nativeCameraCalibrated),unsigned(proof.realLeaseLifetime));
          const bool unsafe=
             gate==ldgf_c03_layer_ready_window::Decision::CandidateOnly;
          if(unsafe)s->f7StreamDisabled=true; // regression guard
          if(sampleEarly||current.serial<=8u||current.serial%128u==0u||unsafe||copyEvent==c27_event::State::QueryError)
           std::fprintf(logFile,
            "LDGF_C03_NATIVE_V2_PREFLIGHT schema=6 serial=%llu input_join=%u pre_final_event=%u color_metadata=%u color_borrowed=0 camera_result=%u host_interval_ms=%.3f camera_certified=0 resources_bound=%u device=%u before_uid=%u registration=%llu same_acquire=%u gpu_signals=2 layer_ready_export=%u gate=%u world_ui_motion_certified=0 native_submit_attempted=0 generated_present=0 quarantine=%u\n",
            static_cast<unsigned long long>(current.serial),unsigned(joinedInputs),unsigned(copyEvent),unsigned(metadata),
            unsigned(cameraResult),double(resources.frameTimeMs),unsigned(bound),s->id,e->uid,static_cast<unsigned long long>(
              s->f7NativeV2Provider->registration()),
            unsigned(same),unsigned(proof.nativeReadyWaitsSupported),
            unsigned(gate),unsigned(unsafe));
         }
        }else if(canClone){
         // A native QueueSubmit may already have begun. Quarantine the
         // converter and its retained producers; never recycle a guess.
         s->f7StreamDisabled=true;
        }
        if(e->uid<=8u||e->uid%128u==0u||s->f7StreamDisabled)
         std::fprintf(logFile,
           "LDGF_C03_HOST_EARLY_CLONE schema=1 device=%u uid=%u serial=%llu slot=%u exact=%u queue_clone_submitted=%u source_present_returned=0 private_only=1 native_submit=0 generated_present=0 quarantine=%u\n",
           s->id,e->uid,static_cast<unsigned long long>(current.serial),
           outputSlot,unsigned(exact),unsigned(queued),
           unsigned(s->f7StreamDisabled));
       }
      }else if(result==ldgf_f7_stream_convert::Result::Poisoned||
                result==ldgf_f7_stream_convert::Result::Submitted){
       // A native QueueSubmit may have started. Never unpin its sources.
       s->f7StreamDisabled=true;
      }else if(!s->f7AsyncGpu->releaseEarlyPair(early)){
       s->f7StreamDisabled=true;
      }
     }else s->f7StreamDisabled=true;
     ldgf_f7_stream_convert::Push camera{};
     const bool rigidCamera=ldgf_f7_stream_host::cameraPush(early,camera);
     if(!c43::bounded44||s->frames<16||s->frames%128==0)std::fprintf(logFile,
      "LDGF_C03_PRIVATE_EARLY_CONVERT schema=1 device=%u generation=%u old_serial=%llu serial=%llu source_before_uid=%u layer_frame=%llu layer_acquire=%llu gpu_fenced=%u gpu_ordered_queued=%u exact_ticket_pair=1 retained=%u native_submit_result=%u private_converter_submitted=%u output_slot=%u rigid_camera_candidate=%u source_present_returned=0 native_layer_present_proven=0 world_verified=0 ui_verified=0 sdk_dispatch=0 generated_present=0\n",
      s->id,early.current.generation,
      static_cast<unsigned long long>(early.previous.serial),
      static_cast<unsigned long long>(early.current.serial),e->uid,
      static_cast<unsigned long long>(early.current.observedTicket.frame),
      static_cast<unsigned long long>(early.current.observedTicket.acquireId),
      unsigned(early.current.gpuFenced),
      unsigned(early.currentGpuOrderedQueued),
      unsigned(pinned),unsigned(result),unsigned(submitted),outputSlot,
      unsigned(rigidCamera));
    }
   }
  }
#endif
  if(f7StagePilot&&s->phaseDevice==e->device){
   BoundReadDiagnostic d{};
   // Only read the real bound state for a pending post-scene message.
   if(s->f7Stage.hasPending()){
    const auto pair=readBoundPhasePair(e->device,&d);
    if(s->f7Stage.before(s->generation,e->uid,pair)){
     std::fprintf(logFile,
      "LDGF_F7_PRESENT_READ schema=1 device=%u generation=%u present_uid=%u reason=%u color=%u depth=%u\n",
      s->id,s->generation,e->uid,unsigned(d.reason),
      unsigned(pair.color.available),unsigned(pair.depth.available));
     f7MetadataLog(*s,"present",e->uid,d);
    }
   }
  }
  if(liveBindingPilot&&s->phaseDevice==e->device&&
     s->liveBinding.wantsCamera(s->generation,s->view)==false){
   // Only take a Present snapshot if a preceding game Camera was sampled.
   if(s->liveBinding.hasPendingCamera(s->generation,s->view)){
    BoundReadDiagnostic d{};
    const auto pair=readBoundPhasePair(e->device,&d);
    if(s->liveBinding.before(s->generation,s->view,e->uid,pair))
     liveBoundReadLog(*s,"present",s->view,e->uid,d);
   }
  }
#endif
#if defined(LDGF_HOST_FSR_WORLD_PHASE_AUDIT)
  if(worldPhaseAuditPilot){
   const bool candidate=s->phaseAudit.beforePresent(e->uid);
#if defined(LDGF_HOST_FSR_PHASE_SURFACE)
   if(phaseSurfacePilot){
    if(candidate&&s->phaseDevice==e->device&&s->phaseSurfaceCalls<24){
     ++s->phaseSurfaceCalls;
     const auto pair=readBoundPhasePair(e->device);
     const auto comparison=s->phaseSurface.present(
       s->generation,s->phaseLastView,e->uid,pair);
     phaseSurfaceLog(*s,"present",e->uid,pair,comparison,
                     s->phaseLastView,s->phaseLastFrame);
    }else s->phaseSurface.clear();
   }
#endif
   if(candidate)std::fprintf(logFile,
    "LDGF_WORLD_PHASE_BEFORE_PRESENT device=%u host_generation=%u present_uid=%u transport_candidate=1 world_render_verified=0 depth_gpu_owned=0 sdk_dispatch=0\n",
    s->id,s->generation,e->uid);
  }
#endif
#if defined(LDGF_HOST_FSR_SOURCE_RECEIPT)
  s->trialSource.before(e->uid);
  trialGpuReadOnly(*s,e->device,e->uid,false,s->view);
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
  captureTrialPresentColor(*s,e->device,e->uid);
#endif
#endif
#if defined(LDGF_HOST_FSR_ASYNC_PRESENT)
  captureAsyncPresent(*s,e->device,e->uid);
#endif
  break;
 }
 case ldb_host::AfterPresent:{
  if(!primary(*e))break;
  if(c43::bounded44)s->pace43.after44=c43::now();
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
  // Bounded status checks; do not restart an experiment after timeout.
  if(s->trialSnapshotPoisoned)retireTrialSnapshot(*s,true);
#endif
  const bool ordered=s->before&&s->lastBefore==e->uid;
#ifdef LDGF_C42_READER
  if(auto* x=s->early49){
   x->service(e->device,s->generation,e->uid,ordered&&e->result==S_OK,logFile);
   if((s->flow49.attempts>=8||s->flow49.serial>(c50::enabled?6661u:160u))&&x->close(e->device)){
    delete x;s->early49=nullptr;s->flow49.attempts=8;
   }
  }
#endif
  ldgf_host_pose::Summary cachedSummary48{};
  ldgf_host_pose::Tracks cachedTracks48{};
  bool cached48=false;
#if defined(LDGF_HOST_FSR_PHASE_SURFACE)
  #if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
#ifdef LDGF_C42_READER
  if(c42Enabled&&!s->c42Stopped&&((f7StreamConvertPilot&&!s->f7StreamDisabled&&s->currentPose.count)||s->c42Reader)){
   if(!s->c42Reader){
    s->c42Reader=new(std::nothrow)c42::Field;
    if(!s->c42Reader)s->c42Stopped=true;
   }
   auto* field=s->c42Reader;
   if(field&&field->reader.owner){
    const auto live=ldgf_f7_stream_host::native(e->device);
    field->poll(live,logFile);
    if(!field->reader.owner&&!field->reader.uncertain)
     for(auto& r:s->f7ResidualFrames)r.reading47=false;
    if(field->stopped)s->pace43.finished44=true;
   }
   if(c47::enabled&&field&&!s->join47.clone&&!field->reader.owner&&field->reader.device&&
      (!s->pace43.allow()||field->stopped)){
    const auto live=ldgf_f7_stream_host::native(e->device);
    if(field->same(live)){field->reader.close();field->stopped=true;}
   }
   if(field&&(!c45Field||s->pace43.allow())&&!field->stopped&&field->submitted<12&&ordered&&e->result==S_OK&&
      s->cameraSince==1&&s->poseSince&&s->currentPose.count&&
      s->currentPose.view==s->view&&s->observedViews.verifiedPoseAssociated(s->view)){
    auto& f=field->history[field->cursor++%8];
    f.uid=e->uid;f.gen=s->generation;f.view=s->view;
    f.width=s->trackCamera.width;f.height=s->trackCamera.height;
    f.data.count=f.data.dropped=0;
    ldgf_host_pose::Tracks t{};t.sparse=&f.data;
    cachedSummary48=ldgf_host_pose::pairs(s->currentPose,s->previousPose,s->frames+1,
       &s->trackCamera,&s->oldTrackCamera,&t);
    cachedTracks48=t;cached48=c48::enabled;
   }
  }
#endif
  if(f7AsyncGpuPilot&&s->f7AsyncGpu){
   const bool accepted=s->f7AsyncGpu->afterPresent(
       s->generation,e->uid,e->result==S_OK&&ordered);
   const uint32_t ready=s->f7AsyncGpu->poll(e->device);
   if(!accepted)std::fprintf(logFile,
    "LDGF_F7_ASYNC_GPU_REFUSED schema=1 stage=after_present device=%u uid=%u reason=unpaired_or_failed_present sdk_dispatch=0\n",s->id,e->uid);
   if(ready){
    for(uint32_t slot=0;slot<ldgf_f7_async_gpu::Slots;++slot){
     ldgf_f7_async_gpu::Receipt receipt{};
     ldgf_fsr_snapshot::Snapshot::Resources native{};
     if(!s->f7AsyncGpu->inspect(slot,receipt,native))continue;
     if(ldgf_c16::matches(s->id,receipt.generation,receipt.sourceEpoch,receipt.serial,receipt.stageUid)){
      auto* page=ldgf_c16::page;
      if(!page->present){page->presentUid=receipt.presentUid;InterlockedExchange(&page->present,1);}
      if(page->presentUid==receipt.presentUid){s->f7AsyncGpu->publishC16(slot,e->uid);ldgf_c19::emit(logFile,page,0);}
     }
     auto& logged=s->loggedSources[slot];
     if(f7ClonePilot){
      if(logged.serial==receipt.serial&&logged.generation==receipt.generation&&
         logged.sourceEpoch==receipt.sourceEpoch)continue;
      logged=receipt;
     }
     if(f7ClonePilot||receipt.serial<=8u||receipt.serial%128u==0u)
      if(!c43::bounded44||s->frames<16||s->frames%128==0)std::fprintf(logFile,
       "LDGF_F7_ASYNC_GPU_READY schema=1 device=%u generation=%u stage_uid=%u present_uid=%u serial=%llu slot=%u size=%u,%u format_color=%u format_depth=%u copy_fenced=%u dxvk_return_fenced=%u original_present_ok=%u retained_for_pair=1 sdk_dispatch=0 world_verified=0 hud_verified=0 generated_present=0 epoch=%u\n",
       s->id,receipt.generation,receipt.stageUid,receipt.presentUid,
       static_cast<unsigned long long>(receipt.serial),slot,
       native.width,native.height,unsigned(native.colorFormat),
       unsigned(native.depthFormat),unsigned(receipt.gpuFenced),
       unsigned(receipt.sourceReturnFenced),
       unsigned(receipt.presentConfirmed),receipt.sourceEpoch);
    }
   }
   if(f7StreamConvertPilot&&!s->f7StreamDisabled&&s->f7StreamConverter){
    const auto live=ldgf_f7_stream_host::native(e->device);
    if(!s->f7StreamConverter->matchesNative(live.device,live.queue)||
       !s->f7AsyncGpu->nativeMatches(e->device)){
     s->f7StreamDisabled=true;
     std::fprintf(logFile,
      "LDGF_F7_STREAM_CONVERTER_QUARANTINE schema=1 device=%u generation=%u reason=native_device_or_queue_mismatch existing_gpu_owners_retained=1 generated_present=0\n",
      s->id,s->generation);
    }else{
     for(auto& item:s->f7StreamPending){
      if(!item.active)continue;
#ifdef LDGF_C42_READER
      if(s->early49&&s->early49->holds(item.outputSlot))continue;
#endif
      // An early clone can exist while the converter slot is still
      // GPU-pending. Always verify its actual fence before detach,
      // even when item.copying was set in owning BeforePresent.
      ldgf_f7_stream_convert::Outputs output{};
      if(!s->f7StreamConverter->inspect(item.outputSlot,output)&&
         !s->f7StreamConverter->poll(item.outputSlot,item.native)){
       if(s->f7StreamConverter->poisoned()){s->f7StreamDisabled=true;break;}
       continue;
      }
      const bool inspected=s->f7StreamConverter->inspect(
         item.outputSlot,output);
      const bool converted=inspected&&output.fenceComplete&&
         output.layout==VK_IMAGE_LAYOUT_GENERAL&&
         output.currentDepth&&output.previousDepth&&output.motion&&
         output.currentSerial==item.sources.current.serial&&
         output.previousSerial==item.sources.previous.serial&&
         output.epoch==item.sources.current.sourceEpoch&&
         output.generation==item.sources.current.generation;
      if((item.wantClone43&&f7ClonePilot&&converted)||item.copying){
       if(!item.copying){
        // A source's exact Layer V2 consumer plan was captured WHILE
        // its original BeforePresent owned the live native Acquire.
        // Never re-query device-only V1 families after its Present.
        const auto& prior=item.sources.current;
        const auto& ticket=prior.observedTicket;
        const bool exactSourcePlan=prior.exactTicketRequeried&&
          prior.exactConsumerQueueObserved&&ticket.acquireId&&
          ticket.device==reinterpret_cast<uintptr_t>(live.device)&&
          prior.exactConsumerQueuePlan.valid()&&
          prior.exactConsumerQueuePlan.device==ticket.device&&
          prior.exactConsumerQueuePlan.producerFamily==live.family;
        const auto& sharing=prior.exactConsumerQueuePlan;
        if(!exactSourcePlan){
         if(output.currentSerial<=8u||output.currentSerial%128u==0u)
          std::fprintf(logFile,
           "LDGF_C01_CLONE_REFUSED schema=2 device=%u epoch=%u generation=%u serial=%llu exact_prior_ticket=%u exact_consumer_scope=%u queue_plan_decision=%u native_clone_submitted=0 ordinary_stream_disabled=0 generated_present=0\n",
           s->id,output.epoch,output.generation,
           static_cast<unsigned long long>(output.currentSerial),
           unsigned(prior.exactTicketRequeried),
           unsigned(prior.exactConsumerQueueObserved),
           unsigned(sharing.decision));
        }else{
         item.copying=s->f7StreamConverter->startClone(output,sharing,
           &ldgf_f7_stream_host::queueLock,
           &ldgf_f7_stream_host::queueUnlock,live.dxvk.p);
         if(!item.copying){s->f7StreamDisabled=true;break;}
         if(c43::enabled)++s->pace43.created;
         continue;
        }
       }
       if(item.copying){
#if defined(LDGF_HOST_C03_SHADOW_ALPHA_JOIN) && defined(LDGF_HOST_C03_SHADOW_DRAW)
        ldgf_c03_blackwhite_gpu::Output ui{};
        VkImage scene{};
        bool deferClone=false;
        if(f7PrivateJoin&&converted&&ordered&&e->result==S_OK&&s->f7ShadowAlphaGpu&&
           !s->f7ShadowAlphaDisabled&&s->f7ShadowAlphaGpu->matchesNative(live.device,live.queue)){
         for(auto& color:s->f7ShadowGpuCopies){
          c34::Frame key{};
          if(!c34Match(*s,item,color,key))continue;
          auto& gpu=*s->f7ShadowAlphaGpu;
          if(!gpu.inspect(color.alphaSlot,ui)&&!gpu.poll(color.alphaSlot,color.alphaSource)){
           deferClone=item.cloneBudget.defer(key,s->generation,s->f7ShadowLatestEpoch,s->f7ShadowLatestPresentSerial);
           break;
          }
          if(gpu.inspect(color.alphaSlot,ui)&&ui.fenceComplete&&ui.researchPreviewOnly&&
             !ui.alphaAuthorized&&!ui.nativeLayerSubmitted&&!ui.generatedPresent&&
             ui.thirdInputIsOriginalPreHud&&ui.validMask&&ui.layout==VK_IMAGE_LAYOUT_GENERAL&&
             ui.uiFormat==VK_FORMAT_R8G8B8A8_UNORM&&ui.generation==key.generation&&
             ui.epoch==key.epoch&&ui.serial==key.serial&&ui.width==key.width&&ui.height==key.height)
           scene=color.alphaSource.generated;
          break;
         }
        }
        if(deferClone)continue; // Keep converter ownership. No poll loop or CPU wait.
#endif
        auto* clone=s->f7StreamConverter->takeClone(item.outputSlot,item.native);
       if(!clone){
        if(s->f7StreamConverter->poisoned()){s->f7StreamDisabled=true;break;}
        continue;
       }
       // No authenticated scene/UI or ticket binding exists at this callback.
       // Drop the unused fenced clone without granting a Layer lease.
       if(c43::enabled)++s->pace43.completed;
       const bool verbose43=!c43::enabled||output.currentSerial<=8||output.currentSerial%128==0;
       if(f7TicketPilot&&verbose43){
        const auto& before=item.sources.current.observedTicket;
        ldgf_asteria_v2::Ticket now{};
        const bool queried=before.acquireId&&s->ticketObserver.query(
            reinterpret_cast<uintptr_t>(live.device),before.swapchain,now);
        const bool same=queried&&before.registration==now.registration&&
            before.generation==now.generation&&before.frame==now.frame&&
            before.imageIndex==now.imageIndex&&before.acquireId==now.acquireId&&
            before.width==now.width&&before.height==now.height;
        std::fprintf(logFile,
         "LDGF_C01_TICKET schema=1 device=%u epoch=%u generation=%u serial=%llu present_uid=%u swapchain=%llu ticket_generation=%llu native_frame=%llu image_index=%u before_acquire=%llu requery_acquire=%llu same_ticket=%u display_attempted=0 before_status=%s requery_status=%s\n",
         s->id,output.epoch,output.generation,
         static_cast<unsigned long long>(output.currentSerial),item.sources.current.presentUid,
         before.swapchain,before.generation,before.frame,before.imageIndex,
         before.acquireId,now.acquireId,unsigned(same),item.sources.current.ticketStatus,
         before.acquireId?s->ticketObserver.reason:"not_attempted");
       }
       // Snapshot admission requires the source primary Present to have
       // returned successfully. Clone readiness is observed on a later
       // AfterPresent. The original Host submission window has elapsed.
       if(verbose43)std::fprintf(logFile,
        "LDGF_C02_WINDOW schema=1 device=%u epoch=%u host_generation=%u old_serial=%llu current_serial=%llu old_slot=%u current_slot=%u old_stage_uid=%u stage_uid=%u old_present_uid=%u source_present_uid=%u clone_poll_present_uid=%u output_slot=%u source_present_returned=%u copy_fence=1 decision=source_host_window_elapsed native_boundary=unobserved submit_attempted=0 generated_present_attempted=0\n",
        s->id,output.epoch,output.generation,
        static_cast<unsigned long long>(output.previousSerial),
        static_cast<unsigned long long>(output.currentSerial),
        item.sources.previous.slot,item.sources.current.slot,
        item.sources.previous.stageUid,item.sources.current.stageUid,
        item.sources.previous.presentUid,item.sources.current.presentUid,
        e->uid,item.outputSlot,unsigned(item.sources.current.presentConfirmed));
#if defined(LDGF_HOST_C03_SHADOW_ALPHA_JOIN) && defined(LDGF_HOST_C03_SHADOW_DRAW)
       // Both owners are still live. No handles escape this callback.
       if(scene&&c34::distinct(clone->depthImage(),clone->motionImage(),scene,ui.premultipliedUi))
        std::fprintf(logFile,"LDGF_C34_PRIVATE generation=%u epoch=%u serial=%llu stage=%u source_uid=%u poll_uid=%u camera_candidate=%u four_images_live=1 source_window_closed=1 target_mapping=0 hud_certified=0 submit=0 generated_present=0\n",
          ui.generation,ui.epoch,static_cast<unsigned long long>(ui.serial),item.sources.current.stageUid,
          item.sources.privateEarlyConversion?item.sources.expectedCurrentPresentUid:item.sources.current.presentUid,
          e->uid,unsigned(output.cameraRequested));
#endif
       bool retained42=false;
#ifdef LDGF_C42_READER
       const auto source42=item.sources.privateEarlyConversion?
          item.sources.expectedCurrentPresentUid:item.sources.current.presentUid;
       if(c47::enabled&&s->c42Reader&&!s->c42Reader->stopped&&!s->c42Reader->reader.owner&&
          !s->join47.clone&&s->f7PreHud&&!s->f7DisplayGpuDisabled&&s->c23Copies<12&&
          converted&&output.cameraRequested&&output.currentSerial<192&&source42&&
          item.sources.current.exactTicketRequeried&&item.sources.current.exactConsumerQueueObserved&&
          item.sources.current.observedTicket.acquireId&&output.generation==s->generation){
        for(const auto& pose:s->c42Reader->history)
         if(pose.uid==source42&&pose.gen==output.generation&&pose.width==output.width&&
            pose.height==output.height&&pose.data.count&&!pose.data.dropped){
          s->join47={clone,live.device,live.queue,item.sources.current,output,source42,{}};
          retained42=true;break;
         }
       }
       if(!c47::enabled&&s->c42Reader&&converted&&item.sources.current.exactTicketRequeried&&
          item.sources.current.exactConsumerQueueObserved&&
          item.sources.current.observedTicket.acquireId&&output.generation==s->generation)
        retained42=s->c42Reader->start(live,clone,output,source42,logFile);
       // Offline-only pair of private tasks. Never rebind the old Acquire.
       if(!c47::enabled&&c46::enabled&&retained42&&!s->c42Reader->reader.uncertain&&s->f7PreHud&&
          !s->f7DisplayGpuDisabled&&s->c23Copies<2&&source42&&output.currentSerial<192){
        std::array<ldgf_c03_prehud::Receipt,ldgf_c03_prehud::Slots> colors{};
        const auto n=s->f7PreHud->collectReady(colors);
        const auto& src=item.sources.current;
        const auto prior=s->c23Copies;
        for(unsigned i=0;i<n;++i){
         const auto& c=colors[i];
         if(!c46::matches(c,src,source42)||
            !ldgf_c03_exact_ticket::equalIdentity(c.nativeTicket,src.observedTicket))continue;
         c03StartResidual(*s,e->device,c);
         break;
        }
        std::fprintf(logFile,"LDGF_C46_PAIR serial=%llu uid=%u acquire=%llu motion_queued=1 exact_color_queued=%u layer_lease=0 submit=0\n",
          static_cast<unsigned long long>(output.currentSerial),source42,
          static_cast<unsigned long long>(src.observedTicket.acquireId),unsigned(s->c23Copies>prior));
       }
#endif
       if(!retained42){
       const bool dropped=clone->retire();
       delete clone;
       ldgf_f7_stream_convert::Push observedCamera{};
       const bool rigidCandidate=
         ldgf_f7_stream_host::cameraPush(item.sources,observedCamera);
       if(verbose43||!dropped)std::fprintf(logFile,
        "LDGF_C01_CLONE schema=1 device=%u epoch=%u generation=%u old_serial=%llu current_serial=%llu old_stage_uid=%u stage_uid=%u old_present_uid=%u present_uid=%u old_slot=%u current_slot=%u output_slot=%u copy_fence=1 clone_unused_retired=%u motion=%s native_acquire=0 display_attempted=0 generated_present=0 reason=unbound_native_ticket_and_scene_inputs\n",
        s->id,output.epoch,output.generation,
        static_cast<unsigned long long>(output.previousSerial),
        static_cast<unsigned long long>(output.currentSerial),
        item.sources.previous.stageUid,item.sources.current.stageUid,
        item.sources.previous.presentUid,item.sources.current.presentUid,
        item.sources.previous.slot,item.sources.current.slot,item.outputSlot,
        unsigned(dropped),rigidCandidate?"rigid_camera_candidate":"zero_fallback");
       if(!dropped){s->f7StreamDisabled=true;break;}
       }
       }
      }
      const bool outputRetired=converted&&
        s->f7StreamConverter->retire(item.outputSlot,output.currentSerial);
      // Successful native converter fence is independent of whether
      // the producer's copy/return fences were CPU-polled this callback.
      // This releases only the GPU consumer counts. Original Snapshot
      // recycling still requires its own asyncReady() in Capture.
      const bool sourceReleased=outputRetired&&
        s->f7AsyncGpu->releaseCompletedPair(
           item.sources,output.fenceComplete);
      const uint32_t oldOwnersRetired=sourceReleased?
        s->f7AsyncGpu->retireUnreferencedBefore(
           s->f7StreamLastSubmittedSerial):0u;
      if(!sourceReleased)s->f7StreamDisabled=true;
      if(converted&&(output.currentSerial<=8u||output.currentSerial%128u==0u)){
       ldgf_asteria_v2::Submission view{};
       const auto result=c27_camera::derive(c27_camera::sample(item.sources.previous),
          c27_camera::sample(item.sources.current),item.sources.privateEarlyConversion,view);
       std::fprintf(logFile,
        "LDGF_C27_CAMERA device=%u generation=%u epoch=%u serial=%llu camera_result=%u host_interval_ms=%.3f near=%.6g far=%.6g vfov=%.6g camera_certified=0 sdk_dispatch=0\n",
        s->id,output.generation,output.epoch,static_cast<unsigned long long>(output.currentSerial),
        unsigned(result),double(view.frameTimeMs),double(view.nearPlane),double(view.farPlane),double(view.verticalFov));
      }
      if(f7ClonePilot||item.sources.current.serial<=8u||
          item.sources.current.serial%128u==0u||
          s->f7StreamDisabled)
       if(!c43::bounded44||s->frames<16||s->frames%128==0)std::fprintf(logFile,
        "LDGF_F7_STREAM_CONVERTER_READY schema=2 device=%u generation=%u old_serial=%llu current_serial=%llu output_slot=%u camera_requested=%u r32_depth=%u rg32_motion=%u gpu_fence=%u output_retired=%u source_pair_released=%u old_snapshots_retired=%u projection_verified=0 dynamic_motion_verified=0 world_verified=0 hud_verified=0 sdk_dispatch=0 generated_present=0\n",
        s->id,item.sources.current.generation,
        static_cast<unsigned long long>(item.sources.previous.serial),
        static_cast<unsigned long long>(item.sources.current.serial),
        item.outputSlot,unsigned(output.cameraRequested),unsigned(output.currentDepth!=VK_NULL_HANDLE),
        unsigned(output.motion!=VK_NULL_HANDLE),
        unsigned(output.fenceComplete),unsigned(outputRetired),
        unsigned(sourceReleased),unsigned(oldOwnersRetired));
      if(!s->f7StreamDisabled)item={};
     }
    }
   }
   // Both private Snapshots must remain owned until the stream
   // Converter's separate GPU fence retires. Without stream opt-in,
   // retain the legacy diagnostic-only pair and immediate retirement.
   ldgf_f7_async_gpu::Pair pair{};
   if(f7StreamConvertPilot){
    if(!s->f7StreamDisabled&&
       s->f7AsyncGpu->pairReady(pair,s->f7StreamLastSubmittedSerial)){
     const bool valid=pair.decision==
        ldgf_f7_gpu_pair::Decision::Accepted;
     bool submitted=false,pinned=false;
     uint32_t slot=UINT32_MAX;
     unsigned status=unsigned(ldgf_f7_stream_convert::Result::Invalid);
     if(valid){
      if(!s->f7StreamConverter)
       s->f7StreamConverter=
         new(std::nothrow) ldgf_f7_stream_convert::Converter;
      pinned=s->f7StreamConverter&&s->f7AsyncGpu->retainPair(pair);
      if(pinned){
       auto result=ldgf_f7_stream_host::submit(
         *s->f7StreamConverter,e->device,pair,slot);
       if(result==ldgf_f7_stream_convert::Result::Invalid&&
          s->f7StreamConverter->resetHistoryIfDrained(
           ldgf_f7_stream_host::source(pair)))
        result=ldgf_f7_stream_host::submit(
          *s->f7StreamConverter,e->device,pair,slot);
       status=unsigned(result);
       submitted=result==ldgf_f7_stream_convert::Result::Submitted&&
         slot<ldgf_f7_stream_convert::Slots&&
         !s->f7StreamPending[slot].active;
       if(submitted){
        auto& pending=s->f7StreamPending[slot];
        pending.active=true;pending.outputSlot=slot;
        pending.sources=pair;
        pending.wantClone43=s->pace43.allow();if(c43::enabled)s->pace43.source();
        pending.native=ldgf_f7_stream_host::source(pair);
        s->f7StreamLastSubmittedSerial=pair.current.serial;
       }else if(result==ldgf_f7_stream_convert::Result::Poisoned){
        s->f7StreamDisabled=true; // unknown GPU owner: do NOT unpin
       }else s->f7AsyncGpu->releasePair(pair);
      }else s->f7StreamDisabled=true;
     }else{
      // A discontinuous source serial cannot contribute to motion
      // history. Discard the older Snapshot and retry future adjacent
      // sources; never manufacture an intermediate frame.
      s->f7AsyncGpu->retire(pair.previous.slot,
         pair.previous.generation,pair.previous.serial);
     }
     ldgf_f7_stream_convert::Push observedCamera{};
     const bool rigidCandidate=
       ldgf_f7_stream_host::cameraPush(pair,observedCamera);
     if((f7ClonePilot&&!c50::enabled)||pair.current.serial<=8u||pair.current.serial%128u==0u||
        !submitted||s->f7StreamDisabled)
      std::fprintf(logFile,
       "LDGF_F7_STREAM_CONVERTER_SUBMIT schema=1 device=%u generation=%u old_serial=%llu current_serial=%llu pair_reason=%u pinned_pair=%u output_slot=%u submit_result=%u submitted=%u live_source_slots=%u world_verified=0 hud_verified=0 rigid_camera_candidate=%u dynamic_motion_verified=0 camera_motion_certified=0 generated_present=0\n",
       s->id,pair.current.generation,
       static_cast<unsigned long long>(pair.previous.serial),
       static_cast<unsigned long long>(pair.current.serial),
       unsigned(pair.decision),unsigned(pinned),slot,status,
       unsigned(submitted),s->f7AsyncGpu->occupied(),unsigned(rigidCandidate));
    }
   }else{
    for(uint32_t n=0;n<ldgf_f7_async_gpu::Slots&&
        s->f7AsyncGpu->pairReady(pair);++n){
     const bool adjacent=pair.decision==
       ldgf_f7_gpu_pair::Decision::Accepted;
     const bool retired=s->f7AsyncGpu->retire(
       pair.previous.slot,pair.previous.generation,pair.previous.serial);
     if(pair.current.serial<=8u||pair.current.serial%128u==0u||
        !adjacent||!retired)
      std::fprintf(logFile,
       "LDGF_F7_ASYNC_GPU_PAIR schema=1 device=%u generation=%u previous_serial=%llu current_serial=%llu previous_slot=%u current_slot=%u reason=%u fenced_pair=%u previous_retired=%u current_retained=1 sdk_dispatch=0 generated_present=0\n",
       s->id,pair.current.generation,
       static_cast<unsigned long long>(pair.previous.serial),
       static_cast<unsigned long long>(pair.current.serial),
       pair.previous.slot,pair.current.slot,unsigned(pair.decision),
       unsigned(adjacent),unsigned(retired));
    }
   }
  }
  #endif
  if(f7ContinuousWire){
   using Continuous=ldgf_f7_continuous::Result;
   using Clock=std::chrono::steady_clock;
   const auto nanos=static_cast<std::uint64_t>(
    std::chrono::duration_cast<std::chrono::nanoseconds>(
      Clock::now().time_since_epoch()).count());
   const auto entry=s->f7Continuous.after(
    s->generation,e->uid,e->result==S_OK&&ordered,nanos);
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
   if(ldgf_c16::matches(s->id,entry.hostGeneration,entry.producerEpoch,entry.serial,entry.stageUid)&&
      !ldgf_c16::page->present){
    ldgf_c16::page->presentUid=e->uid;
    InterlockedExchange(&ldgf_c16::page->present,e->result==S_OK&&ordered?1:-1);
   }
#endif
   if(entry.serial&&entry.producerEpoch){
    if(s->f7ShadowLatestEpoch!=entry.producerEpoch){
     s->f7ShadowLatestEpoch=entry.producerEpoch;
     s->f7ShadowLatestPresentSerial=entry.serial;
    }else if(entry.serial>s->f7ShadowLatestPresentSerial)
     s->f7ShadowLatestPresentSerial=entry.serial;
   }
#if defined(LDGF_HOST_C03_SHADOW_DRAW)
   if(f7ShadowPilot&&s->f7Shadow&&!s->f7ShadowDisabled){
    const auto shadow=s->f7Shadow->afterPresent(
       s->generation,e->uid,
       e->result==S_OK&&ordered&&entry.preHudCandidate&&
       entry.preHudCandidateUid);
    if(shadow.serial&&shadow.originalPresentSucceeded)
      c03StartShadowNative(*s,e->device,shadow);
   }
#if defined(LDGF_HOST_C03_SHADOW_ALPHA_JOIN)
   if(f7ShadowPilot&&!f7ShadowAlphaJoinPilot)
    c03PollShadowNative(*s,e->device);
#else
   if(f7ShadowPilot)c03PollShadowNative(*s,e->device);
#endif
#endif
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
   if(f7PreHudPilot&&s->f7PreHud){
    const bool matches=entry.preHudCandidate&&
        entry.preHudCandidateUid&&
        s->f7PreHud->pendingMatches(
          s->generation,entry.preHudCandidateUid,entry.serial);
    const auto observed=s->f7PreHud->afterPresent(
        s->generation,e->uid,matches&&e->result==S_OK&&ordered);
    if(observed.serial){
     if(f7AsyncGpuPilot&&f7DisplayResidualPilot&&!s->f7DisplayGpuDisabled&&
        ldgf_c16::armFromWarmup(s->id,s->generation,observed.epoch,observed.serial,
          matches&&e->result==S_OK&&ordered&&observed.originalPresentSucceeded&&
          observed.presentUid==e->uid&&observed.beforePresentUid==e->uid,
          observed.finalDisplayColorCopied))
      std::fprintf(logFile,"LDGF_C16_WINDOW_ARM device=%u generation=%u epoch=%u after_serial=%llu present_uid=%u allowance=%u world_verified=0 ui_verified=0 generated_present=0\n",
       s->id,s->generation,observed.epoch,static_cast<unsigned long long>(observed.serial),
       e->uid,ldgf_c16::kPresentAdmissionLimit);
     ldgf_c03_prehud::Receipt older{},newer{};
     const bool pair=s->f7PreHud->pair(older,newer);
     const auto gpuCopy=s->f7PreHud->copyStatus();
     if(observed.serial<=8u||observed.serial%128u==0u||
        !observed.originalPresentSucceeded||!pair)
      if(!c43::bounded44||s->frames<16||s->frames%128==0)std::fprintf(logFile,
       "LDGF_C03_PREHUD_PRESENT schema=2 device=%u generation=%u epoch=%u candidate_uid=%u final_copy_before_present_uid=%u present_uid=%u serial=%llu snapshot_slot=%u d3d9_pre_copy=%u d3d9_final_copy=%u original_present_ok=%u ledger_matched=%u resident_color_pairs=%u adjacent_color_candidate=%u gpu_copy_fence_complete=%u gpu_copy_fence_pending=%u gpu_copy_fence_failed=%u ui_certified=0 independent_overlay_verified=0 final_tonemap_verified=0 native_layer_lease=0 generated_present=0\n",
       s->id,s->generation,observed.epoch,observed.candidateUid,
       observed.beforePresentUid,observed.presentUid,
       static_cast<unsigned long long>(observed.serial),observed.slot,
       unsigned(observed.d3d9CopyIssued),
       unsigned(observed.finalDisplayColorCopied),
       unsigned(observed.originalPresentSucceeded),unsigned(matches),
       s->f7PreHud->kept(),unsigned(pair),
       gpuCopy.completed,gpuCopy.pending,gpuCopy.failed);
    }
    // Real D3D9 EVENT completion is generally observed AFTER the
    // source frame's own AfterPresent. Revisit up to three bounded
    // exact-identity receipts and hand them to native Vulkan once ready.
    std::array<ldgf_c03_prehud::Receipt,ldgf_c03_prehud::Slots>
      readyColors{};
    // Drain existing readers before claiming a newly ready source. Never wait.
    if(c46::enabled&&f7DisplayResidualPilot)c03ServiceResidual(*s,e->device,e->uid);
    const auto readyCount=s->f7PreHud->collectReady(readyColors);
#ifdef LDGF_C42_READER
    if(c47::enabled)c47Service(*s,e->device,readyColors,readyCount,ordered&&e->result==S_OK);
#endif
    for(std::uint32_t n=0;n<readyCount;++n){
     const auto& source=readyColors[n];
     if(f7DisplayResidualPilot&&!s->f7DisplayGpuDisabled&&s->c23Copies<32){
      if(c48::enabled&&(s->pace43.measuring()||s->pace43.colorWindow>4))continue;
      if(c41Frames&&(!(c46::enabled?c46::burst(source.serial):c45Field?(source.serial>=256&&source.serial%256<8):c41::sample(source.serial))||!source.nativeTicketExactlyRequeried))continue;
      // Reserve capacity for the exact diagnostic frame while its EVENT is pending.
      const auto* page=ldgf_c16::page;
      const bool scoped=page&&page->device==s->id&&page->generation==s->generation&&page->epoch==source.epoch;
      if(ldgf_c16::enabled&&!c25::sample(source.serial)&&!(scoped&&page->serial==source.serial))continue;
      if(!c23::select(s->c23Copies,source.serial,scoped?page->serial:0,scoped&&page->rows[1].ready==1))continue;
      auto n0=s->c23Copies;
      c03StartResidual(*s,e->device,source);
      if(n0!=s->c23Copies)
       std::fprintf(logFile,"LDGF_C23_READY generation=%u epoch=%u serial=%llu present_uid=%u observed_uid=%u count=%u limit=32 generated_present=0\n",
        source.generation,source.epoch,static_cast<unsigned long long>(source.serial),source.presentUid,e->uid,s->c23Copies);
     }
#if defined(LDGF_HOST_C03_SHADOW_ALPHA_JOIN)
     if(f7ShadowAlphaJoinPilot&&!s->f7ShadowAlphaDisabled)
      c03AttachShadowScene(*s,e->device,source);
#endif
    }
    if(f7DisplayResidualPilot){
     if(!c46::enabled)c03ServiceResidual(*s,e->device,e->uid);
     if(entry.serial&&(entry.serial<=8||entry.serial%512==0)){
      const auto* q=ldgf_c16::page;
      std::fprintf(logFile,"LDGF_C23_PROGRESS generation=%u serial=%llu disabled=%u ready_count=%u copies=%u reserved=%llu scene_ready=%ld final_ready=%ld pre_ready=%ld generated_present=0\n",
       s->generation,static_cast<unsigned long long>(entry.serial),unsigned(s->f7DisplayGpuDisabled),unsigned(readyCount),s->c23Copies,
       q?static_cast<unsigned long long>(q->serial):0ull,q?q->rows[0].ready:0L,q?q->rows[1].ready:0L,ldgf_c16::preRow.ready);
     }
    }
   }
#if defined(LDGF_HOST_C03_SHADOW_ALPHA_JOIN)
   if(f7ShadowAlphaJoinPilot)
    c03ServiceShadowAlpha(*s,e->device,ordered&&e->result==S_OK);
#endif
#endif
   if(entry.slot!=UINT32_MAX){
    ldgf_f7_continuous::Receipt owned{};
    const bool acquired=s->f7Continuous.acquire(entry.slot,owned);
    const bool retired=acquired&&s->f7Continuous.retire(
      entry.slot,entry.hostGeneration,entry.serial);
    if(entry.serial<=8u||entry.serial%128u==0u||!retired||entry.resetHistory){
     std::fprintf(logFile,
      "LDGF_F7_CONTINUOUS_PAIR schema=1 device=%u host_generation=%u present_uid=%u stage_uid=%u source_epoch=%u source_serial=%llu size=%u,%u slot=%u state=%u history_reset=%u present_interval_ms=%.4f metadata_acquired=%u metadata_released=%u gpu_lease=0 world_verified=0 prehud_verified=0 dynamic_motion_verified=0 native_acquire=0 generated_present=0\n",
      s->id,entry.hostGeneration,e->uid,entry.stageUid,
      entry.producerEpoch,static_cast<unsigned long long>(entry.serial),
      entry.sourceWidth,entry.sourceHeight,entry.slot,
      unsigned(entry.result),unsigned(entry.resetHistory),
      double(entry.presentIntervalMs),unsigned(acquired),unsigned(retired));
    }
   }else if(entry.result!=Continuous::Ignored){
    std::fprintf(logFile,
     "LDGF_F7_CONTINUOUS_REFUSED schema=1 device=%u generation=%u present_uid=%u source_serial=%llu reason=%u gpu_lease=0 generated_present=0\n",
     s->id,s->generation,e->uid,
     static_cast<unsigned long long>(entry.serial),unsigned(entry.result));
   }
  }
  if(f7StagePilot){
   auto receipt=s->f7Stage.after(
    s->generation,e->uid,e->result==S_OK&&ordered);
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
   if(f7AdjacentMotionPilot&&s->f7Adjacent.awaitingPresent()){
    const bool accepted=s->f7Adjacent.afterPresent(
     receipt,s->frames,e->result==S_OK&&ordered);
    if(!accepted){
     s->f7CopyDisabled=true;s->f7Adjacent.stop();
     if(f7SceneGpuConvertPilot)retireF7SceneResources(*s,true);
    }else if(f7SceneGpuConvertPilot){
     finishF7SceneAfterPresent(*s,e->device,e->uid);
    }
    std::fprintf(logFile,
     "LDGF_F7_ADJACENT_PRESENT schema=1 device=%u generation=%u present_uid=%u next_host_frame=%u paired=%u capture_count=%u sdk_dispatch=0\n",
     s->id,s->generation,e->uid,s->frames+1u,
     unsigned(accepted),s->f7Adjacent.captures());
   }
#endif
   // Keep both source-detached GPU output images alive through two MORE
   // validated primary Presents. This tests bounded consumer-window
   // ownership without ever pretending an SDK lease was granted.
   if(f7SceneGpuConvertPilot&&s->f7OutputTailRemaining&&
      s->f7PinnedOutputCount==2u&&receipt.seen&&
      receipt.producerSerial>s->f7PreviousGpuSerial){
    const auto first=s->f7PinnedOutput[0]->outputs();
    const auto second=s->f7PinnedOutput[1]->outputs();
    const bool identity=receipt.backendOk&&receipt.ordered&&
      receipt.hostGeneration==s->generation&&
      receipt.producerSerial==s->f7PreviousGpuSerial+
       (3u-s->f7OutputTailRemaining)&&
      receipt.stageComplete&&receipt.presentComplete&&
      receipt.sameDepth&&receipt.sameExtent&&
      first.fenceComplete&&second.fenceComplete&&
      first.device==second.device&&first.queue==second.queue&&
      first.width==second.width&&first.height==second.height&&
      first.currentDepth&&first.motion&&second.currentDepth&&second.motion&&
      first.sceneColorsConverted&&second.sceneColorsConverted&&
      first.previousColor&&first.currentColor&&
      second.previousColor&&second.currentColor&&
      first.sceneColorFormat==VK_FORMAT_R8G8B8A8_UNORM&&
      second.sceneColorFormat==VK_FORMAT_R8G8B8A8_UNORM&&
      s->f7PinnedOutput[0]->sceneSourcesDetached()&&
      s->f7PinnedOutput[1]->sceneSourcesDetached();
    if(!identity){
     std::fprintf(logFile,
      "LDGF_F7_OUTPUT_WINDOW_REFUSED schema=1 device=%u generation=%u present_uid=%u serial=%llu reason=present_or_output_identity sdk_dispatch=0\n",
      s->id,s->generation,e->uid,
      static_cast<unsigned long long>(receipt.producerSerial));
     retireF7SceneResources(*s,true);
    }else{
     // Actual second owner: record a fresh Vulkan transfer of BOTH pinned
     // depth/motion pairs, submit on the verified native queue, fence, and
     // compare the full 38.4 KiB readback against original GPU conversion.
     // The game source snapshots were already freed at capture #3.
     try{
      if(!s->f7OutputConsumer)
       s->f7OutputConsumer=new ldgf_f7_consumer::Consumer;
      const auto sampled=s->f7OutputConsumer->sample(e->device,first,second);
      ldgf_depth::require(sampled.recorded&&sampled.submitted&&
       sampled.fenced&&sampled.bytes==64000u&&
       sampled.matchedFingerprints==2u&&sampled.motionInvalid==0u&&
       sampled.colorSamples==6400u&&sampled.colorNonzero>0&&
       (s->f7OutputTailRemaining==2u||sampled.colorStable==4u),
       "F7 downstream GPU consumer receipt incomplete");
      std::fprintf(logFile,
       "LDGF_F7_GPU_CONSUME schema=2 device=%u generation=%u present_uid=%u serial=%llu outputs=2 gpu_reads=8 bytes=%u depth_mid=%u motion_nonzero=%u motion_invalid=%u fingerprints_matched=%u color_samples=%u color_nonzero=%u color_stable=%u gpu_submitted=1 gpu_fence=1 sources_retired=1 scene_rgba8_only=1 tonemap_verified=0 sdk_lease=0 sdk_dispatch=0\n",
       s->id,s->generation,e->uid,
       static_cast<unsigned long long>(receipt.producerSerial),
       sampled.bytes,sampled.depthMid,sampled.motionNonzero,
       sampled.motionInvalid,sampled.matchedFingerprints,
       sampled.colorSamples,sampled.colorNonzero,sampled.colorStable);
      if(f7SceneSdkPilot&&s->f7OutputTailRemaining==1u){
       // First finish serial-5 independent native GPU color/depth/motion
       // readback. Then execute private FFX OF+FI on two owned frames.
       try{
        ldgf_depth::require(!s->f7SdkProbe,
         "F7 SDK duplicate offscreen dispatch");
        s->f7SdkProbe=new ldgf_f7_sdk::Probe;
        const auto trial=s->f7SdkProbe->run(e->device,module,first,second);
        s->f7SdkProbe->logAudit(logFile,s->id,s->generation,e->uid);
        ldgf_depth::require(trial.contextCreated&&trial.hadOutput&&
         trial.dispatched==2u&&trial.fenced==2u&&trial.privateOutput&&
         trial.sampleSubmitted&&trial.sampleFenced&&trial.sampleReadback&&
         trial.sampleBytes==ldgf_f7_pixels::Bytes&&
         trial.samplePixels==ldgf_f7_pixels::Samples&&
         trial.compared.count==ldgf_fsr_quality::Pixels,
         "F7 SDK private output sparse GPU readback incomplete");
        std::fprintf(logFile,
         "LDGF_F7_SDK_OUTPUT_SAMPLE schema=1 device=%u generation=%u present_uid=%u serial=%llu source=official_ffx_interpolation_private_output format=rgba8_unorm count=%u bytes=%u tiles=25 tile_size=8 nonblack=%u alpha_nonzero=%u distinct_tiles=%u fnv64=%016llx gpu_submitted=1 gpu_fence=1 cpu_readback=1 full_image_verified=0 hdr_tonemap_verified=0 hud_verified=0 generated_present=0\n",
         s->id,s->generation,e->uid,
         static_cast<unsigned long long>(receipt.producerSerial),
         trial.samplePixels,trial.sampleBytes,trial.sampleNonblack,
         trial.sampleAlpha,trial.sampleDistinctTiles,
         static_cast<unsigned long long>(trial.sampleHash));
        std::fprintf(logFile,
         "LDGF_F7_PRIVATE_COMPOSE schema=1 device=%u generation=%u present_uid=%u serial=%llu full_resolution_compute=%u private_rgba8=1 sampled_pixels=%u sampled_rgba_matches_generated=%u sampled_alpha_opaque=%u sampled_hash=%016llx gpu_fence=1 source_sdk_output_preserved=1 display_tonemap_verified=0 hud_verified=0 game_present_modified=0\n",
         s->id,s->generation,e->uid,
         static_cast<unsigned long long>(receipt.producerSerial),
         unsigned(trial.fullResPrivateCompositor),
         trial.composedSamplePixels,trial.composedRgbMatches,
         trial.composedAlphaOpaque,
         static_cast<unsigned long long>(trial.composedHash));
        std::fprintf(logFile,
         "LDGF_F7_SDK_QUALITY schema=1 device=%u generation=%u present_uid=%u serial=%llu samples=%u alpha_zero=%u alpha_opaque=%u alpha_partial=%u channel_r_min=%u channel_r_max=%u channel_g_min=%u channel_g_max=%u channel_b_min=%u channel_b_max=%u source_motion_pixels=%u output_vs_prev_rgb_abs=%llu output_vs_current_rgb_abs=%llu prev_vs_current_rgb_abs=%llu compared_source_frames=2 gpu_fence=1 hdr_tonemap_verified=0 hud_verified=0 visual_quality_certified=0 generated_present=0\n",
         s->id,s->generation,e->uid,
         static_cast<unsigned long long>(receipt.producerSerial),
         trial.compared.count,trial.compared.alphaZero,
         trial.compared.alphaOpaque,trial.compared.alphaPartial,
         unsigned(trial.compared.channelMin[0]),unsigned(trial.compared.channelMax[0]),
         unsigned(trial.compared.channelMin[1]),unsigned(trial.compared.channelMax[1]),
         unsigned(trial.compared.channelMin[2]),unsigned(trial.compared.channelMax[2]),
         trial.compared.sourceMotionPixels,
         static_cast<unsigned long long>(trial.compared.sumGeneratedVsPrev),
         static_cast<unsigned long long>(trial.compared.sumGeneratedVsCurrent),
         static_cast<unsigned long long>(trial.compared.sumPrevVsCurrent));
        std::fprintf(logFile,
         "LDGF_F7_SDK_TIMING schema=1 device=%u generation=%u present_uid=%u sdk_frame2_host_wait_us=%u sdk_frame3_host_wait_us=%u gpu_readback_host_wait_us=%u sdk_and_readback_host_wall_us=%u gpu_timestamp_verified=0 frame_interval_verified=0 generated_present=0\n",
         s->id,s->generation,e->uid,trial.sdkFrame2WallUs,
         trial.sdkFrame3WallUs,trial.sampleWallUs,trial.contextWallUs);
        ldgf_fsr_gate::Evidence readiness{};
        // Sparse generated pixels are not native world/HUD boundaries,
        // calibrated motion, correct color, queue lease or display consent.
        readiness.generatedPixels=trial.sampleReadback&&
          trial.sampleFenced&&trial.sampleNonblack>0&&
          trial.sampleDistinctTiles>0;
        const auto missing=ldgf_fsr_gate::missing(readiness);
        std::fprintf(logFile,
         "LDGF_FSR_INTEGRATED_GATE schema=1 device=%u generation=%u present_uid=%u generated_pixels=%u missing_mask=%08x required_mask=%08x display_authorized=%u display_attempted=0 game_present_unmodified=1 sdk_output_private=1\n",
         s->id,s->generation,e->uid,unsigned(readiness.generatedPixels),
         missing,ldgf_fsr_gate::All,
         unsigned(ldgf_fsr_gate::authorized(readiness)));
        std::fprintf(logFile,
         "LDGF_F7_SDK_OFFSCREEN schema=1 device=%u generation=%u present_uid=%u serial=%llu official_fsr3=1 private_input_frames=2 sdk_dispatches=%u gpu_fences=%u private_output=1 source_snapshots_retired=1 hdr_clamped_color=1 camera_only_motion=1 hud_verified=0 tone_map_verified=0 generated_present=0\n",
         s->id,s->generation,e->uid,
         static_cast<unsigned long long>(receipt.producerSerial),
         trial.dispatched,trial.fenced);
       }catch(const std::exception& err){
        if(s->f7SdkProbe)
         s->f7SdkProbe->logAudit(logFile,s->id,s->generation,e->uid);
        std::fprintf(logFile,
         "LDGF_F7_SDK_REFUSED schema=1 device=%u generation=%u present_uid=%u serial=%llu reason=%s generated_present=0\n",
         s->id,s->generation,e->uid,
         static_cast<unsigned long long>(receipt.producerSerial),err.what());
        if(s->f7SdkProbe&&s->f7SdkProbe->gpuPending())throw;
       }catch(...){
        if(s->f7SdkProbe)
         s->f7SdkProbe->logAudit(logFile,s->id,s->generation,e->uid);
        std::fprintf(logFile,
         "LDGF_F7_SDK_REFUSED schema=1 device=%u generation=%u present_uid=%u serial=%llu reason=unknown generated_present=0\n",
         s->id,s->generation,e->uid,
         static_cast<unsigned long long>(receipt.producerSerial));
        if(s->f7SdkProbe&&s->f7SdkProbe->gpuPending())throw;
       }
      }
      --s->f7OutputTailRemaining;
      std::fprintf(logFile,
       "LDGF_F7_OUTPUT_WINDOW schema=1 device=%u generation=%u present_uid=%u serial=%llu pinned_outputs=%u remaining=%u gpu_fence=1 sdk_lease=0 sdk_dispatch=0\n",
       s->id,s->generation,e->uid,
       static_cast<unsigned long long>(receipt.producerSerial),
       s->f7PinnedOutputCount,s->f7OutputTailRemaining);
      if(!s->f7OutputTailRemaining){
       const uint32_t ownersBefore=s->f7PinnedOutputCount;
       retireF7SceneResources(*s,true);
       std::fprintf(logFile,
        "LDGF_F7_OUTPUT_RETIRE schema=1 device=%u generation=%u present_uid=%u owners_before=%u owners_after=%u gpu_fence=1 sdk_lease=0 sdk_dispatch=0\n",
        s->id,s->generation,e->uid,ownersBefore,s->f7PinnedOutputCount);
      }
     }catch(const std::exception& err){
      std::fprintf(logFile,
       "LDGF_F7_GPU_CONSUMER_REFUSED schema=1 device=%u generation=%u present_uid=%u serial=%llu reason=%s sdk_dispatch=0\n",
       s->id,s->generation,e->uid,
       static_cast<unsigned long long>(receipt.producerSerial),err.what());
      s->f7CopyDisabled=true;s->f7Adjacent.stop();
      retireF7SceneResources(*s,true,true);
     }catch(...){
      std::fprintf(logFile,
       "LDGF_F7_GPU_CONSUMER_REFUSED schema=1 device=%u generation=%u present_uid=%u serial=%llu reason=unknown sdk_dispatch=0\n",
       s->id,s->generation,e->uid,
       static_cast<unsigned long long>(receipt.producerSerial));
      s->f7CopyDisabled=true;s->f7Adjacent.stop();
      retireF7SceneResources(*s,true,true);
     }
    }
   }
   if(receipt.seen)std::fprintf(logFile,
    "LDGF_F7_STAGE_PAIR schema=1 device=%u generation=%u stage_uid=%u present_uid=%u source_epoch=%u source_serial=%llu ordered=%u backend_ok=%u stage_complete=%u present_complete=%u same_color=%u same_depth=%u same_extent=%u same_formats=%u stage_authenticated=0 world_verified=0 prehud_verified=0 depth_pixels_verified=0 gpu_lease=0 sdk_dispatch=0\n",
    s->id,receipt.hostGeneration,receipt.stageUid,receipt.presentUid,
    receipt.producerEpoch,static_cast<unsigned long long>(receipt.producerSerial),
    unsigned(receipt.ordered),unsigned(receipt.backendOk),
    unsigned(receipt.stageComplete),unsigned(receipt.presentComplete),
    unsigned(receipt.sameColor),unsigned(receipt.sameDepth),
    unsigned(receipt.sameExtent),unsigned(receipt.sameFormats));
  }
  if(liveBindingPilot){
   const auto receipt=s->liveBinding.after(
     s->generation,s->view,e->uid,e->result==S_OK&&ordered);
   if(receipt.sampled){
    std::fprintf(logFile,
     "LDGF_LIVE_BINDING schema=1 device=%u generation=%u view=%u camera_uid=%u present_uid=%u ordered=%u backend_ok=%u camera_color=%u camera_depth=%u present_color=%u present_depth=%u complete=%u same_color=%u same_depth=%u same_extent=%u same_formats=%u same_layouts=%u camera_authenticated=0 world_verified=0 prehud_verified=0 depth_pixels_verified=0 gpu_lease=0 sdk_dispatch=0\n",
     s->id,receipt.generation,receipt.view,receipt.cameraUid,
     receipt.presentUid,unsigned(receipt.ordered),unsigned(receipt.backendOk),
     unsigned(receipt.cameraColor),unsigned(receipt.cameraDepth),
     unsigned(receipt.presentColor),unsigned(receipt.presentDepth),
     unsigned(receipt.complete),unsigned(receipt.sameColor),
     unsigned(receipt.sameDepth),unsigned(receipt.sameExtent),
     unsigned(receipt.sameFormats),unsigned(receipt.sameLayouts));
    std::fflush(logFile);
   }
  }
#endif
#if defined(LDGF_HOST_WIRE_PRESENT)
  if(wirePresentPilot){
   if(s->wireSeen<0xffffffffu)++s->wireSeen;
   if(!ordered&&s->wireUnpaired<0xffffffffu)++s->wireUnpaired;
   if(s->wireLogged<64){
    ++s->wireLogged;
    std::fprintf(logFile,
     "LDGF_HOST_WIRE_PRESENT schema=1 origin=host_dispatch device=%u host_generation=%u uid=%u ordinal=%u paired=%u backend_hr=%u native_gpu_executed=0 world_verified=0 prehud_verified=0 depth_pixels_verified=0 sdk_dispatch=0\n",
     s->id,s->generation,e->uid,s->wireLogged,unsigned(ordered),
     static_cast<uint32_t>(e->result));
    std::fflush(logFile);
   }
  }
#endif
#if defined(LDGF_HOST_FSR_WORLD_PHASE_AUDIT)
  if(worldPhaseAuditPilot){
   const bool wasPending=s->phaseAudit.stage()==
      ldgf_world_phase_audit::Stage::PresentPending;
   const auto evidence=s->phaseAudit.afterPresent(
       e->uid,e->result==S_OK&&ordered);
   if(wasPending)std::fprintf(logFile,
    "LDGF_WORLD_PHASE_PRESENT device=%u host_generation=%u present_uid=%u host_view=%u producer=%llu producer_generation=%u producer_frame=%llu transport_ordered=%u producer_authenticated=0 world_render_verified=0 native_color=0 native_depth=0 sdk_dispatch=0\n",
    s->id,s->generation,e->uid,evidence.cameraView,
    static_cast<unsigned long long>(evidence.producer),
    evidence.producerGeneration,
    static_cast<unsigned long long>(evidence.frame),
    unsigned(evidence.transportOrdered));
  }
#endif
#if defined(LDGF_HOST_FSR_ASYNC_PRESENT)
  if(observedWarmupPilot&&!s->asyncDisabled&&!s->asyncWarmup.ready()){
   if(!s->asyncWarmup.after(e->uid,e->result==S_OK&&ordered)){
    s->asyncDisabled=true;
    std::fprintf(logFile,
      "LDGF_ASYNC_COLOR_REFUSED device=%u generation=%u reason=warmup_after_failed_or_unpaired sdk_dispatch=0\n",
      s->id,s->generation);
   }else{
    std::fprintf(logFile,
      "LDGF_ASYNC_COLOR_WARMUP device=%u generation=%u frame=%u physical_present=%u present_uid=%u observed=1 gpu_borrowed=0 sdk_dispatch=0\n",
      s->id,s->generation,s->asyncWarmup.successful(),
      s->frames+1u,e->uid);
   }
  }
  if(s->asyncPresent&&
     !s->asyncPresent->afterPresent(e->device,e->uid,e->result==S_OK&&ordered)){
   s->asyncDisabled=true;
   std::fprintf(logFile,
    "LDGF_ASYNC_COLOR_PRESENT_REFUSED device=%u generation=%u present_uid=%u hr=%08x ordered=%u sdk_dispatch=0\n",
    s->id,s->generation,e->uid,uint32_t(e->result),unsigned(ordered));
  }
  pollAsyncPresent(*s);
#endif
  if(!ordered)++s->orphan;
  s->before=false;
#if defined(LDGF_HOST_FSR_SOURCE_RECEIPT)
  const auto receipt=s->trialSource.after(e->uid,e->result==S_OK&&ordered);
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
  const auto cadence=s->trialCadence.observe(
     receipt.generation,receipt.view,receipt.presentUid,
     receipt.candidate&&e->result==S_OK&&ordered,
     ldgf_fsr_cadence::Clock::now());
  if(s->trialPendingValid){
    const bool admitted=receipt.candidate &&
      receipt.generation==s->trialPending.generation &&
      receipt.view==s->trialPending.view &&
      receipt.cameraUid==s->trialPending.uid;
    if(admitted){
      const auto state=s->trialPair.accept(s->trialPending);
      std::fprintf(logFile,
       "LDGF_FSR_GPU_PAIR device=%u generation=%u view=%u present_uid=%u state=%u private_copies=%u source_qualified=0 motion_converted=0 sdk_dispatch=0\n",
       s->id,s->generation,receipt.view,receipt.presentUid,
       unsigned(state),s->trialSnapshotAttempts);
      if(state==ldgf_fsr_pair::Result::First){
       // Fenced local GPU copies are not a certified main-world/UI source.
       // Seed the source receipt stream without attributing engine authority.
       ldgf_fsr_lease::Evidence first{};
       first.generation=s->generation;
       first.view=receipt.view;
       first.presentTicket=receipt.presentUid;
       if(s->trialSnapshot){
        const auto owned=s->trialSnapshot->resources();
        first.deviceIdentity=static_cast<uint64_t>(
         reinterpret_cast<uintptr_t>(owned.device));
        first.queueIdentity=static_cast<uint64_t>(
         reinterpret_cast<uintptr_t>(owned.queue));
        if(owned.complete)first.passed|=ldgf_fsr_lease::SameDevice;
       }
       if(s->trialPending.sourceRestored&&s->trialPending.copyFenceCompleted)
        first.passed|=ldgf_fsr_lease::FencedCopies;
       const auto seed=s->trialStream.observe(first);
       std::fprintf(logFile,
        "LDGF_FSR_STREAM generation=%u view=%u present_uid=%u state=%u prior_missing=%03x current_missing=%03x sdk_eligible=0 sdk_dispatch=0\n",
        s->generation,receipt.view,receipt.presentUid,
        unsigned(seed.state),seed.previousMissing,seed.currentMissing);
       std::memcpy(s->trialPreviousClip,s->trialPendingClip,
                   sizeof(s->trialPreviousClip));
      }else if(state==ldgf_fsr_pair::Result::Adjacent){
       // Inputs are PRIVATE GPU copies, already fenced and restored.
       // This executes real R32F/RG32F compute but NOT official FSR3.
       try{
        ldgf_depth::require(s->trialPreviousSnapshot&&s->trialSnapshot&&
                            s->trialPreviousPresentColor&&s->trialPresentColor,
                            "FSR input scene/present color owners missing");
        s->trialConverter=new ldgf_fsr_convert::Converter;
        auto converted=s->trialConverter->run(e->device,
          s->trialPreviousSnapshot->resources(),
          s->trialSnapshot->resources(),
          s->trialPresentColor->resources(),
          s->trialPreviousClip,s->trialPendingClip);
        std::fprintf(logFile,
         "LDGF_FSR_GPU_CONVERT generation=%u view=%u depth_format=%u motion_format=%u extent=%u,%u fence_complete=%u history=%u authoritative_scene=0 sdk_dispatch=0\n",
         s->generation,receipt.view,unsigned(converted.depthFormat),
         unsigned(converted.motionFormat),converted.width,converted.height,
         unsigned(converted.shaderCompleted),unsigned(converted.historyUsed));
        const auto handoff=ldgf_fsr_stage::examine(
         s->trialPreviousSnapshot->resources(),s->trialSnapshot->resources(),
         s->trialPreviousPresentColor->resources(),s->trialPresentColor->resources(),
         s->trialConverter->outputs(),receipt.presentUid,s->generation,
         s->trialPreviousClip,s->trialPendingClip,
         cadence.milliseconds);
        std::fprintf(logFile,
         "LDGF_FSR_HANDOFF generation=%u view=%u present_uid=%u frame_ms=%.3f cadence_ok=%u layouts_ok=%u output_writable=%u known=%03x missing=%03x semantic_uncertified=%03x neutral_near_disabled=%u same_device=%u conversion_fenced=%u projected=%u sdk_ready=%u sdk_dispatch=0\n",
         s->generation,receipt.view,receipt.presentUid,
         double(handoff.frame.frameTimeMs),unsigned(handoff.measuredCadence),
         unsigned(handoff.sourceLayoutsVerified),unsigned(handoff.outputWritable),
         handoff.known,handoff.missing,handoff.semanticUncertified,
         unsigned(handoff.nearProtectionDisabled),unsigned(handoff.sameDevice),
         unsigned(handoff.conversionFenced),unsigned(handoff.projection),
         unsigned(handoff.sdkReady()));
        // The image count is NOT an SDK input lease. Only independently
        // observed facts enter this bitmask; no inferred world/HUD phase,
        // borrowed-image transition or pinned consumer lifetime is claimed.
        ldgf_fsr_lease::Admission leaseGate;
        ldgf_fsr_lease::Evidence lease{};
        lease.generation=s->generation;
        lease.view=receipt.view;
        lease.presentTicket=receipt.presentUid;
        const auto snapshotOwner=s->trialSnapshot->resources();
        lease.deviceIdentity=static_cast<uint64_t>(
          reinterpret_cast<uintptr_t>(snapshotOwner.device));
        lease.queueIdentity=static_cast<uint64_t>(
          reinterpret_cast<uintptr_t>(snapshotOwner.queue));
        if(handoff.sameDevice)lease.passed|=ldgf_fsr_lease::SameDevice|
                                                 ldgf_fsr_lease::UniqueImages;
        if(handoff.conversionFenced)lease.passed|=ldgf_fsr_lease::FencedCopies;
        if(handoff.sourceLayoutsVerified)
          lease.passed|=ldgf_fsr_lease::CorrectSourceLayouts;
        if(handoff.outputWritable)
          lease.passed|=ldgf_fsr_lease::OutputWritable;
        if(state==ldgf_fsr_pair::Result::Adjacent)
          lease.passed|=ldgf_fsr_lease::MonotonicPresent;
        const uint32_t blockers=leaseGate.missing(lease);
        // A consecutive ticket is only an observation; its preceding
        // frame must independently meet ALL SDK source/lifetime proofs.
        const auto stream=s->trialStream.observe(lease);
        std::fprintf(logFile,
         "LDGF_FSR_STREAM generation=%u view=%u present_uid=%u state=%u prior_missing=%03x current_missing=%03x sdk_eligible=%u sdk_dispatch=0\n",
         s->generation,receipt.view,receipt.presentUid,
         unsigned(stream.state),stream.previousMissing,
         stream.currentMissing,unsigned(stream.sdkEligible()));
        std::fprintf(logFile,
          "LDGF_FSR_RECORD_PREFLIGHT generation=%u view=%u blockers=%03x eligible=%u sdk_recorded=0 sdk_dispatch=0\n",
          s->generation,receipt.view,blockers,
          unsigned(leaseGate.inspect(lease)==ldgf_fsr_lease::Decision::Eligible));
        // Distinct manual opt-in. This tests SDK context creation only;
        // no trialDispatch, no command buffer, and no generated Present.
        if(handoff.sameDevice&&!s->trialContextAttempted&&
           ldgf_fsr_context::requested()){
          s->trialContextAttempted=true;
          const auto owner=s->trialSnapshot->resources();
          const auto init=ldgf_fsr_context::once(owner.device,owner.physical,
                                                  handoff.frame.width,
                                                  handoff.frame.height);
          std::fprintf(logFile,
           "LDGF_FSR_SDK_CONTEXT device=%u generation=%u dll=%u legacy_abi=%u trial_abi=%u create=%u destroy=%u detail=%s sdk_dispatch=0 present_override=0\n",
           s->id,s->generation,unsigned(init.dllLoaded),
           unsigned(init.legacyAbi),unsigned(init.trialAbi),
           unsigned(init.created),unsigned(init.destroyed),init.detail);
          // Explicit additional opt-in: prove only an EMPTY command buffer
          // can be submitted and fence-retired on this same DXVK queue.
          // SDK context has already been destroyed; there is no dispatch.
          if(init.created&&init.destroyed&&
             ldgf_fsr_submit::requested()){
           ldgf_fsr_submit::EmptyQueueProbe probe;
           auto proof=probe.run(e->device,owner.device,owner.physical,
                                owner.queue,owner.family);
           std::fprintf(logFile,
            "LDGF_FSR_EMPTY_SUBMIT device=%u generation=%u recorded=%u submitted=%u fenced=%u retired=%u reason=%s sdk_recorded=0 sdk_dispatch=0 present_override=0\n",
            s->id,s->generation,unsigned(proof.recorded),
            unsigned(proof.submitted),unsigned(proof.fenceComplete),
            unsigned(proof.retired),proof.reason);
          }
        }
       }catch(const std::exception& err){
        std::fprintf(logFile,
         "LDGF_FSR_GPU_CONVERT_REFUSED generation=%u view=%u reason=%s sdk_dispatch=0\n",
         s->generation,receipt.view,err.what());
        retireTrialSnapshot(*s);
       }catch(...){
        std::fprintf(logFile,
         "LDGF_FSR_GPU_CONVERT_REFUSED generation=%u view=%u reason=unknown sdk_dispatch=0\n",
         s->generation,receipt.view);
        retireTrialSnapshot(*s);
       }
      }else{
       s->trialSnapshotAttempts=2;retireTrialSnapshot(*s);
      }
    }else{
      s->trialSnapshotAttempts=2;
      retireTrialSnapshot(*s);
      std::fprintf(logFile,
       "LDGF_FSR_GPU_PAIR_REFUSED device=%u generation=%u uid=%u reason=unmatched_present source_qualified=0\n",
       s->id,s->generation,e->uid);
    }
    s->trialPendingValid=false;
  }
#endif
  if(receipt.candidate&&logFile)
   std::fprintf(logFile,"LDGF_FSR_RECEIPT generation=%u view=%u camera_uid=%u present_uid=%u extent=%u,%u observed_phase=1 gpu_inputs=0 world_depth_certified=0 source_qualified=0 sdk_dispatch=0\n",
     receipt.generation,receipt.view,receipt.cameraUid,receipt.presentUid,
     receipt.width,receipt.height);
#endif
  if(e->result==S_OK)++s->frames;
  if(e->result==S_OK&&ordered){
   ldgf_host_pose::Summary pairs{};
   if(s->currentPose.count&&s->currentPose.view==s->view&&s->poseSince&&
      s->observedViews.verifiedPoseAssociated(s->view)){
    ldgf_host_pose::Tracks tracks{};
    ldgf_host_pose::Sparse sparse;
    if(c40Field)tracks.sparse=&sparse;
    if(cached48){tracks=cachedTracks48;pairs=cachedSummary48;}
    else pairs=ldgf_host_pose::pairs(s->currentPose,s->previousPose,s->frames,
       s->cameraSince==1?&s->trackCamera:nullptr,&s->oldTrackCamera,&tracks);
    if(pairs.pairs&&(++s->poseChecks<=12||s->poseChecks%128==0))
     std::fprintf(logFile,"LDGF_C38_POSE view=%u pairs=%u cameras=%u now_view=%u previous_view=%u projected=%u moving=%u peak_px=%.4f mesh=0 depth_verified=0\n",
       s->view,pairs.pairs,s->cameraSince,s->trackCamera.view,s->oldTrackCamera.view,
       tracks.projected,tracks.moving,double(tracks.peakPixels));
    if(c40Field&&pairs.pairs&&(s->poseChecks<=12||s->poseChecks%128==0))
     std::fprintf(logFile,"LDGF_C40_SPARSE view=%u frame=%u count=%u dropped=%u width=%u height=%u cpu_packet=1 depth_verified=0 submit=0\n",
       s->view,s->frames,tracks.sparse->count,tracks.sparse->dropped,s->trackCamera.width,s->trackCamera.height);
    if(tracks.projected&&(s->poseChecks<=12||s->poseChecks%128==0))
     std::fprintf(logFile,"LDGF_C39_MODEL view=%u frame=%u points=%u dx_px=%.4f dy_px=%.4f peak_model_px=%.4f depth_verified=0 raster=0 submit=0\n",
       s->view,s->frames,tracks.residuals,double(tracks.modelDx),double(tracks.modelDy),double(tracks.peakModel));
    if(tracks.projected&&(s->poseChecks<=12||s->frames%128==0))
     std::fprintf(logFile,"LDGF_C31_BONES view=%u frame=%u projected=%u moving=%u peak_px=%.4f mesh_coverage=0 depth_verified=0\n",
       s->view,s->frames,tracks.projected,tracks.moving,double(tracks.peakPixels));
    if(pairs.pairs&&(!c48::enabled||s->poseChecks<=12||s->poseChecks%128==0))std::fprintf(logFile,"LDGF_POSE_PAIRS view=%u frame=%u pairs=%u bones=%u moving_pairs=%u raw_handle_witness=1 certified=0\n",s->view,s->frames,pairs.pairs,pairs.bones,pairs.moving);
    if(pairs.pairs){
     // Geometry ownership, actual Source draw phase, depth pixels and Vulkan
     // queue/lifetime are all unverified. Never advertise the diagnostic
     // pose pair as a GPU motion raster input.
     ldgf::motion_admission::Evidence evidence{};
     evidence.associatedPose=true;
     evidence.temporalPair=true;
     const auto missing=ldgf::motion_admission::missing(evidence);
     std::fprintf(logFile,
       "LDGF_MOTION_ADMISSION view=%u frame=%u pairs=%u missing=0x%03x gpu_raster=0 fsr_dispatch=0\n",
       s->view,s->frames,pairs.pairs,missing);
    }
    s->currentPose.frame=s->frames;s->previousPose=s->currentPose;s->currentPose.clear();
   }else{s->currentPose.clear();s->previousPose.clear();}
   const auto& g=s->gpuHistory;
   if(g.view&&g.frame==s->frames&&g.view==s->view&&s->cameraSince){
    ++s->gpuAccepted;
    std::fprintf(logFile,"LDGF_CORE_ACCEPT device=%u generation=%u burst=%u view=%u frame=%u capture_uid=%u present_uid=%u temporal=%u view_delta=%.9g clip_delta=%.9g pose_pairs=%u paired_bones=%u moving_pose_pairs=%u raw_handle_witness_pairs=%u camera_only=1 certified=0\n",
     s->id,s->generation,s->gpuBursts,g.view,g.frame,g.uid,e->uid,unsigned(g.temporal),double(g.viewDelta),double(g.clipDelta),pairs.pairs,pairs.bones,pairs.moving,pairs.pairs);
   }else if(g.view){
    // An accepted Present without this exact capture cannot promote history.
    s->gpuHistory={};
   }
  }else{clearHistory(*s);}
  if(s->gpuAttempts>=MaxAttempts)retireGpu(*s);
  else if(s->gpuBurstAttempts>=BurstFrames||(s->gpuBase&&s->view>=s->gpuBase&&s->view-s->gpuBase>=BurstFrames-1))s->gpuHistory={};
  if((!c48::enabled&&(s->cameraSince||s->poseSince))||s->frames<=3||(s->frames%120)==0||e->result!=S_OK)
   report("present",*s,e->uid,e->result);
  s->studioDraw.reset();
  s->oldTrackCamera=e->result==S_OK&&ordered&&s->cameraSince==1?s->trackCamera:ldgf_bridge::Camera{};
  if(c49::enabled)s->flow49.trace(logFile,s->generation,e->uid,s->pace43.begin,s->pace43.after44,c43::now(),ordered&&e->result==S_OK);
  if(c43::enabled)s->pace43.finish(c43::now(),ordered&&e->result==S_OK,s->generation,logFile);
  s->cameraSince=s->poseSince=0;break;
 }
 default:break;
 }
}
void inspectDepth(State& s,IDirect3DDevice9* device){
 // Metadata only, at actual ordered Host camera marker, not world-depth certification.
 s.depthOk=s.depthWidth=s.depthHeight=s.depthFormat=0;
 IDirect3DSurface9* depth=nullptr;
 if(SUCCEEDED(device->GetDepthStencilSurface(&depth))&&depth){
  D3DSURFACE_DESC d{};
  if(SUCCEEDED(depth->GetDesc(&d))){s.depthOk=1;s.depthWidth=d.Width;s.depthHeight=d.Height;s.depthFormat=uint32_t(d.Format);}
  depth->Release();
 }
}
// Read-only preflight. Only failures before allocation/transition/submission
// can be skipped. Any failure inside Probe::run still disables GPU diagnostics.
struct DepthCandidate {
 VkImage image{};
 VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
 VkImageLayout layout=VK_IMAGE_LAYOUT_UNDEFINED;
};
const char* preflight(IDirect3DSurface9* ds,uint32_t w,uint32_t h,DepthCandidate& out){
 ldgf_depth::Ref<ID3D9VkInteropTexture> tex;
 if(FAILED(ds->QueryInterface(__uuidof(ID3D9VkInteropTexture),reinterpret_cast<void**>(tex.put())))||!tex.p)return "texture_interop";
 if(FAILED(tex->GetVulkanImageInfo(&out.image,&out.layout,&out.info))||!out.image)return "native_image";
 const auto& ci=out.info;
 if(ci.extent.width!=w||ci.extent.height!=h||ci.extent.depth!=1)return "extent";
 if(ci.imageType!=VK_IMAGE_TYPE_2D||ci.mipLevels!=1||ci.arrayLayers!=1)return "image_shape";
 if(ci.samples!=VK_SAMPLE_COUNT_1_BIT)return "samples";
 if(!(ci.usage&VK_IMAGE_USAGE_TRANSFER_SRC_BIT))return "transfer_src_usage";
 if(out.layout==VK_IMAGE_LAYOUT_UNDEFINED)return "undefined_layout";
 if(ci.format!=VK_FORMAT_D24_UNORM_S8_UINT&&ci.format!=VK_FORMAT_D32_SFLOAT_S8_UINT&&ci.format!=VK_FORMAT_D32_SFLOAT)return "format";
 return nullptr;
}
void skipCandidate(State& s,const ldgf_bridge::Camera& c,uint32_t uid,const char* why,const DepthCandidate& d=DepthCandidate{}){
 ++s.gpuSkipped;
 std::fprintf(logFile,"LDGF_GPU_SKIP device=%u generation=%u burst=%u uid=%u view=%u phase=%u,%u,%08x reason=%s d3d_extent=%u,%u vk_extent=%u,%u,%u vk_type=%u vk_samples=%u vk_mips=%u vk_layers=%u vk_usage=%08x vk_layout=%u vk_format=%u\n",
  s.id,s.generation,s.gpuBursts,uid,c.view,c.kind,c.call,c.flags,why,s.depthWidth,s.depthHeight,d.info.extent.width,d.info.extent.height,d.info.extent.depth,unsigned(d.info.imageType),unsigned(d.info.samples),d.info.mipLevels,d.info.arrayLayers,unsigned(d.info.usage),unsigned(d.layout),unsigned(d.info.format));
}
// Existing later camera markers only, same source image, viewport, camera and
// view. Compare contents on GPU without overwriting early/previous history.
// A later marker is not automatically final world depth.
// Fixed previously observed candidate phase; no statistical depth certification.
void gpuProbe(State& s,const ldgf_bridge::Camera& c,IDirect3DDevice9* device,uint32_t uid){
 if(!syncDepthPilot)return;
 // Previously observed Studio candidate, not an authoritative render boundary.
 if(s.gpuDisabled||s.gpuAttempts>=MaxAttempts||!samePhase(c.kind,c.call,c.flags,2,1,1))return;
 const bool newBurst=!inBurst(c.view,s.gpuBase);
 if(newBurst){
  if(s.gpuBursts>=MaxBursts)return;
  s.gpuHistory={};s.gpuBase=c.view;++s.gpuBursts;
  s.gpuBurstAttempts=s.gpuPhaseKind=s.gpuPhaseCall=s.gpuPhaseFlags=s.gpuChecks=s.gpuLastAttemptView=s.gpuViewAttempts=0;
  std::fprintf(logFile,"LDGF_GPU_BURST device=%u generation=%u burst=%u base_view=%u phase=dynamic max_attempts=%u\n",s.id,s.generation,s.gpuBursts,c.view,BurstFrames);
 }
 if(s.gpuBurstAttempts>=BurstFrames||s.gpuChecks>=MaxChecksPerBurst)return;
 const bool locked=s.gpuPhaseCall!=0;
 if(locked&&!samePhase(c.kind,c.call,c.flags,s.gpuPhaseKind,s.gpuPhaseCall,s.gpuPhaseFlags))return;
 if(s.gpuLastAttemptView!=c.view){s.gpuLastAttemptView=c.view;s.gpuViewAttempts=0;}
 if(s.gpuViewAttempts>=(locked?1u:MaxGpuAttemptsPerView)||s.gpuHistory.view==c.view)return;
 ++s.gpuChecks;
 if(!s.depthOk||s.depthWidth!=c.width||s.depthHeight!=c.height||c.width>4096||c.height>4096){
  skipCandidate(s,c,uid,"d3d_extent_or_missing");return;
 }
 D3DVIEWPORT9 vp{};
 if(FAILED(device->GetViewport(&vp))||vp.X||vp.Y||vp.Width!=c.width||vp.Height!=c.height||vp.MinZ!=0.f||vp.MaxZ!=1.f){
  skipCandidate(s,c,uid,"viewport");return;
 }
 ldgf_depth::Ref<IDirect3DSurface9> ds;
 if(FAILED(device->GetDepthStencilSurface(ds.put()))||!ds.p){skipCandidate(s,c,uid,"surface");return;}
 DepthCandidate candidate{};
 if(const char* reason=preflight(ds.p,c.width,c.height,candidate)){skipCandidate(s,c,uid,reason,candidate);return;}
 auto& old=s.gpuHistory;
 if(s.gpu&&!s.gpu->compatible(c.width,c.height,candidate.info.format))retireGpu(s);
 ++s.gpuAttempts;++s.gpuBurstAttempts;++s.gpuViewAttempts;
 ldgf_depth::Push push{};float projectionDelta=0,viewDelta=0,clipDelta=0;const char* history="first";
 if(old.view)for(unsigned i=0;i<16;++i){
  const float vd=std::abs(c.worldView[i]-old.worldView[i]),cd=std::abs(c.clip[i]-old.clip[i]);
  if(vd>viewDelta)viewDelta=vd;if(cd>clipDelta)clipDelta=cd;
 }
 if(old.view){
  if(old.view+1!=c.view||old.frame!=s.frames)history="discontinuous";
  else if(old.sourceImage!=candidate.image)history="source_changed";
  else if(!ldgf_depth::projectionCompatible(c.clip,c.worldView,old.clip,old.worldView,projectionDelta))history="projection_changed";
  else if(ldgf_depth::transform(c.clip,old.clip,push.rows)){push.flags[0]=1;history="adjacent";}
  else history="invalid_matrix";
 }
 try{
  const auto begin=std::chrono::steady_clock::now();
  if(!s.gpu)s.gpu=new ldgf_depth::Probe;
  const auto result=s.gpu->run(device,ds.p,c.width,c.height,push);
  const double probeMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
  ++s.gpuCompleted;
  std::fprintf(logFile,"LDGF_DEPTH_TIMING view=%u burst=%u source_wait_ms=%.3f submit_fence_ms=%.3f restore_wait_ms=%.3f total_ms=%.3f\n",c.view,s.gpuBursts,result.sourceMs,result.submitMs,result.restoreMs,probeMs);
  std::fprintf(logFile,"LDGF_DEPTH_SPLIT view=%u burst=%u copy_wait_ms=%.3f copy_gpu_ms=%.3f private_wait_ms=%.3f private_gpu_ms=%.3f async=0\n",c.view,s.gpuBursts,result.copyWaitMs,result.copyGpuMs,result.computeWaitMs,result.computeGpuMs);
  std::fprintf(logFile,"LDGF_CORE view=%u frame=%u uid=%u burst=%u extent=%u,%u vk_format=%u history=%u history_reason=%s projection_delta=%.9g view_delta=%.9g clip_delta=%.9g depth_content_verified=0 stats=0\n",c.view,s.frames+1,uid,s.gpuBursts,result.width,result.height,result.format,unsigned(result.history),history,double(projectionDelta),double(viewDelta),double(clipDelta));
  if(!locked){
   s.gpuPhaseKind=c.kind;s.gpuPhaseCall=c.call;s.gpuPhaseFlags=c.flags;
   std::fprintf(logFile,"LDGF_GPU_PHASE device=%u generation=%u burst=%u view=%u kind=%u call=%u flags=%08x selected=1 world_depth_verified=0\n",s.id,s.generation,s.gpuBursts,c.view,c.kind,c.call,c.flags);
  }
  if(result.history)std::memcpy(old.priorClip,old.clip,64);
  old.view=c.view;old.frame=s.frames+1;old.width=c.width;old.height=c.height;old.format=result.format;old.kind=c.kind;old.call=c.call;old.flags=c.flags;old.uid=uid;
  old.sourceImage=candidate.image;old.temporal=result.history;old.viewDelta=viewDelta;old.clipDelta=clipDelta;
  std::memcpy(old.clip,c.clip,64);std::memcpy(old.worldView,c.worldView,64);
 }catch(const std::exception& e){
  std::fprintf(logFile,"LDGF_GPU_REFUSED uid=%u view=%u reason=%s fatal=1\n",uid,c.view,e.what());s.gpuDisabled=true;retireGpu(s);
 }catch(...){std::fprintf(logFile,"LDGF_GPU_REFUSED uid=%u view=%u reason=unknown fatal=1\n",uid,c.view);s.gpuDisabled=true;retireGpu(s);}
 std::fflush(logFile);
}

bool openLog(){
 wchar_t path[32768]{};
 DWORD n=GetModuleFileNameW(module,path,32768);
 if(!n||n>=32768)return false;
 wchar_t* tail=wcsrchr(path,L'\\');
 if(!tail||wcscpy_s(tail+1,32768-static_cast<size_t>(tail+1-path),L"LDGFHost.log"))return false;
 if(_wfopen_s(&logFile,path,L"w")||!logFile)return false;
 ldgf_c18::begin(logFile,module,"host");
#if defined(LDGF_HOST_WIRE_PRESENT)
 wirePresentPilot=requestedWirePresentPilot();
 std::fprintf(logFile,
  "LDGF_HOST_WIRE_CONFIG schema=1 compiled=1 enabled=%u max_samples=64 native_gpu_executed=0 world_verified=0 prehud_verified=0 depth_pixels_verified=0 sdk_dispatch=0\n",
  unsigned(wirePresentPilot));
#endif
 syncDepthPilot=requestedSyncDepthPilot();
#if defined(LDGF_HOST_FSR_ASYNC_PRESENT)
 asyncPresentPilot=requestedAsyncPresentPilot()&&!syncDepthPilot;
 markerRetirePilot=asyncPresentPilot&&requestedMarkerRetirePilot();
 fastMarkerPilot=markerRetirePilot&&requestedFastMarkerPilot();
 observedWarmupPilot=asyncPresentPilot&&requestedObservedWarmupPilot();
 std::fprintf(logFile,
  "LDGF_ASYNC_COLOR_CONFIG compiled=1 enabled=%u slots=3 max_observations=24 sync_depth=%u marker_retire=%u fast_marker=%u observed_warmup=%u sdk_dispatch=0\n",
  unsigned(asyncPresentPilot),unsigned(syncDepthPilot),
  unsigned(markerRetirePilot),unsigned(fastMarkerPilot),
  observedWarmupPilot?ldgf_fsr_observed_warmup::Count:0u);
#endif
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
 gpuSnapshotPilot=requestedGpuSnapshotPilot()&&!syncDepthPilot;
#endif
#if defined(LDGF_HOST_FSR_WORLD_PHASE_AUDIT)
 worldPhaseAuditPilot=requestedWorldPhaseAudit()&&!syncDepthPilot;
 std::fprintf(logFile,
  "LDGF_WORLD_PHASE_CONFIG compiled=1 enabled=%u world_render_verified=0 native_color=0 native_depth=0 sdk_dispatch=0\n",
  unsigned(worldPhaseAuditPilot));
#endif
#if defined(LDGF_HOST_FSR_PHASE_SURFACE)
 phaseSurfacePilot=worldPhaseAuditPilot&&
    requestedPhaseSurfacePilot();
 liveBindingPilot=requestedLiveBindingPilot()&&!syncDepthPilot;
 f7StagePilot=requestedF7StagePilot()&&!syncDepthPilot;
 f7ContinuousWire=f7StagePilot&&requestedF7ContinuousWire();
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
 f7AsyncGpuPilot=f7ContinuousWire&&requestedF7AsyncGpuPilot()&&
    !gpuSnapshotPilot;
 f7StreamConvertPilot=f7AsyncGpuPilot&&requestedF7StreamConvertPilot();
 f7ClonePilot=f7StreamConvertPilot&&requestedF7StreamConvertPilot(L"F7AsteriaClone");
 f7EarlyConvertPilot=f7StreamConvertPilot&&
    requestedF7StreamConvertPilot(L"F7EarlyConvert");
 f7TicketPilot=(f7ClonePilot||f7EarlyConvertPilot)&&
    requestedF7StreamConvertPilot(L"F7AsteriaObserveTicket");
 f7EarlyConvertPilot=f7EarlyConvertPilot&&f7TicketPilot;
 f7GpuOrderedPilot=f7EarlyConvertPilot&&
    requestedF7StreamConvertPilot(L"F7GpuOrderedFast");
 // Separate default-OFF opt-in; ordinary F7 behavior remains untouched.
 f7EarlyQueuedClonePilot=f7GpuOrderedPilot&&f7ClonePilot&&
    requestedF7StreamConvertPilot(L"F7EarlyQueuedClone");
 // Additional independent opt-in. The pinned Asteria Layer accepts ONE
 // registered Provider, shared with its V1 TicketObserver.
 f7NativeV2SessionPilot=f7EarlyQueuedClonePilot&&
    requestedF7StreamConvertPilot(L"F7NativeV2Session");
 f7PreHudPilot=f7ContinuousWire&&
    requestedF7StreamConvertPilot(L"F7PreHudCapture");
 ldgf_c16::open(requestedF7StreamConvertPilot(L"C16RegionEvidence"));
 std::fprintf(logFile,"LDGF_C19_MAILBOX enabled=%u\n",unsigned(ldgf_c16::enabled));
 std::fflush(logFile);
 f7ColorTicketPilot=f7PreHudPilot&&
    requestedF7StreamConvertPilot(L"F7C03TicketBind");
#if defined(LDGF_HOST_C03_SHADOW_DRAW)
 f7ShadowPilot=f7PreHudPilot&&
    requestedF7StreamConvertPilot(L"F7ShadowDraw");
#else
 f7ShadowPilot=false;
#endif
#if defined(LDGF_HOST_C03_SHADOW_ALPHA_JOIN)
 f7ShadowAlphaJoinPilot=f7ShadowPilot&&
    requestedF7StreamConvertPilot(L"F7ShadowAlphaJoin");
#else
 f7ShadowAlphaJoinPilot=false;
#endif
 f7ReplayTiles=f7ShadowAlphaJoinPilot&&requestedF7StreamConvertPilot(L"C27ReplayTiles");
 f7PrivateJoin=f7ShadowAlphaJoinPilot&&f7ClonePilot&&f7ColorTicketPilot&&requestedF7StreamConvertPilot(L"C34PrivateJoin");
 f7DisplayResidualPilot=f7PreHudPilot&&
    requestedF7StreamConvertPilot(L"F7DisplayResidual");
#if !defined(LDGF_HOST_C03_DISPLAY_GPU)
 f7DisplayResidualPilot=false; // ordinary Host has no embedded SPIR-V
#endif
 // Separate bounded evidence path. Only the legacy mode installs replay hooks.
 c41Frames=requestedF7StreamConvertPilot(L"C41FrameEvidence")&&
     f7DisplayResidualPilot&&!f7ShadowPilot&&!f7ShadowAlphaJoinPilot&&
     !ldgf_c16::enabled&&requestedF7StreamConvertPilot(L"C36Field");
 std::fprintf(logFile,"LDGF_C41_CONFIG enabled=%u host_draw_replay=%u residual=%u limit=32 generated_present=0\n",
   unsigned(c41Frames),unsigned(f7ShadowPilot),unsigned(f7DisplayResidualPilot));
#ifdef LDGF_C42_READER
 c42Enabled=c41Frames&&requestedF7StreamConvertPilot(L"C42PrivateReader");
 c43::enabled=c42Enabled&&f7EarlyQueuedClonePilot&&requestedF7StreamConvertPilot(L"C43Pace");
 c42::motion44=c43::bounded44=c43::enabled&&requestedF7StreamConvertPilot(L"C44Motion");
 c45Field=c42::expand45=c43::bounded44&&requestedF7StreamConvertPilot(L"C45Field");
 c46::enabled=c45Field&&requestedF7StreamConvertPilot(L"C46Capture");
 c47::enabled=c46::enabled&&requestedF7StreamConvertPilot(L"C47Join");
 c48::enabled=c47::enabled&&requestedF7StreamConvertPilot(L"C48Evidence");
 c49::enabled=c48::enabled&&requestedF7StreamConvertPilot(L"C49EarlyGrid");
 c50::enabled=c49::enabled&&requestedF7StreamConvertPilot(L"C50Pair");
 std::fprintf(logFile,"LDGF_C50_CONFIG enabled=%u budget=8 sdk=0 submit=0\n",unsigned(c50::enabled));
 std::fprintf(logFile,"LDGF_C49_CONFIG enabled=%u budget=8 submit=0\n",unsigned(c49::enabled));
 std::fprintf(logFile,"LDGF_C48_CONFIG enabled=%u pixels=576 submit=0\n",unsigned(c48::enabled));
 std::fprintf(logFile,"LDGF_C47_CONFIG enabled=%u private_inputs=4 submit=0\n",unsigned(c47::enabled));
 std::fprintf(logFile,"LDGF_C46_CONFIG enabled=%u burst=3 color_abba=1 submit=0\n",unsigned(c46::enabled));
 std::fprintf(logFile,"LDGF_C45_CONFIG enabled=%u taps=5 hud_burst=8 submit=0\n",unsigned(c45Field));
 if(c43::bounded44)std::fprintf(logFile,"LDGF_C44_CONFIG enabled=1 clone_cap_sources=160 private_motion=1 generated_present=0\n");
 else std::fprintf(logFile,"LDGF_C43_CONFIG enabled=%u warm=160 settle=32 samples=384 mode=ABBA tail=off generated_present=0\n",unsigned(c43::enabled));
 std::fprintf(logFile,"LDGF_C42_CONFIG enabled=%u budget=12 layer_submit=0 generated_present=0\n",unsigned(c42Enabled));
#endif
 const auto* bootStatus=c27_boot::prepare(module,requestedF7StreamConvertPilot(L"C27LayerAuto"),
      f7NativeV2SessionPilot&&f7ColorTicketPilot&&((f7ShadowPilot&&f7ShadowAlphaJoinPilot)||c41Frames));
 const bool field=!std::strcmp(bootStatus,"requested")&&requestedF7StreamConvertPilot(L"C36Field");
 std::fprintf(logFile,"LDGF_C36_START enabled=%u mode=native_session dispatch_authorized=0\n",unsigned(field));
 c38Field=field&&requestedF7StreamConvertPilot(L"C38Field");
 c39Field=c38Field&&requestedF7StreamConvertPilot(L"C39Field");
 c40Field=c39Field&&requestedF7StreamConvertPilot(L"C40Field");
 c36Enabled.store(field,std::memory_order_release);
 std::fprintf(logFile,"LDGF_C27_BOOT status=%s activation_proven=0 submit=0\n",bootStatus);
 std::fprintf(logFile,
  "LDGF_F7_STREAM_CONVERTER_CONFIG schema=1 enabled=%u source_slots=3 output_slots=3 camera_motion_certified=0 world_verified=0 hud_verified=0 native_present=0 sdk_dispatch=0\n",
  unsigned(f7StreamConvertPilot));
 std::fprintf(logFile,"LDGF_C01_CONFIG schema=1 clone=%u ticket_observer=%u\n",
     unsigned(f7ClonePilot),unsigned(f7TicketPilot));
 std::fprintf(logFile,
   "LDGF_C03_PRIVATE_CONVERT_CONFIG schema=1 enabled=%u exact_ticket_required=1 private_gpu_only=1 source_present_required=0 world_verified=0 ui_verified=0 sdk_dispatch=0 generated_present=0\n",
   unsigned(f7EarlyConvertPilot));
 std::fprintf(logFile,
    "LDGF_C03_GPU_ORDERED_CONFIG schema=1 enabled=%u same_queue_only=1 source_copy_fence_not_required=1 explicit_transfer_to_compute_barrier=1 private_gpu_only=1 native_present=0 sdk_dispatch=0\n",
    unsigned(f7GpuOrderedPilot));
 std::fprintf(logFile,
   "LDGF_C03_HOST_EARLY_CLONE_CONFIG enabled=%u source_before_present=1 real_vk_queue_submit=1 gpu_fenced_clone_required=1 native_layer_submit=0 generated_present=0\n",
   unsigned(f7EarlyQueuedClonePilot));
 std::fprintf(logFile,
   "LDGF_C03_NATIVE_V2_SINGLETON_CONFIG schema=1 enabled=%u one_native_registration=1 actual_layer_exports=1 no_duplicate_register=1 native_submit=0 generated_present=0\n",
   unsigned(f7NativeV2SessionPilot));
 std::fprintf(logFile,
   "LDGF_C03_COLOR_TICKET_CONFIG schema=1 enabled=%u source_before_present_only=1 exact_requery_required=1 native_submission=0 generated_present=0\n",
   unsigned(f7ColorTicketPilot));
 std::fprintf(logFile,
   "LDGF_C03_PREHUD_CONFIG schema=1 enabled=%u source_serial_required=1 host_d3d9_stretchrect=1 format=display_candidate boundary_certified=0 ui_certified=0 native_present=0 sdk_dispatch=0\n",
   unsigned(f7PreHudPilot));
 std::fprintf(logFile,
   "LDGF_C03_HOST_SHADOW_DRAW_CONFIG schema=1 enabled=%u four_actual_host_draw_detours=1 black_white_d3d9_rt=1 bounded_slots=3 exact_source_serial=1 query_idle_certified=0 feedback_certified=0 alpha_certified=0 sdk_dispatch=0 generated_present=0\n",
   unsigned(f7ShadowPilot));
 std::fprintf(logFile,
   "LDGF_C03_SHADOW_ALPHA_JOIN_CONFIG schema=1 enabled=%u real_shadow_copies=2 original_prehud_scene=1 native_gpu_images=3 source_copy_fences=4 independent_compute_fence=1 gpu_alpha_replay_proven=0 source_generated=0 alpha_authorized=0 native_present=0\n",
   unsigned(f7ShadowAlphaJoinPilot));
 std::fprintf(logFile,
   "LDGF_C03_DISPLAY_RESIDUAL_CONFIG schema=1 enabled=%u dual_d3d9_colors=1 private_vulkan_copy=1 private_compute_slots=3 changed_mask=1 signed_rgb_delta=1 ui_alpha_certified=0 native_layer_submit=0 generated_present=0\n",
   unsigned(f7DisplayResidualPilot));
 f7GpuSnapshotPilot=f7StagePilot&&!f7AsyncGpuPilot&&
    requestedF7GpuSnapshotPilot()&&!gpuSnapshotPilot;
 std::fprintf(logFile,
  "LDGF_F7_ASYNC_GPU_CONFIG schema=1 enabled=%u slots=3 depth_color=1 copy_blocking_wait=0 dxvk_return_marker=1 native_acquire=0 generated_present=0\n",
  unsigned(f7AsyncGpuPilot));
 f7DepthTemporalPilot=f7GpuSnapshotPilot&&requestedF7DepthTemporalPilot();
 f7CameraAuditPilot=f7DepthTemporalPilot&&requestedF7CameraAuditPilot();
 f7AdjacentMotionPilot=f7CameraAuditPilot&&requestedF7AdjacentMotionPilot();
  f7SceneGpuConvertPilot=f7AdjacentMotionPilot&&requestedF7SceneGpuConvertPilot();
  f7SceneSdkPilot=f7SceneGpuConvertPilot&&requestedF7SceneSdkPilot();
  std::fprintf(logFile,
   "LDGF_F7_SDK_CONFIG schema=1 compiled=1 enabled=%u scene_candidate=1 offscreen_only=1 max_sdk_dispatches=2 final_tonemap_verified=0 hud_verified=0 present_replacement=0\n",
   unsigned(f7SceneSdkPilot));
  std::fprintf(logFile,
   "LDGF_F7_SCENE_GPU_CONFIG schema=1 enabled=%u max_private_snapshots=2 present_as_scene_color=0 scene_only=1 hud_verified=0 sdk_dispatch=0\n",
   unsigned(f7SceneGpuConvertPilot));
 std::fprintf(logFile,
  "LDGF_F7_ADJACENT_CONFIG schema=1 enabled=%u max_gpu_copies=3 source_serial_gap=1 present_pair_required=1 rigid_only=1 gpu_motion_vectors=0 fsr3_dispatch=0\n",
  unsigned(f7AdjacentMotionPilot));
 std::fprintf(logFile,
   "LDGF_F7_GPU_CONFIG schema=2 compiled=1 enabled=%u maximum=%u temporal_depth=%u verified_world_pixels=0 sdk_dispatch=0\n",
   unsigned(f7GpuSnapshotPilot),f7DepthTemporalPilot?3u:1u,
   unsigned(f7DepthTemporalPilot));
 std::fprintf(logFile,
   "LDGF_F7_CAMERA_CONFIG schema=1 compiled=1 enabled=%u max=3 camera_source=d3d9_fixed_function_candidate shader_camera_verified=0 sdk_dispatch=0\n",
   unsigned(f7CameraAuditPilot));
#endif
 std::fprintf(logFile,
  "LDGF_F7_CONTINUOUS_CONFIG schema=2 compiled=1 enabled=%u max_source_observations=0 cap_zero_unbounded=1 diagnostic_checkpoint=%u metadata_slots=3 gpu_copies_still_max=3 world_verified=0 prehud_verified=0 native_present=0 sdk_dispatch=0\n",
  unsigned(f7ContinuousWire),ldgf_f7_continuous::DiagnosticCheckpoint);
 std::fprintf(logFile,
  "LDGF_F7_STAGE_CONFIG schema=1 compiled=1 enabled=%u cap=24 postscene_claim_only=1 gpu_lease=0 sdk_dispatch=0\n",
  unsigned(f7StagePilot));
 std::fprintf(logFile,
  "LDGF_LIVE_BINDING_CONFIG schema=1 compiled=1 enabled=%u max_pairs=24 camera_authenticated=0 world_verified=0 prehud_verified=0 depth_pixels_verified=0 gpu_lease=0 sdk_dispatch=0\n",
  unsigned(liveBindingPilot));
 std::fprintf(logFile,
  "LDGF_WORLD_SURFACE_CONFIG compiled=1 enabled=%u max_samples=24 interop=readonly producer_authenticated=0 world_render_verified=0 prehud_verified=0 depth_pixels_verified=0 gpu_lease=0 sdk_dispatch=0\n",
  unsigned(phaseSurfacePilot));
#endif
 std::fprintf(logFile,"LDGF_HOST schema=13 x64 diagnostic_only=1 camera_core=1 live_raster_candidate=0 gpu_stats=0 gpu_baseline_dxvk=2.6.1_expected max_bursts=6 max_attempts=48 phase=2,1,1 world_depth_verified=0 sync_depth_pilot=%u\n",unsigned(syncDepthPilot));std::fflush(logFile);return true;
}
}
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT) && defined(LDGF_HOST_FSR_PHASE_SURFACE) && defined(LDGF_HOST_FSR_WORLD_PHASE_AUDIT)
// Private, process-local callback from the matching C36 Layer. No device
// pointers cross this boundary. Called outside DllMain, never in a GPU wait.
extern "C" __declspec(dllexport) void WINAPI LDGFC36LayerEvent(unsigned kind,
  unsigned a,unsigned b,unsigned c) noexcept {
 if(!c36Enabled.load(std::memory_order_acquire)||!logFile)return;
 if(kind==1){
  AcquireSRWLockExclusive(&c36Lock);
  const bool connected=!c36Claimed&&c36Early.connect();
  std::fprintf(logFile,"LDGF_C36_DEVICE candidates=%u early_provider=%u claimed=%u reason=%s\n",
     a,unsigned(connected),unsigned(c36Claimed),connected?"registered":c36Early.reason);
  ReleaseSRWLockExclusive(&c36Lock);
 }else if(kind==2)
  std::fprintf(logFile,"LDGF_C36_SURFACE roles=%u provider=%u requested=%u\n",a,b,c);
 else if(kind==3)
  std::fprintf(logFile,"LDGF_C36_SWAP adapter=%u result=%d native_bound=%u\n",a,int(b),c);
 else if(kind==4)
  std::fprintf(logFile,"LDGF_C36_RUNTIME attempts=%u native_dispatches=%u sdk_present_count=%u\n",a,b,c);
 else return;
 std::fflush(logFile);
}
#endif
extern "C" __declspec(dllexport) BOOL WINAPI LDBHostExtensionGetApiV1(uint32_t version,ldb_host::Api* out){
 if(version!=ldb_host::Version||!out||out->size!=sizeof(*out)||out->version!=version)return FALSE;
 if(!logFile&&!openLog())return FALSE;
 out->onEvent=&onEvent;return TRUE;
}
extern "C" __declspec(dllexport) void WINAPI LDBHostExtensionOnMessageV1(const ldb_host::Message* m){
 if(!m||m->size!=sizeof(*m)||m->version!=ldb_host::Version||m->channel!=ldgf_bridge::Channel||!m->device||!logFile)return;
 auto* s=find(m->deviceId);if(!s)return;
 if(m->type==ldgf_bridge::FrameEnvelopeType){
  ldgf_bridge::FrameEnvelope f{};
  if(!ldgf_bridge::frameEnvelope(m->data,m->bytes,f)){
#if defined(LDGF_HOST_FSR_WORLD_PHASE_AUDIT)
   if(worldPhaseAuditPilot)s->phaseAudit.malformed();
#if defined(LDGF_HOST_FSR_PHASE_SURFACE)
   if(phaseSurfacePilot)s->phaseSurface.clear();
#endif
#endif
   ++s->rejected;return;
  }
#if defined(LDGF_HOST_FSR_WORLD_PHASE_AUDIT)
  if(worldPhaseAuditPilot){
   const auto status=s->phaseAudit.observe(f,m->uid);
#if defined(LDGF_HOST_FSR_PHASE_SURFACE)
   if(phaseSurfacePilot&&f.kind!=ldgf_bridge::FrameObservedView){
    if(s->phaseDevice!=m->device){
     s->phaseSurface.clear();s->phaseAudit.malformed();
     ++s->rejected;
     std::fprintf(logFile,
      "LDGF_WORLD_SURFACE_REFUSED device=%u reason=wrong_device world_render_verified=0 sdk_dispatch=0\n",
       s->id);
     return;
    }
    const bool atDepth=status==
       ldgf_world_phase_audit::Observation::AcceptedDepth;
    const bool atHud=status==
       ldgf_world_phase_audit::Observation::AcceptedBeforeHud;
    if((atDepth||atHud)&&s->phaseSurfaceCalls<24){
     ++s->phaseSurfaceCalls;
     const auto pair=readBoundPhasePair(m->device);
     ldgf_phase_surface::Comparison comparison{};
     if(atDepth){
      const bool full=s->phaseSurface.depth(
        s->generation,uint32_t(f.view),f.frame,m->uid,pair);
      comparison.sampled=true;comparison.complete=full;
     }else comparison=s->phaseSurface.hud(
       s->generation,uint32_t(f.view),f.frame,m->uid,pair);
     s->phaseLastView=uint32_t(f.view);s->phaseLastFrame=f.frame;
     phaseSurfaceLog(*s,atDepth?"depth":"hud",m->uid,
                    pair,comparison,uint32_t(f.view),f.frame);
    }else if((atDepth||atHud)&&s->phaseSurfaceCalls>=24)
     s->phaseSurface.clear();
    else if(status==ldgf_world_phase_audit::Observation::Rejected||
            status==ldgf_world_phase_audit::Observation::Invalidated)
     s->phaseSurface.clear();
   }
#endif
   if(f.kind!=ldgf_bridge::FrameObservedView)
    std::fprintf(logFile,
     "LDGF_WORLD_PHASE_PACKET device=%u host_generation=%u message_uid=%u producer=%llu producer_generation=%u producer_frame=%llu producer_sequence=%llu kind=%u stage=%u observation=%u producer_authenticated=0 world_render_verified=0 native_color=0 native_depth=0 sdk_dispatch=0\n",
     s->id,s->generation,m->uid,
     static_cast<unsigned long long>(f.producer),f.generation,
     static_cast<unsigned long long>(f.frame),
     static_cast<unsigned long long>(f.sequence),f.kind,
     unsigned(s->phaseAudit.stage()),unsigned(status));
  }
#endif
  // Observe source claims only; no assumption that the producer's
  // generation or packet sequence equals Bridge Host event/command UIDs.
  const auto correlation=s->observedViews.observe(f,m->uid);
  const bool cameraViewMatches=correlation==ldgf_bridge::Correlation::Matched;
  std::fprintf(logFile,
   "LDGF_FRAME_ENVELOPE device=%u host_generation=%u uid=%u producer=%llu producer_generation=%u producer_frame=%llu producer_sequence=%llu kind=%u view=%llu extent=%u,%u flags=%u camera_view_match=%u correlation=%u source_claimed=1 native_frame_verified=0 render_phase_verified=0 gpu_lease=0\n",
   s->id,s->generation,m->uid,
   static_cast<unsigned long long>(f.producer),f.generation,
   static_cast<unsigned long long>(f.frame),
   static_cast<unsigned long long>(f.sequence),f.kind,
   static_cast<unsigned long long>(f.view),f.width,f.height,f.flags,
   unsigned(cameraViewMatches),unsigned(correlation));
  return;
 }
 if(m->type==ldgf_bridge::StudioDrawType){
  ldgf_bridge::StudioDraw d{};
  if(!ldgf_bridge::studioDraw(m->data,m->bytes,d)||
     d.view!=s->view||
     !s->observedViews.verifiedPoseAssociated(d.view)){
    ++s->rejected;s->studioDraw.reset();return;
  }
  s->studioDraw.observe(d,m->uid);
  if(c48::enabled&&s->frames>12&&s->frames%256)return;
  std::fprintf(logFile,
    "LDGF_STUDIO_DRAW device=%u generation=%u uid=%u view=%u kind=%u raw=%08x checksum=%08x bones=%u caller_rva=%08x client_class=%u stage=studio_candidate native_main_pass_verified=0 revision_verified=0 model_hex=",
    s->id,s->generation,m->uid,d.view,d.kind,d.refEHandle,d.checksum,
    d.bones,d.callerRva,d.clientClass);
  // Raw bounded model-name bytes only. Treat as a lookup hint, never
  // definitive live-model provenance or authority over mount precedence.
  for(unsigned char ch:d.modelName)std::fprintf(logFile,"%02x",unsigned(ch));
  std::fprintf(logFile,"\n");
  return;
 }
#if defined(LDGF_HOST_FSR_PHASE_SURFACE)
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
 if(m->type==c50::postType){
  ldgf_bridge::F7PreHudWitness w{};
  if(c50::enabled&&s->f7PreHud&&m->device==s->phaseDevice&&
     ldgf_bridge::f7PreHud(m->data,m->bytes,w)&&c50::sample(w.serial)&&s->flow49.attempts<8){
   const bool ok=s->f7PreHud->captureMiddle50(m->device,s->generation,m->uid,w);
   std::fprintf(logFile,"LDGF_C50_MARK generation=%u epoch=%u serial=%llu post=%u copied=%u replay=0\n",
     s->generation,w.epoch,static_cast<unsigned long long>(w.serial),m->uid,unsigned(ok));
  }
  return;
 }
 if(m->type==ldgf_bridge::F7PreHudType){
  ldgf_bridge::F7PreHudWitness candidate{};
  const bool valid=ldgf_bridge::f7PreHud(m->data,m->bytes,candidate);
  if(!valid){++s->rejected;return;}
  if(!f7PreHudPilot||!f7ContinuousWire||
     m->device!=s->phaseDevice)return;
  std::uint32_t acceptedStageUid=0;
  const bool matched=s->f7Continuous.preHudCandidate(
    s->generation,m->uid,candidate,&acceptedStageUid);
  bool copied=false;
  unsigned reason=matched?10u:11u;
  const bool extra50=c50::enabled&&s->flow49.attempts<8&&c50::sample(candidate.serial)&&!s->pace43.measuring();
  if(c46::enabled&&matched&&!extra50&&!s->pace43.capture(s->c23Copies,candidate.serial)){
   ++s->pace43.omitted;return;
  }
  if(matched){
   if(!s->f7PreHud)
    s->f7PreHud=new(std::nothrow) ldgf_c03_prehud::Capture;
   if(s->f7PreHud)copied=s->f7PreHud->capture(
     m->device,s->generation,
     // Use the actual ledger Type8 UID: commands can interleave.
     acceptedStageUid,m->uid,candidate,&reason);
  }
  if(copied&&c46::enabled)++s->pace43.colors;
  if(copied&&extra50){
   unsigned tw=0,th=0,tf=0;
   const auto identity=ldgf_fsr_snapshot::Snapshot::sampler50(m->device,tw,th,tf);
   DWORD src=0,dst=0,op=0,mask=0;
   const bool blend=SUCCEEDED(m->device->GetRenderState(D3DRS_SRCBLEND,&src))&&
      SUCCEEDED(m->device->GetRenderState(D3DRS_DESTBLEND,&dst))&&
      SUCCEEDED(m->device->GetRenderState(D3DRS_BLENDOP,&op))&&
      SUCCEEDED(m->device->GetRenderState(D3DRS_COLORWRITEENABLE,&mask));
   std::fprintf(logFile,"LDGF_C50_SOURCE generation=%u epoch=%u serial=%llu stage=%u candidate=%u sampler0=%u width=%u height=%u format=%u blend_known=%u src=%u dst=%u op=%u mask=%u fetch_proven=0 independent_ui=0\n",
    s->generation,candidate.epoch,static_cast<unsigned long long>(candidate.serial),acceptedStageUid,m->uid,
    identity,tw,th,tf,unsigned(blend),unsigned(src),unsigned(dst),unsigned(op),unsigned(mask));
  }
  if(copied&&ldgf_c16::matches(s->id,s->generation,candidate.epoch,candidate.serial,acceptedStageUid)){
   // Host capture already verified a full, zero-origin viewport before copying.
   auto& r=ldgf_c16::preRow;
   r.vx=r.vy=0;r.vw=candidate.width;r.vh=candidate.height;r.viewportKnown=1;
   ldgf_c16::preUid=m->uid;
  }
  const bool retry=reason==3&&!copied&&s->f7Continuous.discardDifferentTarget(s->generation,acceptedStageUid,m->uid);
  const bool checkpoint=candidate.serial<=8u||candidate.serial%128u==0u;
  if(checkpoint){
   const char* labels[]={"queued","unavailable","query_failed","different_target","identity_unknown","state_mismatch","busy","allocation","copy_failed","quarantined","no_holder","gate_closed"};
   std::fprintf(logFile,"LDGF_C22_HOST generation=%u epoch=%u serial=%llu stage_uid=%u uid=%u reason=%s discarded=%u hud_verified=0 generated_present=0\n",s->generation,candidate.epoch,static_cast<unsigned long long>(candidate.serial),acceptedStageUid,m->uid,labels[reason],unsigned(retry));
  }
#if defined(LDGF_HOST_C03_SHADOW_DRAW)
  if(f7ShadowPilot&&matched&&copied&&s->f7Shadow&&
     !s->f7ShadowDisabled){
#if defined(LDGF_HOST_C03_SHADOW_ALPHA_JOIN)
   s->shadowTouched=true;
   if(c40Field&&checkpoint){
    s->c40Serial=candidate.serial;
    s->c40Begin=ldgf_c03_host_shadow::Hook::get().counts();
   }
#endif
   const bool armed=s->f7Shadow->arm(
      m->device,s->generation,acceptedStageUid,m->uid,candidate);
   if(checkpoint)std::fprintf(logFile,"LDGF_C38_ARM generation=%u serial=%llu armed=%u query_safe=%u submit=0\n",
     s->generation,static_cast<unsigned long long>(candidate.serial),unsigned(armed),unsigned(s->f7Shadow->querySafe()));
   if(!armed&&(candidate.serial<=8u||
               candidate.serial%128u==0u)){
    const auto q=ldgf_c03_query::Hooks::get().tracker().report();
    std::fprintf(logFile,
      "LDGF_C03_SHADOW_ARM_REFUSED schema=2 device=%u generation=%u serial=%llu candidate_uid=%u reason=query_or_source_backpressure_or_identity query_created=%u query_issued=%u query_open=%u query_poisoned=%u query_refusal=%u query_global_certified=0 original_draw_unchanged=1\n",
      s->id,s->generation,
      static_cast<unsigned long long>(candidate.serial),m->uid,
      q.created,q.issued,q.open,unsigned(q.poisoned),
      unsigned(q.refusal));
   }
  }
#endif
  // Matching alone is insufficient: Host independently checks current
  // D3D9 backbuffer identity, viewport, blend/Z state and display format
  // before StretchRect submits one real nonblocking D3D9 color copy.
  if(checkpoint)
   std::fprintf(logFile,
    "LDGF_C03_PREHUD_COLOR schema=1 device=%u host_generation=%u candidate_uid=%u serial=%llu producer_epoch=%u width=%u height=%u format=%u draw_kind=%u stage_serial_matched=%u d3d9_before_draw_copy_queued=%u native_gpu_proven=0 first_ui_semantics_verified=0 final_tonemap_verified=0 independent_overlay_verified=0 layer_window_verified=0 sdk_dispatch=0 generated_present=0\n",
    s->id,s->generation,m->uid,
    static_cast<unsigned long long>(candidate.serial),
    candidate.epoch,candidate.width,candidate.height,
    candidate.format,candidate.drawKind,unsigned(matched),unsigned(copied));
  return;
 }
 if(m->type==ldgf_bridge::F7EngineCameraType){
  s->f7PendingEngine=false; // A rejected replacement also supersedes the old candidate.
  ldgf_bridge::F7EngineCameraWitness native{};
  if(!ldgf_bridge::f7Camera(m->data,m->bytes,native)||
     !f7StagePilot||m->device!=s->phaseDevice){
   ++s->rejected;return;
  }
  // Store only one valid, exact-serial predecessor; a bad packet never
  // falls through to a previous, otherwise-stale engine camera.
  s->f7PendingEngineCamera=native;
  s->f7PendingEngineUid=m->uid;
  s->f7PendingEngine=true;
  return;
 }
#endif
 if(m->type==ldgf_bridge::F7StageType){
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
  // Keep the candidate available to both consumers within this callback only.
  struct ConsumeCamera { bool& pending; ~ConsumeCamera(){pending=false;} } consumeCamera{s->f7PendingEngine};
#endif
  ldgf_bridge::F7StageWitness f{};
  if(!ldgf_bridge::f7Stage(m->data,m->bytes,f)){
   ++s->rejected;return;
  }
  if(c48::enabled&&f.serial<=8)std::fprintf(logFile,"LDGF_C48_RX kind=f7 packet=%016llx\n",
   static_cast<unsigned long long>(c48_stamp::tag(&f,sizeof f)));
  static std::atomic<unsigned> c18Receives{0};
  if(ldgf_c18::launch[0]&&c18Receives.load()<8&&c18Receives.fetch_add(1)<8){
   std::fprintf(logFile,"LDGF_C18_RX launch=%s epoch=%u serial=%llu uid=%u stage_enabled=%u device_match=%u continuous=%u\n",
    ldgf_c18::launch,f.epoch,static_cast<unsigned long long>(f.serial),m->uid,
    unsigned(f7StagePilot),unsigned(m->device==s->phaseDevice),unsigned(f7ContinuousWire));
   std::fflush(logFile);
  }
  if(!f7StagePilot||m->device!=s->phaseDevice)return;
  if(f7ContinuousWire){
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
     const auto& cameraStamp=s->f7PendingEngineCamera;
     const bool sameSourceCamera=s->f7PendingEngine&&
        s->f7PendingEngineUid<m->uid&&
        m->uid-s->f7PendingEngineUid<=4u&&
        cameraStamp.status==ldgf_bridge::F7EngineCameraReady&&
        cameraStamp.epoch==f.epoch&&cameraStamp.serial==f.serial&&
        cameraStamp.thread==f.thread&&
        cameraStamp.width==f.width&&cameraStamp.height==f.height;
   static std::atomic<unsigned> c29Receipts{0};
   if(c29Receipts.load()<8&&c29Receipts.fetch_add(1)<8){
    std::fprintf(logFile,"LDGF_C29_PAIR epoch=%u serial=%llu uid=%u pending=%u matched=%u camera_certified=0\n",
      f.epoch,static_cast<unsigned long long>(f.serial),m->uid,unsigned(s->f7PendingEngine),unsigned(sameSourceCamera));
    std::fflush(logFile);
   }
#endif
   const auto result=s->f7Continuous.offer(s->generation,m->uid,f);
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
   if(f7AsyncGpuPilot&&result==ldgf_f7_continuous::Result::Accepted){
    if(!s->f7AsyncGpu)s->f7AsyncGpu=new(std::nothrow) ldgf_f7_async_gpu::Capture;
    if(s->f7AsyncGpu){
     const auto cameraArrival=c27_camera::Clock::now();
     auto& flow49=s->flow49;
     bool full49=false;
     if(c49::enabled){
      flow49.arrival=c43::now();
      // Only attribute a miss to an immediately preceding, matching source.
      if(flow49.generation!=s->generation||flow49.epoch!=f.epoch||flow49.serial+1!=f.serial)flow49.previous=0;
      flow49.generation=s->generation;flow49.epoch=f.epoch;flow49.serial=f.serial;
      full49=s->f7AsyncGpu->occupied()==ldgf_f7_async_gpu::Slots;
      if(full49)++flow49.pressure;
      if(full49&&!s->f7StreamDisabled&&s->f7StreamConverter&&
         !s->f7AsyncGpu->disabled()&&s->f7AsyncGpu->nativeMatches(m->device)){
       const auto live49=ldgf_f7_stream_host::native(m->device);
       auto& conv49=*s->f7StreamConverter;
       auto& src49=*s->f7AsyncGpu;
       if(live49.dxvk.p&&conv49.matchesNative(live49.device,live49.queue)&&!conv49.poisoned()){
        src49.poll(m->device);
        for(auto& item:s->f7StreamPending){
         if(src49.disabled()||conv49.poisoned())break;
         if(!item.active||item.copying||item.wantClone43||item.cloneQueuedBeforePresent||
            !live49.match(item.native))continue;
         const auto completed=[&](const auto& expected)noexcept{
          ldgf_f7_async_gpu::Receipt r{};
          ldgf_fsr_snapshot::Snapshot::Resources gpu{};
          return src49.inspect(expected.slot,r,gpu)&&r.serial==expected.serial&&
           r.generation==s->generation&&r.sourceEpoch==f.epoch&&r.stageUid==expected.stageUid&&
           r.presentUid&&gpu.device==live49.device&&gpu.queue==live49.queue;
         };
         if(!completed(item.sources.previous)||!completed(item.sources.current))continue;
         ldgf_f7_stream_convert::Outputs out{};
         if(!conv49.inspect(item.outputSlot,out)&&!conv49.poll(item.outputSlot,item.native))continue;
         if(!conv49.inspect(item.outputSlot,out)||out.layout!=VK_IMAGE_LAYOUT_GENERAL||
            !c49::matches(item,out,s->generation,f.epoch,f.serial))continue;
         if(!conv49.retire(item.outputSlot,out.currentSerial)||
            !src49.releaseCompletedPair(item.sources,out.fenceComplete)){
          s->f7StreamDisabled=true;break;
         }
         item={};++flow49.retired;
        }
        if(conv49.poisoned()||src49.disabled())s->f7StreamDisabled=true;
        if(!s->f7StreamDisabled)src49.retireUnreferencedBefore(s->f7StreamLastSubmittedSerial);
       }
      }
     }
     const auto status=s->f7AsyncGpu->capture(
        m->device,s->generation,m->uid,f.epoch,f.serial,f.width,f.height,
        [&]() noexcept -> ldgf_c16::Row* {
         if(!ldgf_c16::reserve(s->id,s->generation,f.epoch,f.serial,m->uid))
          return nullptr;
         std::fprintf(logFile,"LDGF_C23_RESERVED device=%u generation=%u epoch=%u serial=%llu stage_uid=%u\n",s->id,s->generation,f.epoch,static_cast<unsigned long long>(f.serial),m->uid);
         auto* roi=&ldgf_c16::page->rows[0];
         ldgf_c16::viewport(*roi,m->device);
         return roi;
        });
     if(c49::enabled){
      flow49.captured=c43::now();++flow49.accepted;
      const bool drop=status==ldgf_f7_async_gpu::Result::Dropped;
      flow49.dropped+=drop;
      flow49.rescued+=full49&&status==ldgf_f7_async_gpu::Result::Captured;
      flow49.other+=!drop&&status!=ldgf_f7_async_gpu::Result::Captured;
      flow49.queued+=flow49.previous==1;flow49.fenced+=flow49.previous==2;
      flow49.dropQ+=drop&&flow49.previous==1;flow49.dropF+=drop&&flow49.previous==2;
      flow49.previous=0;
      if(flow49.accepted%256==0||(drop&&flow49.dropped<=8))flow49.report(logFile);
     }
     // The by-value producer Type 9 must immediately precede this Type 8
     // on the SAME producer thread, epoch, serial, and extent. Never borrow
     // a previous-frame camera or claim shader projection calibration.
     const bool cameraStored=
        status==ldgf_f7_async_gpu::Result::Captured&&sameSourceCamera&&
        s->f7AsyncGpu->attachStageCamera(
          s->generation,m->uid,f.epoch,f.serial,
          cameraStamp.worldToScreen,cameraStamp.worldToView,f.thread,cameraArrival);
     if(f.serial<=8u||f.serial%128u==0u)
      std::fprintf(logFile,
       "LDGF_F7_STREAM_CAMERA_STAMP schema=1 device=%u generation=%u stage_uid=%u epoch=%u serial=%llu exact_stage_match=%u camera_candidate_stored=%u shader_projection_verified=0 dynamic_motion_verified=0 native_present=0\n",
       s->id,s->generation,m->uid,f.epoch,
       static_cast<unsigned long long>(f.serial),
       unsigned(sameSourceCamera),unsigned(cameraStored));
     if(status!=ldgf_f7_async_gpu::Result::Captured&&
        (f.serial<=8u||f.serial%128u==0u))
      std::fprintf(logFile,
       "LDGF_F7_ASYNC_GPU_CAPTURE schema=1 device=%u generation=%u stage_uid=%u serial=%llu result=%u live_slots=%u gpu_copy_submitted=0 sdk_dispatch=0 generated_present=0\n",
       s->id,s->generation,m->uid,
       static_cast<unsigned long long>(f.serial),unsigned(status),
       s->f7AsyncGpu->occupied());
    }
   }
#endif
   if(result!=ldgf_f7_continuous::Result::Accepted&&
      result!=ldgf_f7_continuous::Result::Duplicate&&
      s->f7Continuous.counts().invalid<=4u)
    std::fprintf(logFile,
     "LDGF_F7_CONTINUOUS_OFFER_REFUSED schema=1 device=%u generation=%u stage_uid=%u serial=%llu reason=%u world_verified=0 hud_verified=0 gpu_lease=0 generated_present=0\n",
     s->id,s->generation,m->uid,
     static_cast<unsigned long long>(f.serial),unsigned(result));
  }
  if(!s->f7Stage.wants())return;
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
  // Multiple F7 callbacks in one Present must never invalidate the
  // first captured stage or trigger a second GPU copy in that frame.
  if(f7AdjacentMotionPilot&&s->f7Stage.hasPending())return;
#endif
  BoundReadDiagnostic d{};
  const auto pair=readBoundPhasePair(m->device,&d);
  if(s->f7Stage.observe(s->generation,m->uid,f,pair)){
   std::fprintf(logFile,
    "LDGF_F7_STAGE_READ schema=1 device=%u generation=%u stage_uid=%u source_epoch=%u source_serial=%llu source_thread=%u size=%u,%u reason=%u color=%u depth=%u stage_authenticated=0 world_verified=0 prehud_verified=0 depth_pixels_verified=0 gpu_lease=0 sdk_dispatch=0\n",
    s->id,s->generation,m->uid,f.epoch,
    static_cast<unsigned long long>(f.serial),f.thread,f.width,f.height,
    unsigned(d.reason),unsigned(pair.color.available),
    unsigned(pair.depth.available));
   f7MetadataLog(*s,"postscene",m->uid,d);
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
   tryF7TemporalGpuCopy(*s,m->device,m->uid,f,pair,d);
#endif
  }
  return;
 }
#endif
 if(m->type==ldgf_bridge::CameraType){
  ldgf_bridge::Camera c{};
  if(!ldgf_bridge::camera(m->data,m->bytes,c)||c.view<s->view){++s->rejected;return;}
  if(c48::enabled&&s->cameras<8)std::fprintf(logFile,"LDGF_C48_RX kind=studio packet=%016llx\n",
   static_cast<unsigned long long>(c48_stamp::tag(&c,sizeof c)));
  if(s->view!=c.view)s->currentPose.clear();
  s->trackCamera=c;
  s->view=c.view;++s->cameras;++s->cameraSince;
#if defined(LDGF_HOST_FSR_PHASE_SURFACE)
  if(liveBindingPilot&&s->phaseDevice==m->device&&
     s->liveBinding.wantsCamera(s->generation,c.view)){
   BoundReadDiagnostic d{};
   const auto pair=readBoundPhasePair(m->device,&d);
   if(s->liveBinding.camera(s->generation,c.view,m->uid,pair))
    liveBoundReadLog(*s,"camera",c.view,m->uid,d);
  }
#endif
  s->observedViews.camera(c,m->uid);
#if defined(LDGF_HOST_FSR_WORLD_PHASE_AUDIT)
  if(worldPhaseAuditPilot)
   s->phaseAudit.camera(s->generation,c.view,c.width,c.height,m->uid);
#if defined(LDGF_HOST_FSR_PHASE_SURFACE)
  if(phaseSurfacePilot)s->phaseSurface.clear();
#endif
#endif
  s->studioDraw.reset();
#if defined(LDGF_HOST_FSR_SOURCE_RECEIPT)
  s->trialSource.camera(s->generation,c.view,m->uid,c.width,c.height,c.kind,c.call,c.flags);
  if(samePhase(c.kind,c.call,c.flags,2,1,1)){
   trialGpuReadOnly(*s,m->device,m->uid,true,c.view);
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
   captureTrialSnapshot(*s,c,m->device,m->uid);
#endif
  }
  else s->trialSurfaces.clear();
#endif
  // The only expensive GPU diagnostic remains explicitly opt-in.
  // Camera and EHANDLE message parsing are unchanged in baseline mode.
  if(syncDepthPilot)inspectDepth(*s,m->device);
  // Without the separate synchronous depth pilot these fields are not probed.
  if(!c48::enabled||s->frames<12||s->frames%128==0)std::fprintf(logFile,"LDGF_DEPTH_MARKER view=%u uid=%u kind=%u call=%u flags=%08x probed=%u available=%u extent=%u,%u format=%u\n",c.view,m->uid,c.kind,c.call,c.flags,unsigned(syncDepthPilot),s->depthOk,s->depthWidth,s->depthHeight,s->depthFormat);
  gpuProbe(*s,c,m->device,m->uid);
  if(!c48::enabled||s->frames<12||s->frames%128==0)report("camera",*s,m->uid);
 }
#if defined(LDGF_HOST_FSR_GPU_SNAPSHOT)
 else if(m->type==ldgf_bridge::NearPhaseType){
  ldgf_bridge::NearPhase w{};
  if(!ldgf_bridge::nearPhase(m->data,m->bytes,w)||
     w.generation!=s->generation||w.view!=s->view||
     !gpuSnapshotPilot){
   ++s->rejected;return;
  }
  ldgf_fsr_near::Marker marker{};
  marker.version=w.version;marker.phase=w.phase;marker.view=w.view;
  marker.generation=w.generation;marker.width=w.width;
  marker.height=w.height;marker.format=w.format;marker.reserved=w.reserved;
  marker.renderUid=w.renderUid;marker.commandUid=w.commandUid;
  marker.producer=w.producer;
  const auto status=s->trialNear.observe(marker);
  std::fprintf(logFile,
   "LDGF_FSR_NEAR_WITNESS generation=%u view=%u message_uid=%u phase=%u state=%u producer_claimed=1 producer_authenticated=0 gpu_images=0 source_qualified=0 sdk_dispatch=0\n",
   s->generation,s->view,m->uid,w.phase,unsigned(status));
  std::fflush(logFile);
 }
#endif
 else if(m->type==ldgf_bridge::PoseType||
          m->type==ldgf_bridge::VerifiedPoseType){
  ldgf_bridge::Pose p{};
  const bool verified=m->type==ldgf_bridge::VerifiedPoseType;
  const bool parsed=verified?
      ldgf_bridge::verifiedPose(m->data,m->bytes,p):
      ldgf_bridge::pose(m->data,m->bytes,p);
  if(!parsed||p.h.view!=s->view){s->studioDraw.reset();++s->rejected;return;}
  if(!verified)s->studioDraw.reset();
  ++s->poses;++s->poseSince;
  if(!verified){
   std::fprintf(logFile,"LDGF_POSE_LEGACY device=%u generation=%u uid=%u view=%u kind=%u identity_hash=%08x bones=%u verified_handle=0 history=0\n",
     s->id,s->generation,m->uid,p.h.view,p.h.kind,p.h.identity,p.h.bones);
  }else{
   const bool associated=s->observedViews.verifiedPoseAssociated(p.h.view);
   const bool studioMatched=s->studioDraw.consume(p,m->uid);
   // Neither a transport view nor a Studio draw candidate independently
   // certifies the native main world pass, model bytes or depth occlusion.
   const bool stored=ldgf_host_pose::addAssociated(s->currentPose,p,associated&&studioMatched);
   if(!c48::enabled||s->frames<12||s->frames%128==0)std::fprintf(logFile,"LDGF_POSE_EHANDLE device=%u generation=%u uid=%u view=%u kind=%u raw=%08x entry=%u serial=%u checksum=%08x bones=%u stored=%u camera_envelope_associated=%u studio_draw_associated=%u native_present_verified=0 depth_visibility_verified=0\n",
     s->id,s->generation,m->uid,p.h.view,p.h.kind,p.h.identity,
     p.h.identity&0xfffu,p.h.identity>>12,p.h.checksum,p.h.bones,
     unsigned(stored),unsigned(associated),unsigned(studioMatched));
  }
 }else ++s->rejected;
}
BOOL WINAPI DllMain(HINSTANCE h,DWORD reason,LPVOID){
 if(reason==DLL_PROCESS_ATTACH){module=h;DisableThreadLibraryCalls(h);}
 return TRUE;
}
