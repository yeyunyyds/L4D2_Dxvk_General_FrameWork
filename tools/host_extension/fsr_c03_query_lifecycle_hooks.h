// SPDX-License-Identifier: MIT
#pragma once
// Real x64 Host observer of PUBLIC D3D9 COM query calls:
// IDirect3DDevice9::CreateQuery (slot 118)
// IDirect3DQuery9::Issue (slot 6).
// All original arguments, HRESULT and return pointers preserved.
// Query method hooked on first original successful CreateQuery and
// ONLY when its executable implementation is verified. A distinct
// query implementation or preexisting unseen Issue is fail-closed.
// No game-private symbols, query creation, Issue, GetData or GPU reads.
#include "fsr_c03_host_shadow_draw.h"
#include "fsr_c03_query_lifecycle_gate.h"
#include <cstddef>
#include <cstdint>
#include <mutex>
namespace ldgf_c03_query {
using CreateFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
                                             D3DQUERYTYPE,IDirect3DQuery9**);
using IssueFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DQuery9*,DWORD);
inline bool executableMethod(const void* ptr)noexcept{
 if(!ptr)return false;
 MEMORY_BASIC_INFORMATION mbi{};
 if(!VirtualQuery(ptr,&mbi,sizeof(mbi))||mbi.State!=MEM_COMMIT||
    (mbi.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
 const auto p=mbi.Protect&0xffu;
 return p==PAGE_EXECUTE||p==PAGE_EXECUTE_READ||
        p==PAGE_EXECUTE_READWRITE||p==PAGE_EXECUTE_WRITECOPY;
}
inline bool method(void* obj,unsigned slot,void*& entry)noexcept{
 entry=nullptr;
 if(!obj)return false;
 void** table=nullptr;SIZE_T got=0;
 if(!ReadProcessMemory(GetCurrentProcess(),obj,&table,
      sizeof(table),&got)||got!=sizeof(table)||!table)return false;
 got=0;
 if(!ReadProcessMemory(GetCurrentProcess(),table+slot,&entry,
      sizeof(entry),&got)||got!=sizeof(entry)||!entry)return false;
 return executableMethod(entry);
}
class Hooks {
 IDirect3DDevice9* device_=nullptr;
 ldgf_c03_host_shadow::Capture* capture_=nullptr;
 void* createTarget_=nullptr;
 void* issueTarget_=nullptr;
 CreateFn create_=nullptr;
 IssueFn issue_=nullptr;
 bool installed_=false,issueHooked_=false;
 std::mutex installLock_;
 Tracker tracker_{};
 static Hooks& self()noexcept{static Hooks hooks{};return hooks;}
 bool attachIssue(IDirect3DQuery9* q,D3DQUERYTYPE type)noexcept{
  void* target=nullptr;
  if(!method(q,6,target)){
   tracker_.poison(Refusal::ImplementationMismatch);
   return false;
  }
  {
   const std::lock_guard<std::mutex> lock(installLock_);
   if(issueTarget_&&target!=issueTarget_){
    tracker_.poison(Refusal::ImplementationMismatch);
    return false;
   }
   if(!issueHooked_){
    void* trampoline=nullptr;
    if(MH_CreateHook(target,reinterpret_cast<void*>(&onIssue),
         &trampoline)!=MH_OK){
     tracker_.poison(Refusal::ImplementationMismatch);
     return false;
    }
    issueTarget_=target;
    issue_=reinterpret_cast<IssueFn>(trampoline);
    if(MH_EnableHook(target)!=MH_OK){
     MH_RemoveHook(target);
     issueTarget_=nullptr;issue_=nullptr;
     tracker_.poison(Refusal::ImplementationMismatch);
     return false;
    }
    issueHooked_=true;
   }
  }
  return tracker_.registerQuery(q,std::uint32_t(type));
 }
 static HRESULT STDMETHODCALLTYPE onCreate(IDirect3DDevice9* d,
    D3DQUERYTYPE type,IDirect3DQuery9** output)noexcept{
  auto& h=self();
  // This serializes the actual ORIGINAL COM CreateQuery call, its
  // dynamic Issue-hook installation, and registry update against all
  // black/white shadow GPU Draws on this Host Device.
  auto nativeGate=h.tracker_.originalOperation();
  if(h.capture_&&h.device_==d&&
     !ldgf_c03_host_shadow::g_shadowReentrant)
    h.capture_->originalMutation(
       ldgf_c03_shadow_mutation::Reason::QueryIssue);
  const HRESULT hr=h.create_?h.create_(d,type,output):D3DERR_INVALIDCALL;
  if(h.installed_&&h.device_==d&&SUCCEEDED(hr)&&output){
   if(!*output||!h.attachIssue(*output,type)){
    h.tracker_.poison(Refusal::ImplementationMismatch);
    if(h.capture_)h.capture_->originalMutation(
        ldgf_c03_shadow_mutation::Reason::QueryIssue);
   }
  }
  return hr;
 }
 static HRESULT STDMETHODCALLTYPE onIssue(IDirect3DQuery9* q,
                                          DWORD flags)noexcept{
  auto& h=self();
  auto nativeGate=h.tracker_.originalOperation();
  // An ORIGINAL Issue during the selected UI tail always invalidates
  // it, even when Issue(END) closes an otherwise safe query.
  if(h.capture_&&!ldgf_c03_host_shadow::g_shadowReentrant)
   h.capture_->originalMutation(
      ldgf_c03_shadow_mutation::Reason::QueryIssue);
  const HRESULT hr=h.issue_?h.issue_(q,flags):D3DERR_INVALIDCALL;
  if(h.installed_)h.tracker_.issue(q,flags,SUCCEEDED(hr));
  return hr;
 }
public:
 Hooks()=default;
 Hooks(const Hooks&)=delete;
 Hooks& operator=(const Hooks&)=delete;
 static Hooks& get()noexcept{return self();}
 Tracker& tracker()noexcept{return tracker_;}
 bool installed()const noexcept{return installed_;}
 bool issueInstalled()const noexcept{return issueHooked_;}
 bool install(IDirect3DDevice9* device,
              ldgf_c03_host_shadow::Capture* capture)noexcept{
  if(!device||!capture||installed_)return false;
  void* target=nullptr;
  if(!method(device,118,target))return false;
  const auto init=MH_Initialize();
  if(init!=MH_OK&&init!=MH_ERROR_ALREADY_INITIALIZED)return false;
  void* trampoline=nullptr;
  if(MH_CreateHook(target,reinterpret_cast<void*>(&onCreate),
       &trampoline)!=MH_OK)return false;
  createTarget_=target;
  create_=reinterpret_cast<CreateFn>(trampoline);
  device_=device;capture_=capture;
  tracker_.enable();
  installed_=true;
  if(MH_EnableHook(target)!=MH_OK){
   installed_=false;
   tracker_.disable();
   capture_=nullptr;device_=nullptr;
   create_=nullptr;createTarget_=nullptr;
   MH_RemoveHook(target);
   return false;
  }
  return true;
 }
 void detach(IDirect3DDevice9* device)noexcept{
  if(!installed_||device!=device_)return;
  tracker_.disable();
  if(capture_)capture_->bindQueryTracker(nullptr);
  capture_=nullptr;device_=nullptr;installed_=false;
  if(issueHooked_){
   MH_DisableHook(issueTarget_);
   MH_RemoveHook(issueTarget_);
  }
  if(createTarget_){
   MH_DisableHook(createTarget_);
   MH_RemoveHook(createTarget_);
  }
  createTarget_=issueTarget_=nullptr;
  create_=nullptr;issue_=nullptr;
  issueHooked_=false;
 }
};
} // namespace ldgf_c03_query
