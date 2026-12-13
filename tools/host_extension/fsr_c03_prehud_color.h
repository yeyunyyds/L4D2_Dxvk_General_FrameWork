// SPDX-License-Identifier: MIT
#pragma once
// Actual Host-side D3D9 StretchRect snapshot at the FIRST candidate
// alpha-blended backbuffer draw message. Never a verified HUD or
// tone-mapped scene proof until original command ordering is validated.
// No native Vulkan/FFX Submit; only D3D9's own queued copy.
#include "../../integration/host_extension/f7_prehud_witness.h"
#include "fsr_c03_dual_color_contract.h"
#include "fsr_c03_deferred_handoff.h"
#include "fsr_asteria_v2_ticket.h"
#include <windows.h>
#include <d3d9.h>
#include <array>
#include <atomic>
#include <cstdint>
namespace ldgf_c03_prehud {
inline constexpr std::uint32_t Slots=3;
enum class Stage:std::uint8_t { Free,Pending,Ready };
struct Receipt {
 std::uint32_t generation=0,stageUid=0,candidateUid=0,presentUid=0;
 std::uint32_t epoch=0,width=0,height=0,format=0,slot=UINT32_MAX;
 std::uint64_t serial=0;
 bool candidateOnly=true,d3d9CopyIssued=false,originalPresentSucceeded=false;
 bool hudCertified=false,overlayCertified=false,toneMappedCertified=false;
 bool sdkDispatched=false,generatedPresent=false;
 std::uint32_t beforePresentUid=0;
 bool finalDisplayColorCopied=false;
 bool gpuCopiesComplete=false; // EVENT query was signaled after BOTH copies
 ldgf_asteria_v2::Ticket nativeTicket{};
 bool nativeTicketExactlyRequeried=false;
};
class Capture {
 struct Entry {
  IDirect3DSurface9* snapshot=nullptr;
  IDirect3DSurface9* finalSnapshot=nullptr;
  IDirect3DSurface9* sourceBackbuffer=nullptr;
  IDirect3DQuery9* copyCompletion=nullptr;
  bool completionFailed=false;
  Stage stage=Stage::Free;
  Receipt receipt{};
  std::uint32_t gpuReaders=0;
 };
 // Reserve one retirement record per distinct borrowed source on admission.
 // These private tokens never cross IPC. IDs are not reused across Captures.
 static constexpr unsigned ReaderLimit=16;
 struct Reader { std::uint64_t token=0; Entry* source=nullptr; };
 std::array<Reader,ReaderLimit> readers_{};
 std::array<Entry,Slots> retired_{};
 std::array<Entry,Slots> entries_{};
 static std::uint64_t nextToken()noexcept{
  static std::atomic<std::uint64_t> last{0};
  auto n=last.load(std::memory_order_relaxed);
  while(n!=UINT64_MAX){
   if(last.compare_exchange_weak(n,n+1,std::memory_order_relaxed))return n+1;
  }
  return 0;
 }
 unsigned reservedSources()const noexcept{
  unsigned n=0;
  for(const auto& e:entries_)if(e.gpuReaders)++n;
  for(const auto& e:retired_)if(e.snapshot)++n;
  return n;
 }
 std::uint32_t pending_=UINT32_MAX,kept_=0;
 ldgf_c03_deferred::SourceWatermark lastSource_{};
 bool blocked_=false;
 static void release(Entry& e)noexcept{
  if(e.snapshot)e.snapshot->Release();
  if(e.finalSnapshot)e.finalSnapshot->Release();
  if(e.sourceBackbuffer)e.sourceBackbuffer->Release();
  if(e.copyCompletion)e.copyCompletion->Release();
  e={};
 }
 static bool sameComIdentity(IDirect3DSurface9* a,
                             IDirect3DSurface9* b)noexcept{
  if(!a||!b)return false;
  IUnknown *left=nullptr,*right=nullptr;
  const bool ok=SUCCEEDED(a->QueryInterface(
      IID_IUnknown,reinterpret_cast<void**>(&left)))&&left&&
     SUCCEEDED(b->QueryInterface(
      IID_IUnknown,reinterpret_cast<void**>(&right)))&&right;
  const bool same=ok&&left==right;
  if(right)right->Release();
  if(left)left->Release();
  return same;
 }
 // Never flush or block from the rendering callback. A successful
 // StretchRect only enqueues a copy; the EVENT is issued AFTER the final
 // copy and proves completion of both copies on this D3D9 device.
 static bool gpuReady(Entry& e)noexcept{
  if(e.receipt.gpuCopiesComplete)return true;
  if(e.completionFailed||!e.copyCompletion)return false;
  BOOL complete=FALSE;
  const HRESULT hr=e.copyCompletion->GetData(&complete,sizeof(complete),0);
  if(hr==S_OK&&complete==TRUE){
   e.receipt.gpuCopiesComplete=true;
   return true;
  }
  if(hr!=S_FALSE){e.completionFailed=true;}
  return false;
 }
public:
 Capture()=default;
 Capture(const Capture&)=delete;
 Capture& operator=(const Capture&)=delete;
 ~Capture(){clear();}
 void clear()noexcept{
  for(auto& item:entries_){
   if(item.gpuReaders){
    // First borrow reserved space, so moving never evicts another owner.
    for(auto& old:retired_)if(!old.snapshot){
     old=item;
     for(auto& r:readers_)if(r.source==&item)r.source=&old;
     item={};break;
    }
   }else release(item);
  }
  pending_=UINT32_MAX;kept_=0;lastSource_.reset();blocked_=false;
 }
 bool blocked()const noexcept{return blocked_;}
 std::uint32_t kept()const noexcept{return kept_;}
 struct GpuCopyStatus {
  std::uint32_t completed=0,pending=0,failed=0;
 };
 GpuCopyStatus copyStatus()const noexcept{
  GpuCopyStatus status{};
  for(const auto& e:entries_){
   if(e.stage!=Stage::Ready)continue;
   if(e.receipt.gpuCopiesComplete)++status.completed;
   else if(e.completionFailed)++status.failed;
   else ++status.pending;
  }
  return status;
 }
 // Poll all successfully presented sources, preserving their original
 // GPU-copy fences and exact serial/epoch/UID identities. The list is
 // sorted oldest first so native backpressure never silently pairs a
 // newer source with an unrelated older frame.
 std::uint32_t collectReady(std::array<Receipt,Slots>& result)noexcept{
  result={};
  std::uint32_t count=0;
  for(auto& item:entries_){
   if(item.stage!=Stage::Ready||!item.snapshot||!item.finalSnapshot||
      !item.receipt.originalPresentSucceeded||!gpuReady(item))continue;
   auto i=count++;
   while(i&&result[i-1].serial>item.receipt.serial){
    result[i]=result[i-1];--i;
   }
   result[i]=item.receipt;
  }
  return count;
 }
 // The shadow branch must not recycle its private black/white images
 // while an EXACT pre-HUD scene exists but is still waiting on the
 // original D3D9 GPU. A failed/cancelled/evicted source cannot hold it.
 bool hasLiveSource(std::uint32_t generation,std::uint32_t epoch,
                    std::uint64_t serial,std::uint32_t stageUid,
                    std::uint32_t candidateUid,
                    std::uint32_t presentUid)const noexcept{
  for(const auto& item:entries_)
   if(item.stage==Stage::Ready&&!item.completionFailed&&
      item.snapshot&&item.finalSnapshot&&
      item.receipt.originalPresentSucceeded&&
      item.receipt.generation==generation&&
      item.receipt.epoch==epoch&&
      item.receipt.serial==serial&&
      item.receipt.stageUid==stageUid&&
      item.receipt.candidateUid==candidateUid&&
      item.receipt.presentUid==presentUid)
    return true;
  return false;
 }
 bool pendingMatches(std::uint32_t generation,
                     std::uint32_t candidateUid,
                     std::uint64_t serial)const noexcept{
  return pending_<Slots&&entries_[pending_].stage==Stage::Pending&&
    entries_[pending_].receipt.generation==generation&&
    entries_[pending_].receipt.candidateUid==candidateUid&&
    entries_[pending_].receipt.serial==serial;
 }
 bool capture(IDirect3DDevice9* device,std::uint32_t generation,
              std::uint32_t stageUid,std::uint32_t candidateUid,
              const ldgf_bridge::F7PreHudWitness& w)noexcept{
  if(blocked_||!device||!generation||!stageUid||
     !candidateUid||candidateUid<=stageUid||pending_!=UINT32_MAX||
     !lastSource_.canClaim(generation,w.epoch,w.serial,generation,w.epoch)||
     !ldgf_bridge::f7DisplayColor(w.format))return false;
  IDirect3DSurface9 *rt=nullptr,*back=nullptr,*copy=nullptr;
  const auto done=[&](){if(copy)copy->Release();if(back)back->Release();
                        if(rt)rt->Release();};
  D3DVIEWPORT9 vp{};D3DSURFACE_DESC rd{},bd{};
  DWORD blend=0,z=1;
  const bool valid=SUCCEEDED(device->GetViewport(&vp))&&
     SUCCEEDED(device->GetRenderState(D3DRS_ALPHABLENDENABLE,&blend))&&
     SUCCEEDED(device->GetRenderState(D3DRS_ZENABLE,&z))&&
     SUCCEEDED(device->GetRenderTarget(0,&rt))&&rt&&
     SUCCEEDED(device->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back))&&back&&
     SUCCEEDED(rt->GetDesc(&rd))&&SUCCEEDED(back->GetDesc(&bd))&&
     sameComIdentity(rt,back)&&blend!=FALSE&&z==D3DZB_FALSE&&
     !vp.X&&!vp.Y&&vp.MinZ==0.f&&vp.MaxZ==1.f&&
     vp.Width==w.width&&vp.Height==w.height&&
     rd.Width==w.width&&rd.Height==w.height&&
     bd.Width==w.width&&bd.Height==w.height&&
     rd.Format==bd.Format&&std::uint32_t(bd.Format)==w.format&&
     rd.MultiSampleType==D3DMULTISAMPLE_NONE&&
     bd.MultiSampleType==D3DMULTISAMPLE_NONE;
  if(!valid){done();return false;}
  std::uint32_t slot=UINT32_MAX;
  for(std::uint32_t i=0;i<Slots;++i)
   if(entries_[i].stage==Stage::Free){slot=i;break;}
  if(slot==UINT32_MAX){
   // No outstanding external native leases exist in this experiment.
   // Keep only TWO newest successful candidates; retire the oldest.
   for(std::uint32_t i=0;i<Slots;++i)
    if(entries_[i].stage==Stage::Ready&&!entries_[i].gpuReaders&&
       gpuReady(entries_[i])&&
       (slot==UINT32_MAX||
        ldgf_c03_deferred::preferReusable(
         generation,w.epoch,
         entries_[i].receipt.generation,entries_[i].receipt.epoch,
         entries_[i].receipt.serial,
         entries_[slot].receipt.generation,entries_[slot].receipt.epoch,
         entries_[slot].receipt.serial)))slot=i;
   if(slot==UINT32_MAX){done();return false;}
   release(entries_[slot]);
   --kept_;
  }
  if(FAILED(device->CreateRenderTarget(w.width,w.height,bd.Format,
       D3DMULTISAMPLE_NONE,0,FALSE,&copy,nullptr))||!copy){
   done();return false;
  }
  const HRESULT copied=device->StretchRect(
     back,nullptr,copy,nullptr,D3DTEXF_NONE);
  if(FAILED(copied)){done();return false;}
  auto& item=entries_[slot];
  item.snapshot=copy;copy=nullptr;
  item.sourceBackbuffer=back;back=nullptr; // exact COM origin
  item.stage=Stage::Pending;
  item.receipt={generation,stageUid,candidateUid,0,w.epoch,
       w.width,w.height,w.format,slot,w.serial,true,true,false,
       false,false,false,false,false};
  pending_=slot;
  // Commit only after the real D3D9 private-copy command was queued.
  // The upstream F7 continuity gate determines the active epoch; a
  // legal source epoch rollover must not be mistaken for serial replay.
  if(!lastSource_.claim(generation,w.epoch,w.serial,generation,w.epoch)){
   // A successful copy cannot be unsubmitted. Fail closed, retaining
   // its private owner rather than permitting a false new source.
   blocked_=true;return false;
  }
  done();return true;
 }
 // A second independently queued D3D9 copy in the SAME original
 // Host BeforePresent callback preserves the FINAL, already-composited
 // display backbuffer before the actual primary Present is invoked.
 // The earlier alpha-boundary and this final color remain distinct
 // private IDirect3DSurface9 COM owners until retirement.
 bool captureFinal(IDirect3DDevice9* d,std::uint32_t gen,
                   std::uint32_t beforePresentUid)noexcept{
  if(blocked_||!d||pending_>=Slots)return false;
  auto& item=entries_[pending_];
  auto& r=item.receipt;
  if(item.stage!=Stage::Pending||!item.snapshot||
     gen!=r.generation||!beforePresentUid||
     beforePresentUid<=r.candidateUid||item.finalSnapshot||
     r.finalDisplayColorCopied)return false;
  IDirect3DSurface9 *back=nullptr,*copy=nullptr;
  IDirect3DQuery9 *complete=nullptr;
  // Unsupported EVENT queries must fail closed, not imply GPU readiness.
  if(FAILED(d->CreateQuery(D3DQUERYTYPE_EVENT,&complete))||!complete)
   return false;
  const bool backReady=SUCCEEDED(d->GetBackBuffer(
      0,0,D3DBACKBUFFER_TYPE_MONO,&back))&&back;
  D3DSURFACE_DESC desc{};
  const bool format=backReady&&item.sourceBackbuffer&&
     sameComIdentity(item.sourceBackbuffer,back)&&
     SUCCEEDED(back->GetDesc(&desc))&&
     desc.Width==r.width&&desc.Height==r.height&&
     std::uint32_t(desc.Format)==r.format&&
     desc.MultiSampleType==D3DMULTISAMPLE_NONE;
  bool done=false;
  if(format&&SUCCEEDED(d->CreateRenderTarget(
       r.width,r.height,desc.Format,D3DMULTISAMPLE_NONE,0,
       FALSE,&copy,nullptr))&&copy){
   done=SUCCEEDED(d->StretchRect(
      back,nullptr,copy,nullptr,D3DTEXF_NONE))&&
     SUCCEEDED(complete->Issue(D3DISSUE_END));
  }
  if(back)back->Release();
  if(!done){if(copy)copy->Release();complete->Release();return false;}
  item.copyCompletion=complete;
  item.finalSnapshot=copy;
  r.beforePresentUid=beforePresentUid;
  r.finalDisplayColorCopied=true;
  return true;
 }
 bool attachNativeTicket(std::uint32_t gen,std::uint32_t beforeUid,
                         const ldgf_asteria_v2::Ticket& ticket,
                         bool exactlyRequeried,
                         Receipt* bound=nullptr)noexcept{
  if(bound)*bound={};
  if(!exactlyRequeried||pending_>=Slots||!beforeUid)return false;
  auto& entry=entries_[pending_];
  auto& r=entry.receipt;
  if(entry.stage!=Stage::Pending||gen!=r.generation||
     beforeUid!=r.beforePresentUid||
     !r.finalDisplayColorCopied||!entry.finalSnapshot||
     r.nativeTicketExactlyRequeried||!ticket.acquireId||
     ticket.width!=r.width||ticket.height!=r.height)return false;
  ldgf_live_handoff::NativeTicket native{};
  if(!ldgf_asteria_v2::validateTicket(
      ticket,ticket.registration,ticket.device,
      ticket.swapchain,ticket.generation,ticket.frame,
      ticket.width,ticket.height,native))return false;
  r.nativeTicket=ticket;
  r.nativeTicketExactlyRequeried=true;
  if(bound)*bound=r;
  return true;
 }
 Receipt afterPresent(std::uint32_t gen,std::uint32_t uid,
                      bool success)noexcept{
  Receipt result{};
  if(pending_>=Slots)return result;
  auto& item=entries_[pending_];
  result=item.receipt;
  pending_=UINT32_MAX;
  if(item.stage!=Stage::Pending||gen!=result.generation||
     uid<=result.candidateUid||
     !result.beforePresentUid||uid!=result.beforePresentUid||
     !result.finalDisplayColorCopied||!item.finalSnapshot||!success){
   release(item);blocked_=true;return result;
  }
  item.receipt.presentUid=uid;
  item.receipt.originalPresentSucceeded=true;
  // Do not hold the original swapchain backbuffer across another frame.
  if(item.sourceBackbuffer){
   item.sourceBackbuffer->Release();item.sourceBackbuffer=nullptr;
  }
  item.stage=Stage::Ready;
  ++kept_;result=item.receipt;return result;
 }
 bool pair(Receipt& older,Receipt& newer)noexcept{
  older={};newer={};
  Entry *a=nullptr,*b=nullptr;
  // Select by frame identity FIRST. Never silently fall back to older
  // completed snapshots while the newest source is still in flight.
  for(auto& item:entries_){
   if(item.stage!=Stage::Ready||!item.snapshot||!item.finalSnapshot)continue;
   if(!b||item.receipt.serial>b->receipt.serial){
    a=b;b=&item;
   }else if(!a||item.receipt.serial>a->receipt.serial)a=&item;
  }
  if(!a||!b||!gpuReady(*a)||!gpuReady(*b))return false;
  const auto toContract=[](const Receipt& r){
   ldgf_c03_dual_color::Source x{};
   x.generation=r.generation;x.epoch=r.epoch;
   x.width=r.width;x.height=r.height;x.format=r.format;
   x.stageUid=r.stageUid;x.alphaUid=r.candidateUid;
   x.beforeUid=r.beforePresentUid;x.presentUid=r.presentUid;
   x.serial=r.serial;x.preAlphaCopied=r.d3d9CopyIssued;
   x.finalCopied=r.finalDisplayColorCopied;
   x.presentConfirmed=r.originalPresentSucceeded;
   x.gpuCopiesComplete=r.gpuCopiesComplete;
   return x;
  };
  if(ldgf_c03_dual_color::assess(
      toContract(a->receipt),toContract(b->receipt))!=
     ldgf_c03_dual_color::Decision::PrivatePairedColorsOnly)return false;
  older=a->receipt;newer=b->receipt;
  return true;
 }
 // Acquire both private real D3D9 colors for a future GPU converter.
 // Returned AddRef owners MUST be Released by the caller. No raw COM
 // pointer crosses IPC or grants a Layer/FFX frame-generation lease.
 bool acquireColors(std::uint32_t slot,std::uint32_t gen,
                    std::uint64_t serial,
                    IDirect3DSurface9** preHud,
                    IDirect3DSurface9** finalDisplay,std::uint64_t& token)noexcept{
  if(token||!preHud||!finalDisplay)return false;
  *preHud=nullptr;*finalDisplay=nullptr;
  if(slot>=Slots)return false;
  auto& item=entries_[slot];
  if(item.stage!=Stage::Ready||item.gpuReaders==UINT32_MAX||
     !item.snapshot||
     !item.finalSnapshot||!item.receipt.originalPresentSucceeded||
     !item.receipt.finalDisplayColorCopied||
     item.receipt.generation!=gen||item.receipt.serial!=serial||
     !gpuReady(item))return false;
  // Keep BOTH source slots unavailable for reuse until the caller
  // verifies its own GPU consumption fence and returns the lease.
  if(reservedSources()>=Slots && !item.gpuReaders)return false;
  Reader* reader=nullptr;
  for(auto& r:readers_)if(!r.token){reader=&r;break;}
  if(!reader || !(token=nextToken()))return false;
  *reader={token,&item};
  ++item.gpuReaders;
  item.snapshot->AddRef();item.finalSnapshot->AddRef();
  *preHud=item.snapshot;*finalDisplay=item.finalSnapshot;
  return true;
 }
 // Call this ONLY after the downstream conversion fence has retired.
 // The caller separately Release()s both AddRef COM pointers.
 bool releaseColors(std::uint64_t token,bool consumerGpuFenceComplete)noexcept{
  if(!token||!consumerGpuFenceComplete)return false;
  for(auto& reader:readers_)if(reader.token==token){
   auto& source=*reader.source;
   if(source.gpuReaders==1){
    for(auto& old:retired_)if(&source==&old){
     IDirect3DDevice9* device=nullptr;
     if(FAILED(old.snapshot->GetDevice(&device))||!device)return false;
     const HRESULT state=device->TestCooperativeLevel();
     device->Release();
     if(state!=D3D_OK)return false; // Leave token and refs for a safe retry.
     release(old);reader={};return true;
    }
   }
   --source.gpuReaders;reader={};return true;
  }
  return false;
 }

};
} // namespace ldgf_c03_prehud
