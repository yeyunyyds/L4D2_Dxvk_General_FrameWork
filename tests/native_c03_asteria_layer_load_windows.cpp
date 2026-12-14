// SPDX-License-Identifier: MIT
// Actual independent x64 LoadLibrary/GetProcAddress proof of newly LINKED
// pinned MIT Asteria Layer. Does not create Vulkan objects, launch L4D2,
// submit FFX or invoke any generated Present.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../tools/host_extension/fsr_asteria_v2_ticket.h"
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <type_traits>

int wmain(int argc,wchar_t** argv){
 if(argc!=2||!argv[1]||!*argv[1])return 2;
 HMODULE module=LoadLibraryExW(argv[1],nullptr,
   LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
 if(!module){
  std::fwprintf(stderr,L"LDGF_LAYER_LOAD_REFUSED winerr=%lu\n",GetLastError());
  return 3;
 }
 const char* exports[]={
  "vkNegotiateLoaderLayerInterfaceVersion",
  "vkGetInstanceProcAddr",
  "vkGetDeviceProcAddr",
  "AsteriaRegisterFrameInputProviderV1",
  "AsteriaQueryFrameInputTicketV1",
  "AsteriaSubmitFrameInputsV2",
  "AsteriaQueryFrameInputConsumerV1",
  "AsteriaQueryFrameInputConsumerExactV2",
  "AsteriaArmFrameInputReadyV1"
 };
 for(auto* name:exports){
  if(!GetProcAddress(module,name)){
   std::fprintf(stderr,"LDGF_LAYER_EXPORT_MISSING name=%s\n",name);
   FreeLibrary(module);return 4;
  }
 }
 auto query=reinterpret_cast<ldgf_asteria_v2::QueryConsumerExactFn>(
  GetProcAddress(module,"AsteriaQueryFrameInputConsumerExactV2"));
 static_assert(sizeof(ldgf_asteria_v2::ConsumerExact)==96);
 ldgf_asteria_v2::ConsumerExact invalid{};
 // Invoke the exact export with a correctly-sized but EMPTY ticket. The
 // Layer MUST reject before accessing GPU/WSI or accepting fake Acquire.
 if(query(&invalid)!=-1){
  std::fprintf(stderr,"LDGF_LAYER_BAD_ACQUIRE_ACCEPTED\n");
  FreeLibrary(module);return 5;
 }
 // Fail closed on a future wire schema not supported by this binary.
 invalid.version=77;
 if(query(&invalid)!=-1){
  std::fprintf(stderr,"LDGF_LAYER_BAD_VERSION_ACCEPTED\n");
  FreeLibrary(module);return 6;
 }
 auto arm=reinterpret_cast<ldgf_asteria_v2::ArmReadyWaitsFn>(
  GetProcAddress(module,"AsteriaArmFrameInputReadyV1"));
 if(!arm||sizeof(ldgf_asteria_v2::ReadyWaits)!=104){
  std::fprintf(stderr,"LDGF_LAYER_NATIVE_READY_ABI_MISSING\n");
  FreeLibrary(module);return 7;
 }
 ldgf_asteria_v2::ReadyWaits invalidReady{};
 if(arm(&invalidReady)!=-1){
  std::fprintf(stderr,"LDGF_LAYER_READY_FAKE_TICKET_ACCEPTED\n");
  FreeLibrary(module);return 8;
 }
 invalidReady.ticket.registration=1;
 invalidReady.ticket.device=1;
 invalidReady.ticket.swapchain=1;
 invalidReady.ticket.generation=1;
 invalidReady.ticket.frame=1;
 invalidReady.ticket.acquireId=1;
 invalidReady.ticket.imageIndex=0;
 invalidReady.ticket.width=128;
 invalidReady.ticket.height=96;
 invalidReady.graphicsReadySemaphore=1;
 invalidReady.interpolationReadySemaphore=1;
 if(arm(&invalidReady)!=-1){
  std::fprintf(stderr,"LDGF_LAYER_READY_SAME_BINARY_SEMAPHORE_ACCEPTED\n");
  FreeLibrary(module);return 9;
 }
 invalidReady.interpolationReadySemaphore=2;
 if(arm(&invalidReady)!=-2){
  std::fprintf(stderr,"LDGF_LAYER_READY_BYPASSED_DEFAULT_OFF_GATE\n");
  FreeLibrary(module);return 10;
 }
 SetEnvironmentVariableW(L"ASTERIA_FG_NATIVE_READY_WAITS",L"1");
 if(arm(&invalidReady)!=-2){
  std::fprintf(stderr,"LDGF_LAYER_READY_NO_NATIVE_SESSION_ACCEPTED\n");
  FreeLibrary(module);return 11;
 }
 SetEnvironmentVariableW(L"ASTERIA_FG_NATIVE_READY_WAITS",nullptr);
 FreeLibrary(module);
 std::printf("LDGF_C03_ASTERIA_X64_LOAD_PASS real_dll=1 exact_v2_export=1 incorrect_acquire_refused=1 native_ready_default_off=1 unknown_native_source_refused=1 vk_instance_created=0 ffx_submit=0 generated_present=0\n");
 return 0;
}
