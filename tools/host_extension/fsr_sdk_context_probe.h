// SPDX-License-Identifier: MIT
#pragma once
// Standalone opt-in FSR3 context initialization probe. NO SDK dispatch,
// command-buffer recording, queue submission, output or Present changes.
// Context creation may allocate native GPU resources; guarded at two levels.
#include "../fsr_backend_api.h"
#include "../ldgf_fsr_trial_api.h"
#include <windows.h>
#include <string>
#include <stdexcept>
#include <cstdio>

namespace ldgf_fsr_context {
struct Result {
 bool dllLoaded=false,legacyAbi=false,trialAbi=false,created=false,destroyed=false;
 char detail[256]{};
};
class Dll {
 HMODULE handle_{};
public:
 Dll()=default;
 Dll(const Dll&)=delete;
 Dll& operator=(const Dll&)=delete;
 ~Dll(){if(handle_)FreeLibrary(handle_);}
 HMODULE get() const noexcept{return handle_;}
 void load(const wchar_t* fullPath) {
  // Explicit fully qualified local drive path, never a bare DLL basename,
  // a network share, or a relative path searched in the game's directory.
  if(!fullPath||!((fullPath[0]>=L'A'&&fullPath[0]<=L'Z')||
                  (fullPath[0]>=L'a'&&fullPath[0]<=L'z'))||
     fullPath[1]!=L':'||fullPath[2]!=L'\\'||
     fullPath[3]==0)
    throw std::runtime_error("FSR probe requires absolute local drive DLL path");
  handle_=LoadLibraryExW(fullPath,nullptr,
    LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
  if(!handle_)throw std::runtime_error("FSR probe DLL load failed");
 }
};
inline bool requested() noexcept {
 wchar_t v[3]{};
 const DWORD n=GetEnvironmentVariableW(L"LDGF_HOST_FSR_CONTEXT_PROBE",v,3);
 return n==1u&&v[0]==L'1'&&v[1]==L'\0';
}
inline Result once(VkDevice device,VkPhysicalDevice physical,
                   uint32_t width,uint32_t height) noexcept {
 Result r{};
 try{
  if(!device||!physical||width<64||height<64||width>2560||height>1440)
   throw std::runtime_error("FSR probe invalid Host Vulkan owner/extent");
  wchar_t dllPath[1024]{};
  const DWORD n=GetEnvironmentVariableW(L"LDGF_HOST_FSR_TRIAL_DLL",
                                        dllPath,1024);
  if(!n||n>=1024)throw std::runtime_error("FSR probe absolute DLL path missing");
  Dll dll;dll.load(dllPath);r.dllLoaded=true;
  auto legacy=reinterpret_cast<LdbFsrGetApi>(
    GetProcAddress(dll.get(),"LdbFsrGetInterface"));
  using TrialGet=const ldgf_fsr_trial::Api*(*)(uint32_t);
  auto trial=reinterpret_cast<TrialGet>(
    GetProcAddress(dll.get(),"LdgfFsrGetTrialInterface"));
  if(!legacy||!trial)throw std::runtime_error("FSR probe missing exports");
  const LdbFsrApi* api=legacy(LDB_FSR_API_VERSION);
  r.legacyAbi=api&&api->version==LDB_FSR_API_VERSION&&
      api->size==sizeof(LdbFsrApi)&&api->create&&api->destroy&&api->dispatch;
  const auto* experimental=trial(ldgf_fsr_trial::Version);
  r.trialAbi=experimental&&experimental->version==ldgf_fsr_trial::Version&&
     experimental->size==sizeof(ldgf_fsr_trial::Api)&&
     experimental->dispatch&&experimental->reset;
  if(!r.legacyAbi||!r.trialAbi)throw std::runtime_error("FSR probe ABI mismatch");
  void* context=nullptr;
  char error[256]{};
  const int status=api->create(device,physical,width,height,
                               &context,error,sizeof(error));
  if(status!=0||!context){
   // A non-null partial context on failure is not a documented owner;
   // never assume it can be safely passed to destroy.
   throw std::runtime_error(error[0]?error:"FSR probe context create failed");
  }
  r.created=true;
  api->destroy(context);
  r.destroyed=true;
  std::snprintf(r.detail,sizeof(r.detail),"ok");
 }catch(const std::exception& e){
  std::snprintf(r.detail,sizeof(r.detail),"%s",e.what());
 }catch(...){
  std::snprintf(r.detail,sizeof(r.detail),"unknown error");
 }
 return r;
}
} // namespace ldgf_fsr_context
