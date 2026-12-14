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
 return 0;
}
