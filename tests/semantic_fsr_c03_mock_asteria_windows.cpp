// SPDX-License-Identifier: MIT
// EXACT Windows x64 native DLL ABI handshake. The loaded library is a
// deliberately fabricated test stub, never a real Vulkan swapchain/Layer.
#if defined(NDEBUG)
#undef NDEBUG
#endif
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../tools/host_extension/fsr_c01_ticket_observer.h"
#include <cassert>
#include <cstdint>
#include <cstring>

namespace {
using SetModeFn=void(__stdcall*)(std::uint32_t);
using CounterFn=std::uint32_t(__stdcall*)();
constexpr std::uint64_t Device=0x22;
}
int main(){
 using ldgf_asteria_v2::Ticket;
 using ldgf_c03_consumer_family::Observation;
 using ldgf_c03_consumer_family::Decision;
 using ldgf_c03_consumer_family::assess;
 // A missing Layer cannot be replaced with a fabricated ticket. The
 // observer is allowed to discover the real module later.
 ldgf_c01::TicketObserver observer{};
 Ticket missed{};
 assert(!observer.queryExact(Device,missed));
 assert(!observer.registration&&std::strcmp(observer.reason,"layer_absent")==0);
 HMODULE fake=LoadLibraryW(L"AsteriaFrameGenerationLayer64.dll");
 assert(fake!=nullptr);
 const auto setMode=reinterpret_cast<SetModeFn>(
    GetProcAddress(fake,"LDGFC03MockSetMode"));
 const auto submits=reinterpret_cast<CounterFn>(
    GetProcAddress(fake,"LDGFC03MockSubmitCount"));
 const auto unregisters=reinterpret_cast<CounterFn>(
    GetProcAddress(fake,"LDGFC03MockUnregisterCount"));
 assert(setMode&&submits&&unregisters);
 setMode(0);
 Ticket acquired{};
 assert(observer.queryExact(Device,acquired));
 assert(observer.registration==715&&acquired.registration==715);
 assert(acquired.device==Device&&acquired.swapchain==0x33);
 assert(acquired.generation==4&&acquired.frame==81);
 assert(acquired.width==160&&acquired.height==90);
 assert(acquired.imageIndex==2&&acquired.acquireId==9001);
 assert(std::strcmp(observer.reason,"observed_exact")==0);
 // Device-scoped legacy consumer API intentionally reports distinct
 // graphics/async families. This is read-only evidence, not a license
 // to make a cross-queue VkImage visible to a Presenter.
 Observation consumer{};
 assert(observer.queryConsumer(Device,consumer));
 assert(consumer.queried&&consumer.device==Device);
 assert(consumer.graphics==3&&consumer.asyncCompute==4);
 assert(assess(consumer,Device,3)==
      Decision::ExplicitOwnershipTransferRequired);
 assert(assess(consumer,Device,4)==
      Decision::ExplicitOwnershipTransferRequired);
 Observation wrong{};
 assert(!observer.queryConsumer(Device+1,wrong));
 assert(!wrong.queried);
 // NEW V2 is actually resolved from a different Win64 export. Unlike V1,
 // it is bound to the whole verified native Acquire and exact swapchain.
 Observation exactConsumer{};
 assert(observer.queryConsumerExact(acquired,exactConsumer));
 assert(exactConsumer.queried&&exactConsumer.graphics==3&&
        exactConsumer.asyncCompute==4);
 auto invalid=acquired;
 ++invalid.acquireId;
 assert(!observer.queryConsumerExact(invalid,wrong)&&!wrong.queried);
 invalid=acquired;++invalid.imageIndex;
 assert(!observer.queryConsumerExact(invalid,wrong));
 invalid=acquired;++invalid.frame;
 assert(!observer.queryConsumerExact(invalid,wrong));
 invalid=acquired;++invalid.swapchain;
 assert(!observer.queryConsumerExact(invalid,wrong));
 invalid=acquired;++invalid.device;
 assert(!observer.queryConsumerExact(invalid,wrong));
 invalid=acquired;invalid.reserved=1;
 assert(!observer.queryConsumerExact(invalid,wrong));
 // With two swapchains on the SAME VkDevice, the device-only V1 API
 // reports primary family 3/4. Exact V2 MUST return 7/8 for the second
 // swapchain. Ambiguous device-wide ticket discovery correctly fails.
 setMode(6);
 Ticket alternate{};
 assert(!observer.queryExact(Device,alternate));
 assert(observer.query(Device,0x44,alternate));
 assert(alternate.swapchain==0x44);
 assert(observer.queryConsumerExact(alternate,exactConsumer));
 assert(exactConsumer.graphics==7&&exactConsumer.asyncCompute==8);
 assert(observer.queryConsumer(Device,consumer));
 assert(consumer.graphics==3&&consumer.asyncCompute==4);
 // Provider/Layer can lose a previously valid Acquire without a crash.
 setMode(7);
 assert(!observer.queryConsumerExact(acquired,wrong));
 setMode(8);
 assert(!observer.queryConsumerExact(acquired,wrong));
 assert(std::strcmp(observer.reason,"consumer_exact_ticket_changed")==0);
 setMode(0);
 assert(observer.queryConsumerExact(acquired,exactConsumer));
 // The pinned layer has exactly one active provider registration.
 ldgf_c01::TicketObserver competing{};
 Ticket other{};
 assert(!competing.queryExact(Device,other));
 assert(!competing.registration);
 assert(std::strcmp(competing.reason,"registration_refused")==0);
 // Check the ACTUAL two GetProcAddress calls and reject acquisition
 // changes between discovery (swapchain=0) and exact requery.
 for(auto scenario:{1u,2u,4u,5u,3u}){
  setMode(scenario);
  Ticket rejected{};
  assert(!observer.queryExact(Device,rejected));
  assert(rejected.registration==0&&rejected.acquireId==0);
 }
 // A failed in-place query must not poison a still-registered observer
 // or make it silently retain an older Acquired ticket.
 setMode(0);
 Ticket again{};
 assert(observer.queryExact(Device,again));
 assert(again.acquireId==9001&&again.frame==81);
 assert(submits()==0);
 // The pinned real Asteria implementation only permits ONE provider
 // registration. The same DLL mock enforces that singleton: a separate
 // V2 Provider::registerProvider must fail as BUSY.
 auto functions=observer.nativeFunctions();
 assert(functions.complete());
 ldgf_asteria_v2::Provider shared(functions);
 assert(!shared.registerProvider(Device,acquired.swapchain));
 assert(!shared.registration());
 auto staleForHandoff=again;
 ++staleForHandoff.acquireId;
 assert(!observer.attachNativeProvider(shared,staleForHandoff));
 assert(!shared.registration()&&!observer.nativeProviderOwnsRegistration);
 assert(observer.attachNativeProvider(shared,again));
 assert(shared.registration()==observer.registration);
 assert(observer.nativeProviderOwnsRegistration);
 assert(!observer.attachNativeProvider(shared,again));
 Ticket sameNative{};
 assert(shared.query(again.generation,again.frame,
                     again.width,again.height,sameNative));
 assert(ldgf_c03_exact_ticket::equalIdentity(again,sameNative));
 // Even though the V2 submit export EXISTS in the linked mock, an
 // uncertified world/HUD/motion proof must not cross the native ABI.
 ldgf_asteria_v2::CallbackLease noProofOwner{};
 ldgf_asteria_v2::Submission noProof{};
 noProof.ticket=again;
 assert(!shared.submit(noProof,noProofOwner,ldgf_asteria_v2::SourceProof{}));
 assert(submits()==0);
 // Existing Observer.close() is no longer allowed to unregister the
 // native singleton behind V2 callback/GPU owners.
 observer.close();
 assert(observer.registration==715&&unregisters()==0);
 assert(std::strcmp(observer.reason,
    "native_provider_is_sole_unregister_owner")==0);
 ldgf_asteria_v2::Provider stranger(functions);
 assert(!observer.closeWithNativeProvider(stranger));
 assert(observer.closeWithNativeProvider(shared));
 assert(observer.registration==0&&!observer.nativeProviderOwnsRegistration);
 assert(shared.registration()==0&&unregisters()==1);
 // A previous refused observer never retries an ambiguous registration.
 assert(!competing.queryExact(Device,other));
 ldgf_c01::TicketObserver fresh{};
 setMode(0);
 assert(fresh.queryExact(Device,again));
 fresh.close();
 assert(unregisters()==2&&submits()==0);
 FreeLibrary(fake);
 return 0;
}
