// SPDX-License-Identifier: MIT
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_c03_deferred_handoff.h"
#include <cassert>
#include <cstdint>
int main(){
 using ldgf_c03_deferred::retainShadow;
 constexpr std::uint32_t gen=7, epoch=19;
 constexpr std::uint64_t serial=65540;
 // Same serial and the next validated Present must preserve black/white.
 assert(retainShadow(gen,gen,epoch,epoch,serial,serial,true));
 assert(retainShadow(gen,gen,epoch,epoch,serial,serial+1,true));
 // Two newer source frames exhaust the three-slot retention budget.
 assert(!retainShadow(gen,gen,epoch,epoch,serial,serial+2,true));
 // A rejected, failed, evicted or unrelated pre-HUD scene cannot pin.
 assert(!retainShadow(gen,gen,epoch,epoch,serial,serial,false));
 assert(!retainShadow(gen,gen,epoch,epoch,serial,serial+1,false));
 // Reset and source-epoch rollover cannot inherit old owners.
 assert(!retainShadow(gen,gen+1,epoch,epoch,serial,serial,true));
 assert(!retainShadow(gen,gen,epoch,epoch+1,serial,serial,true));
 assert(!retainShadow(gen,gen,epoch,epoch,serial,serial-1,true));
 assert(!retainShadow(gen,gen,epoch,epoch,0,serial,true));
 assert(!retainShadow(0,gen,epoch,epoch,serial,serial,true));
 // The same Layer Acquire must cover BOTH native sources, not
 // merely two unrelated tickets valid on their own.
 ldgf_c03_deferred::WindowIdentity f7{},color{};
 f7.hostGeneration=color.hostGeneration=7;
 f7.epoch=color.epoch=19;
 f7.serial=color.serial=65540;
 f7.beforeUid=color.beforeUid=108;
 f7.nativeFrame=color.nativeFrame=312;
 f7.nativeAcquire=color.nativeAcquire=999;
 f7.swapchain=color.swapchain=0x1234;
 f7.exact=color.exact=true;
 assert(ldgf_c03_deferred::sameWindow(f7,color));
 color.nativeAcquire++;
 assert(!ldgf_c03_deferred::sameWindow(f7,color));
 color=f7;color.serial++;
 assert(!ldgf_c03_deferred::sameWindow(f7,color));
 color=f7;color.beforeUid++;
 assert(!ldgf_c03_deferred::sameWindow(f7,color));
 color=f7;color.epoch++;
 assert(!ldgf_c03_deferred::sameWindow(f7,color));
 color=f7;color.swapchain++;
 assert(!ldgf_c03_deferred::sameWindow(f7,color));
 color=f7;color.exact=false;
 assert(!ldgf_c03_deferred::sameWindow(f7,color));
 color=f7;color.nativeFrame=0;
 assert(!ldgf_c03_deferred::sameWindow(f7,color));
 // Source duplication must be scoped by BOTH producer epoch and
 // Host generation. Old-epoch completions cannot escape after rollover.
 ldgf_c03_deferred::SourceWatermark watermark{};
 assert(watermark.claim(7,19,65540,7,19));
 assert(!watermark.claim(7,19,65540,7,19));
 assert(!watermark.claim(7,19,65539,7,19));
 assert(watermark.claim(7,19,65541,7,19));
 assert(!watermark.canClaim(7,19,65542,7,20)); // old epoch
 assert(!watermark.claim(7,20,1,7,19)); // future/unobserved epoch
 assert(watermark.claim(7,20,1,7,20)); // new epoch restarts serial
 assert(!watermark.claim(7,19,65542,7,20));
 assert(!watermark.claim(7,20,1,7,20));
 assert(!watermark.claim(7,20,2,8,20));
 assert(watermark.claim(8,20,1,8,20)); // Host device generation changed
 watermark.reset();
 assert(watermark.claim(8,20,1,8,20));
 // A bounded three-slot ring may still own previous-epoch color GPU
 // sources when the next producer epoch begins with serial=1.
 using ldgf_c03_deferred::preferReusable;
 assert(preferReusable(7,20,7,19,65541,7,20,1));
 assert(!preferReusable(7,20,7,20,1,7,19,65541));
 assert(preferReusable(7,20,7,20,1,7,20,2));
 assert(!preferReusable(7,20,7,20,4,7,20,2));
 assert(preferReusable(7,20,6,20,300,7,20,1)); // previous Host generation
 assert(preferReusable(7,20,7,18,10,7,19,1)); // both old epochs
 assert(!preferReusable(7,20,7,19,1,7,18,10));
 // A new epoch resets the serial watermark while ordinary replay is
 // denied. Captures commit only after actual private copy enqueue.
 ldgf_c03_deferred::SourceWatermark source{};
 assert(source.canClaim(7,19,65540,7,19));
 assert(source.claim(7,19,65540,7,19));
 assert(!source.canClaim(7,19,65539,7,19));
 assert(source.canClaim(7,20,1,7,20));
 assert(source.claim(7,20,1,7,20));
 assert(!source.canClaim(7,20,1,7,20));
 assert(source.claim(7,20,2,7,20));
 assert(source.claim(8,1,1,8,1));
 // GPU conversion must not recycle old epoch resources while a
 // previous VkFence, source image, or output lease can still be active.
 using ldgf_c03_deferred::ConverterEpoch;
 using ldgf_c03_deferred::admitConverterEpoch;
 assert(admitConverterEpoch(0,0,0,7,19,65540,0)==
         ConverterEpoch::Eligible);
 assert(admitConverterEpoch(7,19,65540,7,19,65541,2)==
         ConverterEpoch::Eligible); // same epoch may use a free slot
 assert(admitConverterEpoch(7,19,65540,7,19,65540,0)==
         ConverterEpoch::Replay);
 assert(admitConverterEpoch(7,19,65540,7,19,65539,0)==
         ConverterEpoch::Replay);
 assert(admitConverterEpoch(7,19,65540,7,20,1,2)==
         ConverterEpoch::WaitForDrain);
 assert(admitConverterEpoch(7,19,65540,7,20,1,1)==
         ConverterEpoch::WaitForDrain);
 assert(admitConverterEpoch(7,19,65540,7,20,1,0)==
         ConverterEpoch::Eligible);
 assert(admitConverterEpoch(7,20,1,7,20,1,0)==
         ConverterEpoch::Replay);
 assert(admitConverterEpoch(7,20,1,8,1,1,0)==
         ConverterEpoch::InvalidSource); // Host Reset requires new owner
 assert(admitConverterEpoch(7,20,1,7,0,1,0)==
         ConverterEpoch::InvalidSource);
 assert(admitConverterEpoch(7,20,1,7,21,0,0)==
         ConverterEpoch::InvalidSource);
 // Avoid overflow / wraparound tricking the scheduler into retention.
 assert(!retainShadow(gen,gen,epoch,epoch,UINT64_MAX-1,1,true));
 return 0;
}
