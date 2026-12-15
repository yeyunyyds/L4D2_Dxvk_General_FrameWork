// SPDX-License-Identifier: MIT
#pragma once
// Actual native Win64 D3D9 stateblock observation for C03 black/white
// replay. IDirect3DStateBlock9::Apply changes many device states WITHOUT
// calling individual Device9 SetRenderState/SetTexture/SetShader hooks.
// Public ABI only: Device9 59/60/61 create/begin/end, and stateblock
// methods 4 Capture / 5 Apply. No game offsets or stateblock mutation.
// NOTE: a stateblock created before this device hook was installed is
// NOT discoverable from the D3D9 public interface. This is conservative
// observation, NOT complete prior-state proof; alpha stays UNPROVEN.
#include "fsr_c03_host_shadow_draw.h"
#include <array>
namespace ldgf_c03_stateblock {
using Capture=ldgf_c03_host_shadow::Capture;
using Reason=ldgf_c03_shadow_mutation::Reason;
using Create=HRESULT(STDMETHODCALLTYPE*)(
 IDirect3DDevice9*,D3DSTATEBLOCKTYPE,IDirect3DStateBlock9**);
using Begin=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*);
using End=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,IDirect3DStateBlock9**);
using SbCapture=HRESULT(STDMETHODCALLTYPE*)(IDirect3DStateBlock9*);
using SbApply=HRESULT(STDMETHODCALLTYPE*)(IDirect3DStateBlock9*);
class Hooks {
 IDirect3DDevice9* device_=nullptr;
 Capture* capture_=nullptr; // borrowed, detached before Capture release
 std::array<void*,5> targets_{};
 std::array<void*,5> trampolines_{};
 bool broken_=false; // unhookable new StateBlock -> no private replay
 static bool target(void* object,unsigned index,void*& out)noexcept{
  out=nullptr;
  if(!object)return false;
  void** vtable=nullptr;SIZE_T read=0;
  if(!ReadProcessMemory(GetCurrentProcess(),object,&vtable,
     sizeof(vtable),&read)||read!=sizeof(vtable)||!vtable)return false;
  read=0;
  if(!ReadProcessMemory(GetCurrentProcess(),vtable+index,&out,
     sizeof(out),&read)||read!=sizeof(out)||!out)return false;
  MEMORY_BASIC_INFORMATION mbi{};
  if(!VirtualQuery(out,&mbi,sizeof(mbi))||mbi.State!=MEM_COMMIT||
     (mbi.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
  const auto p=mbi.Protect&0xffu;
  return p==PAGE_EXECUTE||p==PAGE_EXECUTE_READ||
         p==PAGE_EXECUTE_READWRITE||p==PAGE_EXECUTE_WRITECOPY;
 }
 bool watch(void* object,unsigned index,unsigned slot,
            void* detour)noexcept{
  void* method=nullptr;
  if(!target(object,index,method))return false;
  if(targets_[slot])return targets_[slot]==method;
  for(unsigned i=0;i<targets_.size();++i)
   if(targets_[i]==method)return false;
  const MH_STATUS status=MH_Initialize();
  if(status!=MH_OK&&status!=MH_ERROR_ALREADY_INITIALIZED)return false;
  void* original=nullptr;
  if(MH_CreateHook(method,detour,&original)!=MH_OK||!original)
   return false;
  targets_[slot]=method;trampolines_[slot]=original;
  if(MH_EnableHook(method)!=MH_OK){
   targets_[slot]=nullptr;trampolines_[slot]=nullptr;
   MH_RemoveHook(method);return false;
  }
  return true;
 }
 void observe(Reason reason)noexcept{
  if(!capture_)return;
  if(ldgf_c03_host_shadow::g_shadowReentrant)
   ldgf_c03_host_shadow::g_shadowUnexpectedNestedCall=true;
  else capture_->originalMutation(reason);
 }
 template<class F>
 HRESULT forward(Reason reason,F&& orig)noexcept{
  auto gate=capture_?capture_->originalGate():
    ldgf_c03_query::Tracker::Operation{};
  observe(reason);
  return orig();
 }
 bool coverStateBlock(IDirect3DStateBlock9* stateblock)noexcept{
  if(!stateblock)return false;
  // Same public slots 4/5 on every StateBlock9. Different code
  // implementations after first hook are refused as unobservable.
  return watch(stateblock,4,3,reinterpret_cast<void*>(&onCapture))&&
         watch(stateblock,5,4,reinterpret_cast<void*>(&onApply));
 }
 static HRESULT STDMETHODCALLTYPE onCreate(IDirect3DDevice9* d,
    D3DSTATEBLOCKTYPE type,IDirect3DStateBlock9** output)noexcept{
  auto& h=get();
  return h.forward(Reason::StateBlockCreate,[&]()noexcept{
   const auto orig=reinterpret_cast<Create>(h.trampolines_[0]);
   const HRESULT hr=orig?orig(d,type,output):D3DERR_INVALIDCALL;
   if(SUCCEEDED(hr)){
    if(!output||!*output||!h.coverStateBlock(*output))
     h.broken_=true;
   }else if(output&&*output){
    // Invalid D3D9 success/failure contract: still cannot infer safe.
    h.broken_=true;
   }
   return hr; // preserve exact HRESULT and stateblock pointer
  });
 }
 static HRESULT STDMETHODCALLTYPE onBegin(IDirect3DDevice9* d)noexcept{
  auto& h=get();
  return h.forward(Reason::StateBlockBegin,[&]()noexcept{
   auto orig=reinterpret_cast<Begin>(h.trampolines_[1]);
   return orig?orig(d):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onEnd(IDirect3DDevice9* d,
    IDirect3DStateBlock9** output)noexcept{
  auto& h=get();
  return h.forward(Reason::StateBlockEnd,[&]()noexcept{
   auto orig=reinterpret_cast<End>(h.trampolines_[2]);
   const HRESULT hr=orig?orig(d,output):D3DERR_INVALIDCALL;
   if(SUCCEEDED(hr)){
    if(!output||!*output||!h.coverStateBlock(*output))
     h.broken_=true;
   }else if(output&&*output){
    h.broken_=true;
   }
   return hr;
  });
 }
 static HRESULT STDMETHODCALLTYPE onCapture(IDirect3DStateBlock9* sb)noexcept{
  auto& h=get();
  return h.forward(Reason::StateBlockCapture,[&]()noexcept{
   auto orig=reinterpret_cast<SbCapture>(h.trampolines_[3]);
   return orig?orig(sb):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onApply(IDirect3DStateBlock9* sb)noexcept{
  auto& h=get();
  return h.forward(Reason::StateBlockApply,[&]()noexcept{
   auto orig=reinterpret_cast<SbApply>(h.trampolines_[4]);
   return orig?orig(sb):D3DERR_INVALIDCALL;
  });
 }
public:
 static Hooks& get()noexcept{static Hooks h{};return h;}
 bool attach(IDirect3DDevice9* device,Capture* capture)noexcept{
  if(!device||!capture||device_||capture_)return false;
  // Hooks are installed as part of DeviceCreated before any C03
  // capture is armed. Roll back all partial targets on failure.
  device_=device;capture_=capture;broken_=false;
  const bool ok=
    watch(device,59,0,reinterpret_cast<void*>(&onCreate))&&
    watch(device,60,1,reinterpret_cast<void*>(&onBegin))&&
    watch(device,61,2,reinterpret_cast<void*>(&onEnd));
  if(!ok)detach(device);
  return ok;
 }
 static bool probe(IDirect3DDevice9* d,Capture* owner)noexcept{
  const auto& h=get();
  return h.device_==d&&h.capture_==owner&&!h.broken_&&
    h.targets_[0]&&h.targets_[1]&&h.targets_[2];
 }
 bool broken()const noexcept{return broken_;}
 void detach(IDirect3DDevice9* device)noexcept{
  if(!device_||device_!=device)return;
  capture_=nullptr;device_=nullptr;broken_=false;
  for(auto t:targets_)if(t)MH_DisableHook(t);
  for(auto t:targets_)if(t)MH_RemoveHook(t);
  targets_={};trampolines_={};
 }
};
} // namespace ldgf_c03_stateblock
