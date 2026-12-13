// SPDX-License-Identifier: MIT
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_c03_blackwhite_gpu.h"
#include <cassert>
int main(){
 using namespace ldgf_c03_blackwhite_gpu;
 static_assert(Slots==3);
 Source src{};
 assert(!src.valid());
 Output output{};
 assert(output.privateAlphaCandidateOnly);
 assert(!output.gameDrawsVerified);
 assert(!output.nativeLayerSubmitted);
 assert(!output.generatedPresent);
 Converter converter;
 assert(!converter.initialized());
 assert(!converter.occupied());
 assert(!converter.poisoned());
 assert(converter.reused()==0);
 std::uint32_t slot=0;
 assert(converter.submit(src,3.f/255.f,1.f/255.f,
          nullptr,nullptr,nullptr,slot)==Result::Invalid);
 assert(slot==UINT32_MAX);
 return 0;
}
