// SPDX-License-Identifier: MIT
// ABI compile/load-only smoke for exact native two-phase Host transaction.
// No installed game, actual Layer, SDK dispatch or generated Present.
#include "../tools/host_extension/fsr_c03_native_ready_transaction.h"
#include <type_traits>
#if !defined(_WIN64)
#error C03 native Asteria transaction is x64-only
#endif
static_assert(sizeof(ldgf_asteria_v2::Ticket)==72);
static_assert(sizeof(ldgf_asteria_v2::ReadyWaits)==104);
static_assert(sizeof(ldgf_asteria_v2::ConsumerExact)==96);
static_assert(std::is_same_v<ldgf_asteria_v2::ArmReadyWaitsFn,
  std::int32_t (__stdcall*)(const ldgf_asteria_v2::ReadyWaits*)>);
static_assert(std::is_same_v<ldgf_asteria_v2::QueryConsumerExactFn,
  std::int32_t (__stdcall*)(ldgf_asteria_v2::ConsumerExact*)>);
int main(){
 ldgf_c03_layer_ready_window::Input empty{};
 if(ldgf_c03_layer_ready_window::assessBeforeSubmit(empty)!=
      ldgf_c03_layer_ready_window::Decision::Missing)return 1;
 ldgf_asteria_v2::Provider disconnected(ldgf_asteria_v2::Functions{});
 ldgf_f7_stream_convert::Converter converter;
 ldgf_f7_stream_convert::Source source{};
 ldgf_asteria_v2::ConsumerExact exact{};
 ldgf_asteria_v2::Submission input{};
 ldgf_asteria_v2::CallbackLease callback{};
 if(ldgf_c03_native_ready::submitQueued(converter,0,source,empty,exact,
     nullptr,disconnected,input,callback,nullptr)!=
     ldgf_c03_native_ready::Result::RefusedPreflight)return 2;
 // Actual pinned FFX config disables async interpolation despite a spare
 // compute queue being physically present. Exact V2 must recognize a
 // second independent binary READY WAIT on the SAME graphics queue.
 ldgf_c03_layer_ready_window::Input w{};
 w.captured.registration=0x11;w.captured.device=0x22;
 w.captured.swapchain=0x33;w.captured.generation=4;
 w.captured.frame=7;w.captured.acquireId=99;
 w.captured.width=160;w.captured.height=90;
 w.sharing.decision=ldgf_c03_queue_sharing::Decision::Accepted;
 w.sharing.device=0x22;
 w.sharing.producerFamily=3;w.sharing.families[0]=3;
 w.sharing.count=1;
 exact.ticket=w.captured;
 exact.graphicsFamily=3;exact.asyncComputeFamily=3;
 exact.flags=0;
 if(!ldgf_c03_native_ready::exactConsumer(exact,w))return 3;
 // Availability of another family MUST NOT be confused with actual
 // FFX interpolation queue execution when async has been turned OFF.
 exact.asyncComputeFamily=4;
 if(ldgf_c03_native_ready::exactConsumer(exact,w))return 4;
 exact.asyncComputeFamily=3;exact.reserved=1;
 if(ldgf_c03_native_ready::exactConsumer(exact,w))return 5;
 exact.reserved=0;exact.flags=ldgf_c03_consumer_family::AsyncEnabled;
 exact.asyncComputeFamily=4;
 // A genuinely async consumer is valid only when the private clone's
 // exact native VkImage sharing plan includes that consumer family.
 if(ldgf_c03_native_ready::exactConsumer(exact,w))return 6;
 w.sharing.families[1]=4;w.sharing.count=2;
 if(!ldgf_c03_native_ready::exactConsumer(exact,w))return 7;
 exact.flags=0;
 if(ldgf_c03_native_ready::exactConsumer(exact,w))return 8;
 // Prove same-family queue plans can be derived without pretending
 // the async queue was active or requiring ownership transfers.
 ldgf_c03_consumer_family::Observation observed{};
 observed.queried=true;
 observed.size=ldgf_c03_consumer_family::ConsumerAbiBytes;
 observed.version=ldgf_c03_consumer_family::ConsumerVersion;
 observed.device=0x22;observed.graphics=3;observed.asyncCompute=3;
 observed.flags=0;
 const auto plan=ldgf_c03_queue_sharing::derive(observed,0x22,3,8);
 if(!plan.valid()||plan.count!=1||!plan.includes(3))return 9;
 return 0;
}
