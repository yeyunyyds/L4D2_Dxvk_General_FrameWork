// SPDX-License-Identifier: MIT
// Real MSVC x64 compilation of the exact Host 7-binding GPU converter
// and embedded production SPIR-V. This never opens an L4D2 game process.
#include "../tools/host_extension/fsr_c03_blackwhite_gpu.h"
#include "host_c03_blackwhite_spirv.h"
#include <cassert>
int main(){
 using namespace ldgf_c03_blackwhite_gpu;
 static_assert(Slots==3, "Unexpected native alpha ring");
 static_assert(hostC03BlackwhiteSpirv[0]==0x07230203u, "No validated SPIR-V");
 static_assert(sizeof(hostC03BlackwhiteSpirv)>64u, "Incomplete GPU shader");
 Output out{};
 assert(!out.premultipliedUiRgba8);
 assert(out.nativeUiFormat==VK_FORMAT_R8G8B8A8_UNORM);
 assert(!out.nativeUiQuantizedFromFp16);
 assert(!out.alphaAuthorized);
 Converter pipeline{};
 assert(!pipeline.initialized()&&!pipeline.occupied());
 Source missing{};
 std::uint32_t index=0;
 assert(pipeline.submit(missing,0.f,0.f,nullptr,nullptr,nullptr,index)
          ==Result::Invalid && index==UINT32_MAX);
 return 0;
}
