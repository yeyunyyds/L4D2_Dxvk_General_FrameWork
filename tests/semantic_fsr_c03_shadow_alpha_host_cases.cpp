// SPDX-License-Identifier: MIT
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_c03_shadow_alpha_host.h"
#include <cassert>
#include <type_traits>
#include <cstdint>
template<class H>H handle(std::uintptr_t v){
 if constexpr(std::is_pointer_v<H>)return reinterpret_cast<H>(v);
 else return static_cast<H>(v);
}
int main(){
 using namespace ldgf_c03_shadow_alpha_host;
 Shadow s{};s.generation=2;s.epoch=7;s.serial=65540;
 s.width=128;s.height=96;s.format=D3DFMT_A8R8G8B8;
 s.stageUid=101;s.candidateUid=103;s.presentUid=108;
 s.originalDraws=s.blackDraws=s.whiteDraws=4;
 s.originalHash=s.blackHash=s.whiteHash=0x145a74ffull;
 s.d3d9ShadowDrawsActuallyIssued=s.originalPresentSucceeded=true;
 Scene t{};t.generation=s.generation;t.epoch=s.epoch;
 t.serial=s.serial;t.width=s.width;t.height=s.height;
 t.format=s.format;t.stageUid=s.stageUid;
 t.candidateUid=s.candidateUid;t.presentUid=s.presentUid;
 t.beforePresentUid=s.presentUid;t.slot=0;
 t.d3d9CopyIssued=t.finalDisplayColorCopied=
   t.originalPresentSucceeded=t.gpuCopiesComplete=true;
 Images shadow{},scene{};
 shadow.device=scene.device=handle<VkDevice>(0x1000);
 shadow.physical=scene.physical=handle<VkPhysicalDevice>(0x2000);
 shadow.queue=scene.queue=handle<VkQueue>(0x3000);
 shadow.family=scene.family=5;
 shadow.format=scene.format=VK_FORMAT_B8G8R8A8_UNORM;
 shadow.width=scene.width=128;shadow.height=scene.height=96;
 shadow.preAlpha=handle<VkImage>(0x10000);
 shadow.finalDisplay=handle<VkImage>(0x11000);
 scene.preAlpha=handle<VkImage>(0x20000);
 scene.finalDisplay=handle<VkImage>(0x21000);
 shadow.preLayout=scene.preLayout=
   shadow.finalLayout=scene.finalLayout=
     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
 shadow.fullyFenced=scene.fullyFenced=true;
 auto gpu=source(s,t,shadow,scene);
 assert(gpu.privateResearchValid()&&!gpu.valid());
 assert(gpu.black==shadow.preAlpha&&gpu.white==shadow.finalDisplay);
 assert(gpu.generated==scene.preAlpha);
 assert(gpu.observedFinal==scene.finalDisplay);
 assert(gpu.observedFinalLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
 assert(gpu.observedFinalFenced);
 assert(gpu.researchOnlyUnproven&&gpu.thirdIsOriginalPreHud&&
        gpu.nativeShadowDrawsIssued);
 assert(gpu.witness.feedbackRead&&gpu.witness.shaderChangesByTarget&&
        !gpu.witness.originalSourcePreserved);
 assert(gpu.witness.privateWhiteFenced);
 auto broken=t;broken.gpuCopiesComplete=false;
 assert(!source(s,broken,shadow,scene).privateResearchValid());
 broken=t;broken.serial++;
 assert(!source(s,broken,shadow,scene).privateResearchValid());
 broken=t;broken.candidateUid++;
 assert(!source(s,broken,shadow,scene).privateResearchValid());
 auto wrong=scene;wrong.device=handle<VkDevice>(0x9000);
 assert(!source(s,t,shadow,wrong).privateResearchValid());
 wrong=scene;wrong.preAlpha=shadow.finalDisplay;
 assert(!source(s,t,shadow,wrong).privateResearchValid());
 wrong=scene;wrong.finalDisplay=shadow.preAlpha;
 assert(!source(s,t,shadow,wrong).privateResearchValid());
 wrong=scene;wrong.finalDisplay=shadow.finalDisplay;
 assert(!source(s,t,shadow,wrong).privateResearchValid());
 wrong=scene;wrong.finalDisplay=scene.preAlpha;
 assert(!source(s,t,shadow,wrong).privateResearchValid());
 wrong=scene;wrong.fullyFenced=false;
 assert(!source(s,t,shadow,wrong).privateResearchValid());
 s.feedbackFreeCertified=true;
 assert(!source(s,t,shadow,scene).privateResearchValid());
 return 0;
}
