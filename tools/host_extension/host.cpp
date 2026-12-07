// SPDX-License-Identifier: MIT
#include "../../integration/host_extension/host_extension_api.h"
#include "../../integration/host_extension/diagnostic_wire.h"
#include "depth_gpu.h"
#include "pose_candidate.h"
#include <cstdio>
#include <array>
#include <cwchar>
#include <cstdint>
#include <chrono>
namespace {
HMODULE module=nullptr;
FILE* logFile=nullptr;
ldgf_live::Models models;
size_t reportedModelEntries=size_t(-1);
// Include the startup cohort as a control; every later cohort gets an
// independent phase selection. GPU submissions remain strictly bounded.
constexpr uint32_t BurstFrames=8, MaxBursts=6, MaxAttempts=BurstFrames*MaxBursts;
constexpr uint32_t MaxChecksPerBurst=48, MaxGpuAttemptsPerView=3;
constexpr uint32_t RasterPerBurst=2,MaxRasterAttempts=MaxBursts*RasterPerBurst;
constexpr bool samePhase(uint32_t aKind,uint32_t aCall,uint32_t aFlags,uint32_t bKind,uint32_t bCall,uint32_t bFlags){
 return aKind==bKind&&aCall==bCall&&aFlags==bFlags;
}
static_assert(samePhase(2,1,1,2,1,1)&&!samePhase(2,1,1,0,1,1)&&!samePhase(0,24,0,0,24,8),"exact phase");
constexpr bool inBurst(uint32_t view,uint32_t base){return base&&view>=base&&view-base<BurstFrames;}
static_assert(inBurst(121,121)&&inBurst(128,121)&&!inBurst(129,121)&&!inBurst(120,121)&&!inBurst(1,0),"burst limits");
struct GpuHistory {
 uint32_t view=0,frame=0,width=0,height=0,format=0,kind=0,call=0,flags=0,uid=0;
 VkImage sourceImage{};
 uint32_t projected=0,matched=0,moving=0;
 bool temporal=false;
 float viewDelta=0,clipDelta=0,clip[16]{},priorClip[16]{},worldView[16]{};
};
struct State {
 uint32_t id=0,generation=1,view=0,frames=0,cameras=0,poses=0,rejected=0,orphan=0;
 uint32_t cameraSince=0,poseSince=0,lastBefore=0,depthOk=0,depthWidth=0,depthHeight=0,depthFormat=0;
 bool before=false;
 bool gpuDisabled=false;
 uint32_t gpuBase=0,gpuAttempts=0,gpuCompleted=0,gpuBursts=0,gpuBurstAttempts=0,gpuLastAttemptView=0,gpuAccepted=0;
 uint32_t gpuPhaseKind=0,gpuPhaseCall=0,gpuPhaseFlags=0,gpuChecks=0,gpuViewAttempts=0;
 uint32_t gpuSkipped=0,gpuEmpty=0,rasterBurst=0,rasterBurstAttempts=0,rasterAttempts=0,rasterCompleted=0;
 bool rasterDisabled=false;
 uint32_t phaseCompareBurst=0,phaseCompareAttempts=0;
 GpuHistory gpuHistory{};
 ldgf_depth::Probe* gpu=nullptr; // explicitly retired on dispatcher, never in DllMain
 ldgf_host_pose::Frame currentPose{},previousPose{};
};
std::array<State,8> states{};
void retireGpu(State& s){delete s.gpu;s.gpu=nullptr;s.gpuHistory={};}
void clearHistory(State& s){retireGpu(s);s.currentPose.clear();s.previousPose.clear();}
State* find(uint32_t id,bool create=false){
 if(!id)return nullptr;
 for(auto& s:states)if(s.id==id)return &s;
 if(create)for(auto& s:states)if(!s.id){s=State{};s.id=id;return &s;}
 return nullptr;
}
void report(const char* event,const State& s,uint32_t uid,int32_t result=0){
 if(!logFile)return;
 std::fprintf(logFile,"LDGF_HOST event=%s device=%u generation=%u uid=%u hr=%08x view=%u frames=%u cameras=%u poses=%u rejected=%u orphan=%u camera_since=%u pose_since=%u depth_ok=%u depth=%u,%u,%u\n",
 event,s.id,s.generation,uid,uint32_t(result),s.view,s.frames,s.cameras,s.poses,s.rejected,s.orphan,s.cameraSince,s.poseSince,s.depthOk,s.depthWidth,s.depthHeight,s.depthFormat);
 std::fflush(logFile);
}
// The exact adjacent Present pair is still intact here, before promotion.
void rasterAccepted(State& s,uint32_t presentUid){
 const auto& g=s.gpuHistory;
 if(s.rasterBurst!=s.gpuBursts)s.rasterBurstAttempts=0;
 if(s.rasterDisabled||s.rasterBurstAttempts>=RasterPerBurst||s.rasterAttempts>=MaxRasterAttempts||!s.gpu||!g.temporal||
    g.view!=s.view||g.frame!=s.frames||g.kind!=2||s.previousPose.view+1!=s.currentPose.view||
    s.currentPose.view!=g.view||s.previousPose.frame+1!=s.frames)return;
 try{
  const auto n=models.loadIndex(module);
  if(reportedModelEntries!=n){std::fprintf(logFile,"LDGF_RASTER_CACHE entries=%zu required=1 reloadable=1\n",n);reportedModelEntries=n;}
  std::vector<ldgf_live::DrawInput> batch;size_t vertices=0,indices=0,bones=0;
  for(uint32_t i=0;i<s.currentPose.count&&batch.size()<4;++i)for(uint32_t j=0;j<s.previousPose.count;++j){
   const auto& a=s.currentPose.items[i];const auto& b=s.previousPose.items[j];
   if(a.conflict||b.conflict||a.p.h.kind!=g.kind||a.p.h.bones<2||a.p.h.lod||!ldgf_host_pose::same(a.p,b.p))continue;
   bool moving=false;for(uint32_t k=0;k<a.p.h.bones*12u;++k)if(std::abs(a.p.matrices[k]-b.p.matrices[k])>1e-5f){moving=true;break;}
   // Stationary selected models also need to own their visible pixels.
   (void)moving;
   const char* reason=nullptr;
   auto mesh=models.find(a.p,reason);
   ldgf_live::DrawInput input{};
   if(!mesh||!ldgf_live::prepare(a.p,b.p,mesh,input,reason)){
    const auto name=ldgf_live::modelName(a.p);
    std::fprintf(logFile,"LDGF_RASTER_CANDIDATE_SKIP view=%u kind=%u checksum=%08x bones=%u model=%s reason=%s\n",g.view,a.p.h.kind,a.p.h.checksum,a.p.h.bones,name.empty()?"unsupported":name.c_str(),reason);
    continue;
   }
   if(vertices+mesh->vertices.size()>500000||indices+input.indices.size()>3000000)continue;
   vertices+=mesh->vertices.size();indices+=input.indices.size();bones+=input.current.size();
   std::fprintf(logFile,"LDGF_RASTER_MODEL view=%u identity=%08x checksum=%08x model=%s bones=%u triangles=%zu moving_pose=%u\n",g.view,a.p.h.identity,a.p.h.checksum,ldgf_live::modelName(a.p).c_str(),a.p.h.bones,input.indices.size()/3,unsigned(moving));
   batch.push_back(std::move(input));break;
  }
  if(batch.empty()){std::fprintf(logFile,"LDGF_RASTER_SKIP view=%u frame=%u reason=no_eligible_cached_pair\n",g.view,g.frame);return;}
  ++s.rasterAttempts;++s.rasterBurstAttempts;s.rasterBurst=s.gpuBursts;
  const auto begin=std::chrono::steady_clock::now();
  const auto result=s.gpu->raster(batch,g.clip,g.priorClip);
  const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
  ++s.rasterCompleted;
  std::fprintf(logFile,"LDGF_RASTER device=%u generation=%u burst=%u view=%u frame=%u present_uid=%u phase=%u,%u,%08x models=%zu bones=%zu triangles=%zu covered=%u valid=%u moving=%u invalid=%u max_motion_px=%.9g raster_ms=%.3f gpu_draw_completed=1 native_depth_candidate=1 coverage_verified=0 candidate_identity=1\n",s.id,s.generation,s.gpuBursts,g.view,g.frame,presentUid,g.kind,g.call,g.flags,batch.size(),bones,indices/3,result.covered,result.valid,result.moving,result.invalid,double(result.maxMotion),ms);
  std::fprintf(logFile,"LDGF_RASTER_EVIDENCE view=%u burst=%u projected=%u covered=%u valid=%u decomposed=%u camera_moving=%u bone_moving=%u max_camera_px=%.9g max_bone_px=%.9g view_delta=%.9g clip_delta=%.9g pipeline_reused=%u geometry_reused=%u readback_bytes=108\n",g.view,s.gpuBursts,result.projected,result.covered,result.valid,result.decomposed,result.cameraMoving,result.boneMoving,double(result.maxCamera),double(result.maxBone),double(g.viewDelta),double(g.clipDelta),unsigned(result.pipelineReused),unsigned(result.geometryReused));
  std::fprintf(logFile,"LDGF_COVERAGE view=%u projected=%u nearest_depth_match=%u model_behind_native=%u model_ahead_native=%u native_clear=%u unknown_depth=%u\n",g.view,result.projected,result.nearDepth,result.behindDepth,result.aheadDepth,result.clearDepth,result.unknownDepth);
  std::fprintf(logFile,"LDGF_RASTER_TIMING view=%u gpu_ms=%.3f reused_models=%u models=%zu\n",g.view,result.gpuMs,result.reusedModels,batch.size());
  if(result.lateAvailable)std::fprintf(logFile,"LDGF_COVERAGE_AB view=%u projected=%u early_match=%u late_match=%u late_behind=%u late_ahead=%u late_clear=%u late_unknown=%u gained=%u lost=%u certified=0\n",g.view,result.projected,result.nearDepth,result.lateNear,result.lateBehind,result.lateAhead,result.lateClear,result.lateUnknown,result.gained,result.lost);
  std::fprintf(logFile,"LDGF_COMPOSITE view=%u model_candidate=%u camera_candidate=%u model_invalid=%u unknown=%u certified=0\n",g.view,result.compositeModel,result.compositeCamera,result.compositeInvalid,result.compositeUnknown);
 }catch(const std::exception& e){
  std::fprintf(logFile,"LDGF_RASTER_REFUSED view=%u frame=%u reason=%s\n",g.view,g.frame,e.what());
  s.rasterDisabled=true;
  // A raster submission failure cannot safely promote this GPU history.
  s.gpuDisabled=true;retireGpu(s);
 }catch(...){std::fprintf(logFile,"LDGF_RASTER_REFUSED view=%u reason=unknown\n",g.view);s.rasterDisabled=true;s.gpuDisabled=true;retireGpu(s);}
}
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
 case ldb_host::DeviceCreated:report("created",*s,e->uid);break;
 case ldb_host::DeviceDestroy:
  std::fprintf(logFile,"LDGF_GPU_SUMMARY device=%u bursts=%u attempted=%u completed=%u accepted=%u skipped=%u empty=%u disabled=%u\n",s->id,s->gpuBursts,s->gpuAttempts,s->gpuCompleted,s->gpuAccepted,s->gpuSkipped,s->gpuEmpty,unsigned(s->gpuDisabled));
  std::fprintf(logFile,"LDGF_RASTER_SUMMARY device=%u attempted=%u completed=%u disabled=%u\n",s->id,s->rasterAttempts,s->rasterCompleted,unsigned(s->rasterDisabled));
  report("destroy",*s,e->uid);clearHistory(*s);*s=State{};break;
 case ldb_host::BeforeReset:
  report("before_reset",*s,e->uid);++s->generation;s->view=0;s->before=false;s->cameraSince=s->poseSince=0;clearHistory(*s);
  // Keep session-wide attempt and burst caps across Reset; a new generation
  // cannot reuse a previous view/phase/texture.
  s->gpuBase=s->gpuBurstAttempts=s->gpuLastAttemptView=s->gpuPhaseKind=s->gpuPhaseCall=s->gpuPhaseFlags=s->gpuChecks=s->gpuViewAttempts=0;break;
 case ldb_host::AfterReset:report("after_reset",*s,e->uid,e->result);break;
 case ldb_host::BeforePresent:
  if(!primary(*e))break;
  if(s->before){++s->orphan;clearHistory(*s);}
  s->before=true;s->lastBefore=e->uid;break;
 case ldb_host::AfterPresent:{
  if(!primary(*e))break;
  const bool ordered=s->before&&s->lastBefore==e->uid;
  if(!ordered)++s->orphan;
  s->before=false;
  if(e->result==S_OK)++s->frames;
  if(e->result==S_OK&&ordered){
   ldgf_host_pose::Summary pairs{};
   if(s->currentPose.count&&s->currentPose.view==s->view&&s->poseSince){
    pairs=ldgf_host_pose::pairs(s->currentPose,s->previousPose,s->frames);
    if(pairs.pairs)std::fprintf(logFile,"LDGF_POSE_PAIRS view=%u frame=%u pairs=%u bones=%u moving_pairs=%u candidate_identity=1\n",s->view,s->frames,pairs.pairs,pairs.bones,pairs.moving);
    if(pairs.pairs)rasterAccepted(*s,e->uid);
    s->currentPose.frame=s->frames;s->previousPose=s->currentPose;s->currentPose.clear();
   }else{s->currentPose.clear();s->previousPose.clear();}
   const auto& g=s->gpuHistory;
   if(g.view&&g.frame==s->frames&&g.view==s->view&&s->cameraSince){
    ++s->gpuAccepted;
    std::fprintf(logFile,"LDGF_GPU_ACCEPT device=%u generation=%u burst=%u view=%u frame=%u capture_uid=%u present_uid=%u temporal=%u view_delta=%.9g clip_delta=%.9g projected=%u depth_match=%u moving_pixels=%u pose_pairs=%u paired_bones=%u moving_pose_pairs=%u candidate_identity=1 camera_only=1\n",
     s->id,s->generation,s->gpuBursts,g.view,g.frame,g.uid,e->uid,unsigned(g.temporal),double(g.viewDelta),double(g.clipDelta),g.projected,g.matched,g.moving,pairs.pairs,pairs.bones,pairs.moving);
   }else if(g.view){
    // An accepted Present without this exact capture cannot promote history.
    s->gpuHistory={};
   }
  }else{clearHistory(*s);}
  if(s->gpuAttempts>=MaxAttempts)retireGpu(*s);
  else if(s->gpuBurstAttempts>=BurstFrames||(s->gpuBase&&s->view>=s->gpuBase&&s->view-s->gpuBase>=BurstFrames-1))s->gpuHistory={};
  if(s->cameraSince||s->poseSince||s->frames<=3||(s->frames%120)==0||e->result!=S_OK)
   report("present",*s,e->uid,e->result);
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
void phaseCompare(State& s,const ldgf_bridge::Camera& c,IDirect3DDevice9* device,uint32_t uid){
 const auto& old=s.gpuHistory;
 if(!s.gpu||s.gpuDisabled||!old.temporal||old.view!=c.view||uid<=old.uid||s.phaseCompareBurst==s.gpuBursts||s.phaseCompareAttempts>=6||
    samePhase(c.kind,c.call,c.flags,old.kind,old.call,old.flags)||c.width!=old.width||c.height!=old.height||
    !s.depthOk||s.depthWidth!=c.width||s.depthHeight!=c.height)return;
 for(unsigned i=0;i<16;++i)if(std::abs(c.clip[i]-old.clip[i])>1e-5f||std::abs(c.worldView[i]-old.worldView[i])>1e-5f)return;
 D3DVIEWPORT9 vp{};
 if(FAILED(device->GetViewport(&vp))||vp.X||vp.Y||vp.Width!=c.width||vp.Height!=c.height||vp.MinZ!=0.f||vp.MaxZ!=1.f)return;
 ldgf_depth::Ref<IDirect3DSurface9> ds;
 if(FAILED(device->GetDepthStencilSurface(ds.put()))||!ds.p)return;
 DepthCandidate candidate{};
 if(preflight(ds.p,c.width,c.height,candidate)||candidate.image!=old.sourceImage||uint32_t(candidate.info.format)!=old.format)return;
 ++s.phaseCompareAttempts;s.phaseCompareBurst=s.gpuBursts;
 try{
  ldgf_depth::Push push{};push.flags[1]=1;
  const auto result=s.gpu->run(device,ds.p,c.width,c.height,push);
  const auto& e=result.evidence;
  std::fprintf(logFile,"LDGF_DEPTH_COMPARE view=%u burst=%u early_uid=%u late_uid=%u early_phase=%u,%u,%08x late_phase=%u,%u,%08x samples=%u finite_both=%u late_nonclear=%u both_nonclear=%u depth_equal=%u depth_changed=%u late_nearer=%u late_new=%u late_cleared=%u same_source=1 same_camera=1 certified=0 source_wait_ms=%.3f submit_fence_ms=%.3f restore_wait_ms=%.3f\n",
    c.view,s.gpuBursts,old.uid,uid,old.kind,old.call,old.flags,c.kind,c.call,c.flags,e.samples,e.finiteDepth,e.nonclear,e.projected,e.depthMatch,e.disoccluded,e.moving,e.minBits,e.maxBits,result.sourceMs,result.submitMs,result.restoreMs);
 }catch(const std::exception& e){std::fprintf(logFile,"LDGF_DEPTH_COMPARE_REFUSED view=%u reason=%s\n",c.view,e.what());s.gpuDisabled=true;retireGpu(s);}
 catch(...){std::fprintf(logFile,"LDGF_DEPTH_COMPARE_REFUSED view=%u reason=unknown\n",c.view);s.gpuDisabled=true;retireGpu(s);}
}
// Lock a phase only after a nonempty, finite GPU capture. A different
// kind/call/flags can never consume history from another phase or cohort.
void gpuProbe(State& s,const ldgf_bridge::Camera& c,IDirect3DDevice9* device,uint32_t uid){
 if(s.gpuDisabled||s.gpuAttempts>=MaxAttempts||!c.call)return;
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
  else if(!ldgf_depth::projectionCompatible(c.clip,c.worldView,old.clip,old.worldView,projectionDelta))history="projection_changed";
  else if(ldgf_depth::transform(c.clip,old.clip,push.rows)){push.flags[0]=1;history="adjacent";}
  else history="invalid_matrix";
 }
 try{
  const auto begin=std::chrono::steady_clock::now();
  if(!s.gpu)s.gpu=new ldgf_depth::Probe;
  const auto result=s.gpu->run(device,ds.p,c.width,c.height,push);
  const double probeMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
  const auto& e=result.evidence;++s.gpuCompleted;
  std::fprintf(logFile,"LDGF_DEPTH_TIMING view=%u burst=%u source_wait_ms=%.3f submit_fence_ms=%.3f restore_wait_ms=%.3f total_ms=%.3f\n",c.view,s.gpuBursts,result.sourceMs,result.submitMs,result.restoreMs,probeMs);
  std::fprintf(logFile,"LDGF_DEPTH_SPLIT view=%u burst=%u copy_wait_ms=%.3f copy_gpu_ms=%.3f private_wait_ms=%.3f private_gpu_ms=%.3f async=0\n",c.view,s.gpuBursts,result.copyWaitMs,result.copyGpuMs,result.computeWaitMs,result.computeGpuMs);
  std::fprintf(logFile,"LDGF_GPU device=%u generation=%u uid=%u view=%u frame=%u kind=%u call=%u flags=%08x extent=%u,%u vk_format=%u samples=%u finite=%u nonclear=%u min=%.9g max=%.9g history=%u history_reason=%s projection_delta=%.9g projected=%u depth_match=%u depth_rejected=%u moving=%u max_motion_px=%.9g gpu_copy_completed=1 camera_only=1 double_buffered=1 burst=%u attempt=%u view_delta=%.9g clip_delta=%.9g probe_ms=%.3f\n",s.id,s.generation,uid,c.view,s.frames+1,c.kind,c.call,c.flags,result.width,result.height,result.format,e.samples,e.finiteDepth,e.nonclear,double(ldgf_depth::asFloat(e.minBits)),double(ldgf_depth::asFloat(e.maxBits)),unsigned(result.history),history,double(projectionDelta),e.projected,e.depthMatch,e.disoccluded,e.moving,double(ldgf_depth::asFloat(e.maxMotionBits)),s.gpuBursts,s.gpuBurstAttempts,double(viewDelta),double(clipDelta),probeMs);
  // Reject an empty or numerically invalid capture as a phase candidate.
  // The copy finished and layout has been restored, so a later phase may
  // be tried in this view while the selection budget remains.
  if(!e.samples||e.finiteDepth!=e.samples||!e.nonclear){
   ++s.gpuEmpty;skipCandidate(s,c,uid,"empty_or_nonfinite_depth",candidate);
   retireGpu(s);std::fflush(logFile);return;
  }
  if(!locked){
   s.gpuPhaseKind=c.kind;s.gpuPhaseCall=c.call;s.gpuPhaseFlags=c.flags;
   std::fprintf(logFile,"LDGF_GPU_PHASE device=%u generation=%u burst=%u view=%u kind=%u call=%u flags=%08x selected=1 world_depth_verified=0\n",s.id,s.generation,s.gpuBursts,c.view,c.kind,c.call,c.flags);
  }
  if(result.history)std::memcpy(old.priorClip,old.clip,64);
  old.view=c.view;old.frame=s.frames+1;old.width=c.width;old.height=c.height;old.format=result.format;old.kind=c.kind;old.call=c.call;old.flags=c.flags;old.uid=uid;
  old.sourceImage=candidate.image;old.temporal=result.history;old.projected=e.projected;old.matched=e.depthMatch;old.moving=e.moving;old.viewDelta=viewDelta;old.clipDelta=clipDelta;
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
 std::fprintf(logFile,"LDGF_HOST schema=10 x64 diagnostic_only=1 live_raster_candidate=1 max_raster_attempts=12 gpu_stats=1 gpu_baseline_dxvk=2.6.1_expected max_bursts=6 max_attempts=48 phase=per_burst_dynamic world_depth_verified=0\n");std::fflush(logFile);return true;
}
}
extern "C" __declspec(dllexport) BOOL WINAPI LDBHostExtensionGetApiV1(uint32_t version,ldb_host::Api* out){
 if(version!=ldb_host::Version||!out||out->size!=sizeof(*out)||out->version!=version)return FALSE;
 if(!logFile&&!openLog())return FALSE;
 out->onEvent=&onEvent;return TRUE;
}
extern "C" __declspec(dllexport) void WINAPI LDBHostExtensionOnMessageV1(const ldb_host::Message* m){
 if(!m||m->size!=sizeof(*m)||m->version!=ldb_host::Version||m->channel!=ldgf_bridge::Channel||!m->device||!logFile)return;
 auto* s=find(m->deviceId);if(!s)return;
 if(m->type==ldgf_bridge::CameraType){
  ldgf_bridge::Camera c{};
  if(!ldgf_bridge::camera(m->data,m->bytes,c)||c.view<s->view){++s->rejected;return;}
  if(s->view!=c.view)s->currentPose.clear();
  s->view=c.view;++s->cameras;++s->cameraSince;
  inspectDepth(*s,m->device);
  std::fprintf(logFile,"LDGF_DEPTH_MARKER view=%u uid=%u kind=%u call=%u flags=%08x available=%u extent=%u,%u format=%u\n",c.view,m->uid,c.kind,c.call,c.flags,s->depthOk,s->depthWidth,s->depthHeight,s->depthFormat);
  phaseCompare(*s,c,m->device,m->uid);
  gpuProbe(*s,c,m->device,m->uid);
  report("camera",*s,m->uid);
 }else if(m->type==ldgf_bridge::PoseType){
  ldgf_bridge::Pose p{};
  if(!ldgf_bridge::pose(m->data,m->bytes,p)||p.h.view!=s->view){++s->rejected;return;}
  ++s->poses;++s->poseSince;
  s->currentPose.add(p);
  std::fprintf(logFile,"LDGF_POSE device=%u generation=%u uid=%u view=%u kind=%u identity=%08x checksum=%08x bones=%u bytes=%u\n",
   s->id,s->generation,m->uid,p.h.view,p.h.kind,p.h.identity,p.h.checksum,p.h.bones,m->bytes);
 }else ++s->rejected;
}
BOOL WINAPI DllMain(HINSTANCE h,DWORD reason,LPVOID){
 if(reason==DLL_PROCESS_ATTACH){module=h;DisableThreadLibraryCalls(h);}
 return TRUE;
}
