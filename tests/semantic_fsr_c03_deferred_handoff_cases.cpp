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
 // Avoid overflow / wraparound tricking the scheduler into retention.
 assert(!retainShadow(gen,gen,epoch,epoch,UINT64_MAX-1,1,true));
 return 0;
}
