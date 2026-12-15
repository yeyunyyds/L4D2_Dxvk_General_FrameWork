// SPDX-License-Identifier: MIT
#pragma once
// Experimental native x64 D3D9 Draw* shadow renderer: the REAL Bridge Host
// invokes these generic device methods on its own D3D9/DXVK COM object.
// For an exact F7 Type10 candidate only, make TWO independent offscreen
// black/white render targets, call the SAME original Draw* trampoline
// synchronously for each shadow, restore RT0/viewport, and call the
// original game draw exactly once. No engine symbols or leaked source.
// Explicit opt-in. GPU query/texture-feedback and unobserved Clear /
// StretchRect side effects are NOT certified; source is never allowed
// to feed FFX/Layer or claim a proven HUD alpha until fully audited.
#include "../../integration/host_extension/f7_prehud_witness.h"
#include "fsr_c03_blackwhite_contract.h"
#include "fsr_c03_shadow_draw_core.h"
#include "fsr_c03_shadow_mutation_gate.h"
#include "fsr_c03_query_lifecycle_gate.h"
#include "fsr_c03_texture_feedback.h"
#include "fsr_c03_deferred_handoff.h"
#include <cstddef>
#include <windows.h>
#include <d3d9.h>
#include <MinHook.h>
#include <array>
#include <cstdint>
#include <utility>
namespace ldgf_c03_host_shadow {
inline constexpr std::uint32_t Slots=3,MaxTailDraws=512;
enum class Stage:std::uint8_t {
 Free,Armed,Recording,AwaitPresent,Ready,Rejected,Quarantined
};
// A live original D3D9 Draw may synchronously call back into the same
// COM device. Do not suppress those mutations as if they were Host's
// own black/white RT maintenance, and NEVER reject/release a shadow
// render target inside a still-running original Draw trampoline.
// Latch the event on this exact thread, then reject only after the
// original game Draw and RT/viewport restoration have completed.
inline thread_local bool g_shadowReentrant=false;
inline thread_local bool g_shadowUnexpectedNestedCall=false;
inline thread_local ldgf_c03_shadow_mutation::Reason
    g_shadowExpectedOwnMutation=ldgf_c03_shadow_mutation::Reason::None;
inline thread_local bool g_shadowExpectedOwnConsumed=false;
struct OwnMutation {
 ldgf_c03_shadow_mutation::Reason previous;
 bool previousConsumed;
 explicit OwnMutation(ldgf_c03_shadow_mutation::Reason expected)noexcept:
     previous(g_shadowExpectedOwnMutation),
     previousConsumed(g_shadowExpectedOwnConsumed){
  g_shadowExpectedOwnMutation=expected;
  g_shadowExpectedOwnConsumed=false;
 }
 ~OwnMutation(){
  g_shadowExpectedOwnMutation=previous;
  g_shadowExpectedOwnConsumed=previousConsumed;
 }
 OwnMutation(const OwnMutation&)=delete;
 OwnMutation& operator=(const OwnMutation&)=delete;
};
template<class F>
inline HRESULT ownMutation(ldgf_c03_shadow_mutation::Reason expected,
                            F&& original)noexcept{
 OwnMutation scope(expected);
 return original();
}

struct Receipt {
 std::uint32_t generation=0,epoch=0,width=0,height=0,format=0;
 std::uint32_t stageUid=0,candidateUid=0,presentUid=0;
 std::uint64_t serial=0,originalHash=0,blackHash=0,whiteHash=0;
 std::uint32_t originalDraws=0,blackDraws=0,whiteDraws=0;
 bool d3d9ShadowDrawsActuallyIssued=false;
 bool originalPresentSucceeded=false;
 bool independentUiAlphaCertified=false; // Never set by the pilot
 bool feedbackFreeCertified=false; // Draw* observer cannot prove this
 bool queryIdleCertified=false; // Occlusion-query activity is untracked
 bool sdkDispatched=false,generatedPresent=false;
};
inline bool sameIdentity(IDirect3DSurface9* a,
                         IDirect3DSurface9* b)noexcept{
 if(!a||!b)return false;
 IUnknown *left=nullptr,*right=nullptr;
 const bool ok=SUCCEEDED(a->QueryInterface(
   IID_IUnknown,reinterpret_cast<void**>(&left)))&&left&&
   SUCCEEDED(b->QueryInterface(
   IID_IUnknown,reinterpret_cast<void**>(&right)))&&right;
 const bool yes=ok&&left==right;
 if(right)right->Release();
 if(left)left->Release();
 return yes;
}
class Capture {
 struct Frame {
  IDirect3DSurface9 *black=nullptr,*white=nullptr;
  Stage stage=Stage::Free;
  Receipt receipt{};
  DWORD thread=0;
  std::uint32_t gpuReaders=0;
  bool needsClear=true;
 };
 IDirect3DDevice9* device_=nullptr; // borrowed identity; no AddRef
 std::array<Frame,Slots> entries_{};
 std::uint32_t active_=UINT32_MAX;
 ldgf_c03_deferred::SourceWatermark lastSource_{};
 ldgf_c03_shadow_mutation::Guard mutations_{};
 std::uint64_t mutationRefusals_=0;
 ldgf_c03_query::Tracker* queryTracker_=nullptr; // borrowed only until detach
 // Real public VB/IB resource Lock/Unlock instrumentation must attach
 // before any private Draw. If a buffer's COM method cannot be hooked,
 // refuse this alpha candidate and forward ONLY the original game Draw.
 using BufferProbe=bool(*)(IDirect3DDevice9*,Capture*)noexcept;
 BufferProbe bufferProbe_=nullptr;
 BufferProbe stateBlockProbe_=nullptr; // observed StateBlock9 Apply/ Capture
 bool disabled_=false;
 static void release(Frame& f)noexcept{
  if(f.black)f.black->Release();
  if(f.white)f.white->Release();
  f={};
 }
 void reject(Frame& f)noexcept{
  mutations_.close();
  // A normal unsupported HUD draw MUST NOT permanently consume one
  // of three native source slots. Only an outstanding Vulkan consumer
  // is quarantined; ordinary failures release their private COM RTs.
  if(f.gpuReaders)f.stage=Stage::Quarantined;
  else release(f);
  active_=UINT32_MAX;
 }
 static bool safeState(IDirect3DDevice9* d,
                       const Receipt& receipt,
                       IDirect3DSurface9*& original,
                       D3DVIEWPORT9& vp)noexcept{
  IDirect3DSurface9 *back=nullptr;
  D3DSURFACE_DESC rd{},bd{};
  DWORD blend=0,src=0,dst=0,op=0,write=0;
  DWORD depth=1,stencil=1,separate=1,srgb=1,scissor=1;
  const bool state=SUCCEEDED(d->GetRenderState(
     D3DRS_ALPHABLENDENABLE,&blend))&&
    SUCCEEDED(d->GetRenderState(D3DRS_SRCBLEND,&src))&&
    SUCCEEDED(d->GetRenderState(D3DRS_DESTBLEND,&dst))&&
    SUCCEEDED(d->GetRenderState(D3DRS_BLENDOP,&op))&&
    SUCCEEDED(d->GetRenderState(D3DRS_COLORWRITEENABLE,&write))&&
    SUCCEEDED(d->GetRenderState(D3DRS_ZENABLE,&depth))&&
    SUCCEEDED(d->GetRenderState(D3DRS_STENCILENABLE,&stencil))&&
    SUCCEEDED(d->GetRenderState(D3DRS_SEPARATEALPHABLENDENABLE,&separate))&&
    SUCCEEDED(d->GetRenderState(D3DRS_SRGBWRITEENABLE,&srgb))&&
    SUCCEEDED(d->GetRenderState(D3DRS_SCISSORTESTENABLE,&scissor))&&
    SUCCEEDED(d->GetViewport(&vp))&&
    SUCCEEDED(d->GetRenderTarget(0,&original))&&original&&
    SUCCEEDED(d->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back))&&back&&
    SUCCEEDED(original->GetDesc(&rd))&&
    SUCCEEDED(back->GetDesc(&bd))&&
    sameIdentity(original,back)&&
    blend!=FALSE&&
    (src==D3DBLEND_SRCALPHA||src==D3DBLEND_ONE)&&
    dst==D3DBLEND_INVSRCALPHA&&op==D3DBLENDOP_ADD&&
    write==0xf&&depth==D3DZB_FALSE&&stencil==FALSE&&
    separate==FALSE&&srgb==FALSE&&scissor==FALSE&&
    !vp.X&&!vp.Y&&vp.MinZ==0.f&&vp.MaxZ==1.f&&
    vp.Width==receipt.width&&vp.Height==receipt.height&&
    rd.Width==receipt.width&&rd.Height==receipt.height&&
    bd.Width==receipt.width&&bd.Height==receipt.height&&
    rd.Format==bd.Format&&
    std::uint32_t(rd.Format)==receipt.format&&
    rd.MultiSampleType==D3DMULTISAMPLE_NONE&&
    bd.MultiSampleType==D3DMULTISAMPLE_NONE;
  if(back)back->Release();
  if(!state)return false;
  // If MRT1-3 are attached, running this draw would modify live
  // resources beyond private RT0. Refuse rather than silently affect
  // multiple targets in the original application.
  for(DWORD i=1;i<4;++i){
   IDirect3DSurface9* other=nullptr;
   const HRESULT hr=d->GetRenderTarget(i,&other);
   if(other){other->Release();return false;}
   if(FAILED(hr)&&hr!=D3DERR_NOTFOUND&&hr!=D3DERR_INVALIDCALL)
    return false;
  }
  return true;
 }
 static bool make(IDirect3DDevice9* d,Frame& f)noexcept{
  auto& r=f.receipt;
  IDirect3DSurface9* black=nullptr;
  IDirect3DSurface9* white=nullptr;
  const auto format=static_cast<D3DFORMAT>(r.format);
  if(FAILED(d->CreateRenderTarget(r.width,r.height,format,
       D3DMULTISAMPLE_NONE,0,FALSE,&black,nullptr))||!black)return false;
  if(FAILED(d->CreateRenderTarget(r.width,r.height,format,
       D3DMULTISAMPLE_NONE,0,FALSE,&white,nullptr))||!white){
   black->Release();return false;
  }
  f.black=black;f.white=white;
  return true;
 }
 static constexpr std::uint64_t fnv(std::uint64_t h,
                                   std::uint64_t v)noexcept{
  return (h^v)*1099511628211ull;
 }
public:
 Capture()=default;
 Capture(const Capture&)=delete;
 Capture& operator=(const Capture&)=delete;
 ~Capture(){ // Explicit shutdown before this; no dead GPU calls.
  for(auto& e:entries_)
   if(!e.gpuReaders&&e.stage!=Stage::Quarantined)release(e);
 }
 bool armed()const noexcept{return active_<Slots;}
 bool disabled()const noexcept{return disabled_;}
 void bindQueryTracker(ldgf_c03_query::Tracker* tracker)noexcept{
  queryTracker_=tracker;
 }
 void bindBufferProbe(BufferProbe probe)noexcept{bufferProbe_=probe;}
 void bindStateBlockProbe(BufferProbe probe)noexcept{
  stateBlockProbe_=probe;
 }
 bool querySafe()const noexcept{
  return queryTracker_&&queryTracker_->safeForShadow();
 }
 // Borrow the same gate held across an ORIGINAL Query::Issue.
 ldgf_c03_query::Tracker::Operation tryShadowGate()const{
  return queryTracker_?queryTracker_->tryShadowOperation():
    ldgf_c03_query::Tracker::Operation{};
 }
 ldgf_c03_query::Tracker::Operation originalGate()const{
  return queryTracker_?queryTracker_->originalOperation():
    ldgf_c03_query::Tracker::Operation{};
 }
 std::uint64_t mutationRefusals()const noexcept{return mutationRefusals_;}
 ldgf_c03_shadow_mutation::Status mutationStatus()const noexcept{
  return mutations_.status();
 }
 // Called only by observed ORIGINAL Host D3D9 methods. Never called for
 // the private passes themselves (one shared TLS detour guard).
 bool originalMutation(ldgf_c03_shadow_mutation::Reason reason)noexcept{
  if(active_>=Slots||disabled_)return false;
  // Foreign-thread observed native mutations must invalidate this
  // source, never silently leave it eligible.
  if(mutations_.observe(reason)){
   ++mutationRefusals_;
   reject(entries_[active_]); // frees only unowned native shadow RTs
   return true;
  }
  return false;
 }
 bool idle()const noexcept{
  if(active_<Slots)return false;
  for(const auto& f:entries_)if(f.gpuReaders)return false;
  return true;
 }
 void stop(bool liveDevice)noexcept{
  active_=UINT32_MAX;disabled_=true;
  mutations_.reset();
  queryTracker_=nullptr;
  for(auto& f:entries_){
   if(liveDevice&&!f.gpuReaders)release(f);
   else f.stage=Stage::Quarantined;
  }
  if(!liveDevice)device_=nullptr;
 }
 bool arm(IDirect3DDevice9* d,std::uint32_t generation,
          std::uint32_t stageUid,std::uint32_t candidateUid,
          const ldgf_bridge::F7PreHudWitness& witness)noexcept{
  auto gate=tryShadowGate();
  if(!gate.owns_lock())return false;
  if(!d||disabled_||!querySafe()||active_<Slots||
     !generation||!stageUid||
     !candidateUid||candidateUid<=stageUid||!witness.serial||
     !lastSource_.canClaim(generation,witness.epoch,witness.serial,
         generation,witness.epoch)||
     !ldgf_bridge::f7DisplayColor(witness.format))return false;
  if(device_&&device_!=d)return false;
  std::uint32_t free=UINT32_MAX;
  for(std::uint32_t i=0;i<Slots;++i)
   if(entries_[i].stage==Stage::Free){free=i;break;}
  if(free==UINT32_MAX)
   for(std::uint32_t i=0;i<Slots;++i)
    if(entries_[i].stage==Stage::Ready&&!entries_[i].gpuReaders&&
       (free==UINT32_MAX||
        ldgf_c03_deferred::preferReusable(
         generation,witness.epoch,
         entries_[i].receipt.generation,entries_[i].receipt.epoch,
         entries_[i].receipt.serial,
         entries_[free].receipt.generation,entries_[free].receipt.epoch,
         entries_[free].receipt.serial)))
     free=i;
  if(free==UINT32_MAX)return false;
  release(entries_[free]);Frame& f=entries_[free];
  f.stage=Stage::Armed;
  f.thread=GetCurrentThreadId();
  f.receipt.generation=generation;f.receipt.epoch=witness.epoch;
  f.receipt.serial=witness.serial;f.receipt.stageUid=stageUid;
  f.receipt.candidateUid=candidateUid;
  f.receipt.width=witness.width;f.receipt.height=witness.height;
  f.receipt.format=witness.format;
  f.receipt.originalHash=f.receipt.blackHash=
    f.receipt.whiteHash=1469598103934665603ull;
  if(!lastSource_.claim(generation,witness.epoch,witness.serial,
        generation,witness.epoch)){reject(f);return false;}
  active_=free;device_=d;
  mutations_.arm(generation,witness.serial);
  return true;
 }
 template<class Draw>
 HRESULT perform(IDirect3DDevice9* d,std::uint32_t kind,
                 std::uint64_t parameters,Draw&& original)noexcept{
  if(disabled_)return D3DERR_DEVICELOST; // failed native RT restore
  if(!d||active_>=Slots||d!=device_)
   return original();
  Frame& f=entries_[active_];
  if((f.stage!=Stage::Armed&&f.stage!=Stage::Recording)||
     !querySafe()||!mutations_.canSeal()||
     f.thread!=GetCurrentThreadId()||
     f.receipt.originalDraws>=MaxTailDraws){
   reject(f);return original();
  }
  IDirect3DSurface9* rt=nullptr;
  D3DVIEWPORT9 viewport{};
  const auto previousQuery=queryTracker_?
      queryTracker_->report():ldgf_c03_query::Report{};
  const bool acceptable=safeState(d,f.receipt,rt,viewport);
  if(!acceptable){
   if(rt)rt->Release();
   reject(f);return original();
  }
  // A texture may refer to a mip/face surface that aliases the ORIGINAL
  // active backbuffer. That would render against a different source in
  // the private black/white target, breaking the alpha equation.
  ldgf_c03_texture_feedback::Bindings bound;
  if(!bound.capture(d,rt)){
   rt->Release();reject(f);return original();
  }
  // Resource-object methods are distinct COM vtables from the
  // IDirect3DDevice9 state hooks. An observed VB/IB Lock/Unlock is
  // serialized by the same Draw gate, but only AFTER we install the
  // actual bound resource method detours. No setup = no replay.
  if(!bufferProbe_||!bufferProbe_(d,this)||
     !stateBlockProbe_||!stateBlockProbe_(d,this)){
   // A failed resource or stateblock observability check must never
   // perform any private offscreen Draw, but must still forward the
   // original game Draw exactly once.
   rt->Release();reject(f);return original();
  }
  if(f.stage==Stage::Armed&&!make(d,f)){
   rt->Release();reject(f);return original();
  }
  // This detour invokes exactly the SAME typed original function with
  // unchanged arguments for black, white and the original game draw.
  // The recursion guard lives in Hook below; no reserialization.
  const auto pass=[&](IDirect3DSurface9* shadow,
                      D3DCOLOR clearColor)noexcept{
   if(FAILED(ownMutation(
        ldgf_c03_shadow_mutation::Reason::SetRenderTarget,
        [&]()noexcept{return d->SetRenderTarget(0,shadow);} ))||
      FAILED(ownMutation(
        ldgf_c03_shadow_mutation::Reason::SetViewport,
        [&]()noexcept{return d->SetViewport(&viewport);} )))return false;
   if(f.needsClear&&FAILED(ownMutation(
        ldgf_c03_shadow_mutation::Reason::Clear,
        [&]()noexcept{return d->Clear(0,nullptr,
            D3DCLEAR_TARGET,clearColor,1.0f,0);} )))return false;
   if(!bound.matches(d))return bound.restore(d)&&false;
   const HRESULT result=original();
   // A COM driver call must not leave a different bound source for
   // the next private pass. On mismatch, restore the original texture
   // state but reject this entire replay candidate.
   if(!bound.matches(d))return bound.restore(d)&&false;
   return SUCCEEDED(result);
  };
  const auto execution=ldgf_c03_shadow_core::execute(
     [&]()noexcept{return pass(f.black,0x00000000u);},
     [&]()noexcept{return pass(f.white,0xffffffffu);},
     [&]()noexcept{
      // Attempt BOTH restorations even if restoring RT0 fails.
      const bool rtRestored=SUCCEEDED(ownMutation(
         ldgf_c03_shadow_mutation::Reason::SetRenderTarget,
         [&]()noexcept{return d->SetRenderTarget(0,rt);} ));
      const bool vpRestored=SUCCEEDED(ownMutation(
         ldgf_c03_shadow_mutation::Reason::SetViewport,
         [&]()noexcept{return d->SetViewport(&viewport);} ));
      const bool textureRestored=bound.matches(d)||bound.restore(d);
      rt->Release();
      return rtRestored&&vpRestored&&textureRestored;
     },
     [&]()noexcept{return static_cast<std::int32_t>(original());});
  if(!execution.restored){
   // The actual original draw is never invoked against a bad RT.
   disabled_=true;f.stage=Stage::Quarantined;active_=UINT32_MAX;
   return D3DERR_DEVICELOST;
  }
  const auto gameResult=static_cast<HRESULT>(execution.originalResult);
  // No resource release was allowed from a nested callback while the
  // original Draw triple still used f.black/f.white. Now both private
  // passes are complete, the original RT is restored, and the single
  // game Draw has returned: fail the *whole* candidate safely.
  if(!execution.bothShadows()||FAILED(gameResult)||
     g_shadowUnexpectedNestedCall){
   reject(f);return gameResult;
  }
  // A synchronous same-thread COM callback can recursively enter the
  // query hook while our own recursive gate is held. Such a shadow
  // cannot be regarded as query-safe even after BEGIN+END closes.
  const auto newQuery=queryTracker_?
      queryTracker_->report():ldgf_c03_query::Report{};
  if(!querySafe()||
     newQuery.issued!=previousQuery.issued||
     newQuery.created!=previousQuery.created){
   reject(f);return gameResult;
  }
  f.needsClear=false;f.stage=Stage::Recording;
  // This fingerprint now includes real bound public COM sources,
  // not just a tautological kind+argument signature. It remains
  // evidence, NOT certification of target-independent pixel shaders.
  const auto h=fnv(fnv(fnv(1469598103934665603ull,
      kind),parameters),bound.result().identityHash);
  f.receipt.blackHash=fnv(f.receipt.blackHash,h);
  f.receipt.whiteHash=fnv(f.receipt.whiteHash,h);
  f.receipt.originalHash=fnv(f.receipt.originalHash,h);
  ++f.receipt.blackDraws;++f.receipt.whiteDraws;
  ++f.receipt.originalDraws;
  f.receipt.d3d9ShadowDrawsActuallyIssued=true;
  return gameResult;
 }
 bool beforePresent(IDirect3DDevice9* d,std::uint32_t generation,
                    std::uint32_t uid,
                    bool sourceBeforePresentAccepted)noexcept{
  auto gate=tryShadowGate();
  if(!gate.owns_lock())return false;
  if(active_>=Slots||d!=device_)return false;
  Frame& f=entries_[active_];
  const Receipt& r=f.receipt;
  const bool okay=sourceBeforePresentAccepted&&
      querySafe()&&mutations_.canSeal()&&
      f.stage==Stage::Recording&&
      r.generation==generation&&uid>r.candidateUid&&
      r.originalDraws&&r.originalDraws==r.blackDraws&&
      r.originalDraws==r.whiteDraws&&
      r.originalHash==r.blackHash&&
      r.originalHash==r.whiteHash&&f.black&&f.white;
  if(!okay){reject(f);return false;}
  f.receipt.presentUid=uid;
  f.stage=Stage::AwaitPresent;active_=UINT32_MAX;
  mutations_.close();
  return true;
 }
 Receipt afterPresent(std::uint32_t generation,
                      std::uint32_t uid,bool succeeded)noexcept{
  for(auto& f:entries_){
   if(f.stage!=Stage::AwaitPresent)continue;
   const bool matches=f.receipt.generation==generation&&
       f.receipt.presentUid==uid&&succeeded;
   if(!matches){reject(f);return {};}
   f.stage=Stage::Ready;f.receipt.originalPresentSucceeded=true;
   return f.receipt;
  }
  return {};
 }
 bool acquire(const Receipt& ref,IDirect3DSurface9** black,
              IDirect3DSurface9** white)noexcept{
  if(!black||!white)return false;
  *black=*white=nullptr;
  for(auto& f:entries_){
   if(f.stage!=Stage::Ready||!f.black||!f.white||
      f.gpuReaders==UINT32_MAX||!ref.originalPresentSucceeded||
      f.receipt.generation!=ref.generation||
      f.receipt.epoch!=ref.epoch||
      f.receipt.serial!=ref.serial||
      f.receipt.presentUid!=ref.presentUid)continue;
   ++f.gpuReaders;f.black->AddRef();f.white->AddRef();
   *black=f.black;*white=f.white;return true;
  }
  return false;
 }
 bool releaseGpu(const Receipt& ref,bool bothCopyFencesRetired)noexcept{
  if(!bothCopyFencesRetired)return false;
  for(auto& f:entries_)
   if(f.gpuReaders&&f.stage==Stage::Ready&&
      f.receipt.generation==ref.generation&&
      f.receipt.epoch==ref.epoch&&f.receipt.serial==ref.serial&&
      f.receipt.presentUid==ref.presentUid){
    --f.gpuReaders;return true;
   }
  return false;
 }
};
using Draw=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
                                       D3DPRIMITIVETYPE,UINT,UINT);
