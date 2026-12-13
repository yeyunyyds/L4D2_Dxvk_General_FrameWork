// SPDX-License-Identifier: MIT
// Windows x64 MOCK ONLY. This does not include the true Vulkan Layer,
// create a swapchain, invoke FFX or produce/present an interpolated frame.
// Its exact DLL name deliberately exercises TicketObserver's real Win32
// LoadLibrary/GetModuleHandleEx/GetProcAddress registration boundary.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../tools/host_extension/fsr_asteria_v2_provider.h"
#include "../tools/host_extension/fsr_c03_consumer_family_gate.h"
#include "../tools/host_extension/fsr_c03_exact_ticket_contract.h"
#include <atomic>
#include <cstdint>

namespace {
std::atomic<std::uint64_t> registration{0};
std::atomic<std::uint32_t> mode{0},queries{0},submits{0},unregisters{0};
constexpr std::uint64_t Id=715,Device=0x22,Swapchain=0x33,OtherSwapchain=0x44;
}
extern "C" __declspec(dllexport) void __stdcall
LDGFC03MockSetMode(std::uint32_t next) noexcept {
 mode.store(next,std::memory_order_release);
 queries.store(0,std::memory_order_release);
}
extern "C" __declspec(dllexport) std::uint32_t __stdcall
LDGFC03MockSubmitCount() noexcept {
 return submits.load(std::memory_order_acquire);
}
extern "C" __declspec(dllexport) std::uint32_t __stdcall
LDGFC03MockUnregisterCount() noexcept {
 return unregisters.load(std::memory_order_acquire);
}
extern "C" __declspec(dllexport) std::int32_t __stdcall
AsteriaRegisterFrameInputProviderV1(
 const ldgf_asteria_v2::Registration* config,
 std::uint64_t* identity) noexcept {
 if(!config||!identity||config->size!=sizeof(*config)||
    config->version!=ldgf_asteria_v2::Version||
    config->reserved||!config->maxLiveLeases)return -1;
 std::uint64_t empty=0;
 if(!registration.compare_exchange_strong(empty,Id,
    std::memory_order_acq_rel))return -3;
 *identity=Id;
 return 0;
}
extern "C" __declspec(dllexport) std::int32_t __stdcall
AsteriaUnregisterFrameInputProviderV1(std::uint64_t identity) noexcept {
 std::uint64_t expected=identity;
 if(identity!=Id||!registration.compare_exchange_strong(expected,0,
    std::memory_order_acq_rel))return -2;
 unregisters.fetch_add(1,std::memory_order_release);
 return 0;
}
extern "C" __declspec(dllexport) std::int32_t __stdcall
AsteriaQueryFrameInputTicketV1(
 std::uint64_t identity,std::uint64_t device,std::uint64_t swapchain,
 ldgf_asteria_v2::Ticket* out) noexcept {
 if(!out||identity!=Id||device!=Device||
    registration.load(std::memory_order_acquire)!=Id)return -2;
 const auto scenario=mode.load(std::memory_order_acquire);
 if((swapchain&&swapchain!=Swapchain&&
      (scenario!=6||swapchain!=OtherSwapchain))||
    (scenario==6&&!swapchain)||scenario==3)return -2; // Real Layer can have no unambiguous Acquire.
 ldgf_asteria_v2::Ticket t{};
 t.registration=Id;t.device=Device;
 t.swapchain=scenario==6&&swapchain==OtherSwapchain?OtherSwapchain:Swapchain;
 t.generation=4;t.frame=81;t.width=160;t.height=90;
 t.imageIndex=2;t.acquireId=9001;
 const auto ordinal=queries.fetch_add(1,std::memory_order_acq_rel);
 if(swapchain&&ordinal>=1){
  if(scenario==1)++t.acquireId; // swapped Acquire between discovery/requery
  if(scenario==2)++t.frame; // frame generation tick changed
  if(scenario==4)++t.imageIndex; // same frame, different image
  if(scenario==5)++t.swapchain; // host query was scoped to stale swapchain
 }
 *out=t;return 0;
}
extern "C" __declspec(dllexport) std::int32_t __stdcall
AsteriaQueryFrameInputConsumerV1(ldgf_asteria_v2::Consumer* out) noexcept {
 if(!out||out->size!=sizeof(*out)||
    out->version!=ldgf_asteria_v2::Version||out->device!=Device)
  return -1;
 // Deliberately require a producer->async consumer ownership handoff.
 out->graphicsFamily=3;out->asyncComputeFamily=4;
 out->flags=ldgf_c03_consumer_family::AsyncEnabled;out->reserved=0;
 return 0;
}
// Independent native ABI: never infer a selected swapchain's queues from
// the device-first V1 result. This mock deliberately has a second swapchain
// on the SAME VkDevice with DIFFERENT graphics and async queues.
extern "C" __declspec(dllexport) std::int32_t __stdcall
AsteriaQueryFrameInputConsumerExactV2(
 ldgf_asteria_v2::ConsumerExact* out) noexcept{
 if(!out||out->size!=sizeof(*out)||out->version!=2||
    registration.load(std::memory_order_acquire)!=Id)return -1;
 const auto& t=out->ticket;
 const auto scenario=mode.load(std::memory_order_acquire);
 const auto selected=(scenario==6&&t.swapchain==OtherSwapchain)?
   OtherSwapchain:Swapchain;
 ldgf_asteria_v2::Ticket actual{};
 actual.registration=Id;actual.device=Device;actual.swapchain=selected;
 actual.generation=4;actual.frame=81;actual.width=160;
 actual.height=90;actual.imageIndex=2;actual.acquireId=9001;
 if(!ldgf_c03_exact_ticket::equalIdentity(t,actual))
  return -3; // reject invalid/changed Acquire, not just wrong device
 if(scenario==7)return -2; // explicit in-flight image invalidation
 if(scenario==8){
  ++out->ticket.acquireId; // malicious/unreliable provider callback
 }
 const bool alternate=scenario==6&&selected==OtherSwapchain;
 out->graphicsFamily=alternate?7u:3u;
 out->asyncComputeFamily=alternate?8u:4u;
 out->flags=ldgf_c03_consumer_family::AsyncEnabled;
 out->reserved=0;
 return 0;
}
extern "C" __declspec(dllexport) std::int32_t __stdcall
AsteriaSubmitFrameInputsV2(const ldgf_asteria_v2::Submission*) noexcept {
 submits.fetch_add(1,std::memory_order_release);
 return -2; // This mock NEVER accepts source input.
}