using DrawIndexed=HRESULT(STDMETHODCALLTYPE*)(
 IDirect3DDevice9*,D3DPRIMITIVETYPE,INT,UINT,UINT,UINT,UINT);
using DrawUp=HRESULT(STDMETHODCALLTYPE*)(
 IDirect3DDevice9*,D3DPRIMITIVETYPE,UINT,const void*,UINT);
using DrawIndexedUp=HRESULT(STDMETHODCALLTYPE*)(
 IDirect3DDevice9*,D3DPRIMITIVETYPE,UINT,UINT,UINT,
 const void*,D3DFORMAT,const void*,UINT);
// One TLS guard for ALL four typed Draw trampolines. Different Draw
// signatures must never re-enter each other's offscreen replay.
struct Hook {
 IDirect3DDevice9* device=nullptr;
 Capture* capture=nullptr;
 void* target[4]{};
 Draw draw=nullptr;DrawIndexed indexed=nullptr;
 DrawUp up=nullptr;DrawIndexedUp indexedUp=nullptr;
 bool installed=false;
 static Hook& get()noexcept{static Hook instance;return instance;}
 static std::uint64_t signature(const std::uint64_t* p,
                                std::size_t n)noexcept{
  std::uint64_t h=1469598103934665603ull;
  for(std::size_t i=0;i<n;++i)h=(h^p[i])*1099511628211ull;
  return h;
 }
 template<class F>
 HRESULT execute(IDirect3DDevice9* d,std::uint32_t kind,
                 const std::uint64_t* args,std::size_t n,
                 F&& original)noexcept{
  // Reentrant D3D9 Draw may silently change private render targets or
  // resource contents. Forward ONCE unchanged, but invalidate the
  // candidate later, after restoration; never release live RTs here.
  if(g_shadowReentrant){
   g_shadowUnexpectedNestedCall=true;
   return original();
  }
  if(!installed||device!=d||!capture)return original();
  // Try to reserve the WHOLE native Draw triple, not a detached
  // "safeForShadow()" snapshot which another thread could invalidate.
  auto gate=capture->tryShadowGate();
  if(!gate.owns_lock()){
   // Extra black/white Draws are skipped immediately. Ordinary game
   // Draw still uses the SAME original ordering gate: no foreign game
   // Draw may interleave with another ongoing shadow replay.
   auto ordinary=capture->originalGate();
   capture->originalMutation(
      ldgf_c03_shadow_mutation::Reason::UnsupportedDraw);
   return capture->disabled()?D3DERR_DEVICELOST:original();
  }
  // D3D9 UP draws read caller-owned vertex/index memory. A hash of
  // parameters alone cannot prove THREE reads have identical bytes.
  // Microsoft D3D9 additionally specifies stream-0/index reset effects.
  // Refuse the private alpha candidate and forward the original UP draw
  // ONCE without changing any pointer, parameters, or game-side behavior.
  if(kind==3u||kind==4u){
   capture->originalMutation(
      ldgf_c03_shadow_mutation::Reason::UnsupportedDraw);
   return capture->disabled()?D3DERR_DEVICELOST:original();
  }
  g_shadowUnexpectedNestedCall=false;
  g_shadowReentrant=true;
  const auto result=capture->perform(d,kind,signature(args,n),
                                    std::forward<F>(original));
  g_shadowReentrant=false;return result;
 }
 static HRESULT STDMETHODCALLTYPE drawHook(IDirect3DDevice9* d,
    D3DPRIMITIVETYPE type,UINT start,UINT count){
  Hook& h=get();
  const std::uint64_t a[]{std::uint32_t(type),start,count};
  return h.execute(d,1,a,3,[&]()noexcept{
   return h.draw?h.draw(d,type,start,count):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE indexedHook(IDirect3DDevice9* d,
    D3DPRIMITIVETYPE type,INT base,UINT min,UINT vertices,UINT first,
    UINT count){
  Hook& h=get();
  const std::uint64_t a[]{std::uint32_t(type),
      std::uint32_t(base),min,vertices,first,count};
  return h.execute(d,2,a,6,[&]()noexcept{
   return h.indexed?
     h.indexed(d,type,base,min,vertices,first,count):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE upHook(IDirect3DDevice9* d,
    D3DPRIMITIVETYPE type,UINT count,const void* vertices,UINT stride){
  Hook& h=get();
  const std::uint64_t a[]{std::uint32_t(type),count,stride};
  return h.execute(d,3,a,3,[&]()noexcept{
   return h.up?h.up(d,type,count,vertices,stride):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE indexedUpHook(IDirect3DDevice9* d,
    D3DPRIMITIVETYPE type,UINT min,UINT vertices,UINT count,
    const void* indices,D3DFORMAT format,const void* data,UINT stride){
  Hook& h=get();
  const std::uint64_t a[]{std::uint32_t(type),min,
     vertices,count,std::uint32_t(format),stride};
  return h.execute(d,4,a,6,[&]()noexcept{
   return h.indexedUp?h.indexedUp(d,type,min,vertices,count,
     indices,format,data,stride):D3DERR_INVALIDCALL;
  });
 }
 bool install(IDirect3DDevice9* d,Capture* cap)noexcept{
  if(!d||!cap||installed)return false;
  // D3D9 vtable method slots, not game-private offsets.
  constexpr unsigned indexes[]{81,82,83,84};
  void* detours[]{reinterpret_cast<void*>(&drawHook),
    reinterpret_cast<void*>(&indexedHook),
    reinterpret_cast<void*>(&upHook),
    reinterpret_cast<void*>(&indexedUpHook)};
  // Host test uses a deliberately non-null INVALID fake device
  // pointer. No native COM or vtable dereference is ever permitted
  // before ReadProcessMemory + executable-page validation succeeds.
  void** table=nullptr;
  SIZE_T read=0;
  if(!ReadProcessMemory(GetCurrentProcess(),d,&table,sizeof(table),&read)||
     read!=sizeof(table)||!table)return false;
  for(unsigned i=0;i<4;++i){
   void* entry=nullptr;read=0;
   const auto member=table+indexes[i];
   if(!ReadProcessMemory(GetCurrentProcess(),member,&entry,
         sizeof(entry),&read)||read!=sizeof(entry)||!entry)return false;
   MEMORY_BASIC_INFORMATION mbi{};
   if(!VirtualQuery(entry,&mbi,sizeof(mbi))||
      mbi.State!=MEM_COMMIT||
      (mbi.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
   const auto protect=mbi.Protect&0xffu;
   if(protect!=PAGE_EXECUTE&&protect!=PAGE_EXECUTE_READ&&
      protect!=PAGE_EXECUTE_READWRITE&&
      protect!=PAGE_EXECUTE_WRITECOPY)return false;
   target[i]=entry;
   for(unsigned j=0;j<i;++j)
    if(target[i]==target[j])return false;
  }
  const auto init=MH_Initialize();
  if(init!=MH_OK&&init!=MH_ERROR_ALREADY_INITIALIZED)return false;
  void* trampoline[4]{};
  std::uint32_t created=0,enabled=0;
  for(;created<4;++created){
   if(MH_CreateHook(target[created],detours[created],
                       &trampoline[created])!=MH_OK)break;
  }
  if(created==4){
   draw=reinterpret_cast<Draw>(trampoline[0]);
   indexed=reinterpret_cast<DrawIndexed>(trampoline[1]);
   up=reinterpret_cast<DrawUp>(trampoline[2]);
   indexedUp=reinterpret_cast<DrawIndexedUp>(trampoline[3]);
   for(;enabled<4;++enabled)
    if(MH_EnableHook(target[enabled])!=MH_OK)break;
   if(enabled==4){capture=cap;device=d;installed=true;return true;}
  }
  for(unsigned i=0;i<enabled;++i)MH_DisableHook(target[i]);
  for(unsigned i=0;i<created;++i)MH_RemoveHook(target[i]);
  draw=nullptr;indexed=nullptr;up=nullptr;indexedUp=nullptr;
  return false;
 }
 void detach(IDirect3DDevice9* d)noexcept{
  if(!installed||d!=device)return;
  capture=nullptr;device=nullptr;installed=false;
  for(auto p:target)if(p)MH_DisableHook(p);
  for(auto p:target)if(p)MH_RemoveHook(p);
  for(auto& p:target)p=nullptr;
  draw=nullptr;indexed=nullptr;up=nullptr;indexedUp=nullptr;
 }
};
} // namespace ldgf_c03_host_shadow
