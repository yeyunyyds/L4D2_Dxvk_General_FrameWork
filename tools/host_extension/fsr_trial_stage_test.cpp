// SPDX-License-Identifier: MIT
#include "fsr_trial_stage.h"
#include "../ldgf_fsr_trial_resources.h"
#include <cassert>
#include <cstdint>
#include <cstring>
template <typename T> T opaque(uint64_t n){
 static_assert(sizeof(T)<=sizeof(n),"unexpected Vulkan handle size");
 T h{};std::memcpy(&h,&n,sizeof(h));return h;
}
int main(){
 using Snapshot=ldgf_fsr_snapshot::Snapshot;
 using Converter=ldgf_fsr_convert::Converter;
 Snapshot::Resources old{},now{},oldPresent{},nowPresent{};
 old.device=now.device=opaque<VkDevice>(100);
 old.physical=now.physical=opaque<VkPhysicalDevice>(101);
 old.queue=now.queue=opaque<VkQueue>(102);
 old.family=now.family=3;
 old.width=now.width=1280;old.height=now.height=720;
 old.colorFormat=now.colorFormat=VK_FORMAT_B8G8R8A8_UNORM;
 old.depthFormat=now.depthFormat=VK_FORMAT_D24_UNORM_S8_UINT;
 old.color=opaque<VkImage>(200);now.color=opaque<VkImage>(201);
 old.depth=opaque<VkImage>(202);now.depth=opaque<VkImage>(203);
 old.complete=now.complete=true;
 old.colorLayout=now.colorLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
 old.depthLayout=now.depthLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
 oldPresent=old;nowPresent=now;
 oldPresent.color=opaque<VkImage>(210);
 nowPresent.color=opaque<VkImage>(211);
 Converter::PrivateOutputs converted{};
 converted.device=now.device;converted.queue=now.queue;
 converted.width=now.width;converted.height=now.height;
 converted.previousDepth=opaque<VkImage>(300);
 converted.currentDepth=opaque<VkImage>(301);
 converted.motion=opaque<VkImage>(302);
 converted.output=opaque<VkImage>(303);
 converted.mask=opaque<VkImage>(304);
 converted.neutralBefore=opaque<VkImage>(305);
 converted.neutralAfter=opaque<VkImage>(306);
 converted.neutralNearProtectedOff=true;
 converted.neutralFormat=VK_FORMAT_R16G16B16A16_SFLOAT;
 converted.neutralLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
 converted.convertedDepthLayout=VK_IMAGE_LAYOUT_GENERAL;
 converted.motionLayout=VK_IMAGE_LAYOUT_GENERAL;
 converted.maskLayout=VK_IMAGE_LAYOUT_GENERAL;
 converted.fenceComplete=true;converted.historyUsed=true;
 float clip[16]{};
 clip[0]=clip[5]=clip[10]=clip[15]=1.f;
 auto s=ldgf_fsr_stage::examine(old,now,oldPresent,nowPresent,converted,81,1,clip,clip,22.25f);
 assert(s.sameDevice && s.known==0x1ffu && s.missing==0);
 assert(s.frame.images[0]==now.depth&&s.frame.images[1]==old.depth);
 assert(s.frame.images[2]==nowPresent.color&&s.frame.images[3]==oldPresent.color);
 assert(s.frame.images[6]==converted.output);
 assert(s.frame.images[4]==now.color&&s.frame.images[5]==converted.mask);
 assert(s.frame.images[7]==converted.neutralBefore&&
        s.frame.images[8]==converted.neutralAfter);
 assert(s.nearProtectionDisabled && !s.sdkReady());
 assert(ldgf_fsr_trial::validFrameShape(s.frame)); // ABI shape only; still not authorized
 assert(s.measuredCadence&&s.frame.frameTimeMs==22.25f);
 assert(s.sourceLayoutsVerified);
 nowPresent.colorLayout=VK_IMAGE_LAYOUT_GENERAL;
 auto invalidLayout=ldgf_fsr_stage::examine(old,now,oldPresent,nowPresent,converted,81,1,clip,clip,22.25f);
 assert(!invalidLayout.sourceLayoutsVerified&&invalidLayout.known==0);
 nowPresent.colorLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
 converted.maskLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
 invalidLayout=ldgf_fsr_stage::examine(old,now,oldPresent,nowPresent,converted,81,1,clip,clip,22.25f);
 assert(!invalidLayout.sourceLayoutsVerified&&invalidLayout.known==0);
 converted.maskLayout=VK_IMAGE_LAYOUT_GENERAL;
 auto noTime=ldgf_fsr_stage::examine(old,now,oldPresent,nowPresent,converted,81,1,clip,clip,0.f);
 assert(!noTime.measuredCadence && noTime.known==0);
 auto tooSlow=ldgf_fsr_stage::examine(old,now,oldPresent,nowPresent,converted,81,1,clip,clip,300.f);
 assert(!tooSlow.measuredCadence && tooSlow.known==0);
 assert(s.semanticUncertified==0x1b0u);
 assert((s.frame.flags&4u)==0);
 assert(!s.sdkReady());
 converted.output=now.color;
 s=ldgf_fsr_stage::examine(old,now,oldPresent,nowPresent,converted,81,1,clip,clip,22.25f);
 assert(!s.sameDevice&&s.known==0&&s.missing==0x1ffu);
 converted.output=opaque<VkImage>(303);
 converted.fenceComplete=false;
 s=ldgf_fsr_stage::examine(old,now,oldPresent,nowPresent,converted,81,1,clip,clip,22.25f);
 assert(!s.sameDevice&&s.known==0);
 converted.fenceComplete=true;
 converted.neutralAfter=converted.neutralBefore;
 s=ldgf_fsr_stage::examine(old,now,oldPresent,nowPresent,converted,81,1,clip,clip,22.25f);
 assert(!s.sameDevice&&s.known==0);
 converted.neutralAfter=opaque<VkImage>(306);
 converted.neutralNearProtectedOff=false;
 s=ldgf_fsr_stage::examine(old,now,oldPresent,nowPresent,converted,81,1,clip,clip,22.25f);
 assert(!s.sameDevice&&s.known==0);
 converted.neutralNearProtectedOff=true;
 converted.neutralLayout=VK_IMAGE_LAYOUT_GENERAL;
 s=ldgf_fsr_stage::examine(old,now,oldPresent,nowPresent,converted,81,1,clip,clip,22.25f);
 assert(!s.sameDevice&&s.known==0);
 converted.neutralLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
 converted.neutralFormat=VK_FORMAT_R8G8B8A8_UNORM;
 s=ldgf_fsr_stage::examine(old,now,oldPresent,nowPresent,converted,81,1,clip,clip,22.25f);
 assert(!s.sameDevice&&s.known==0);
 converted.neutralFormat=VK_FORMAT_R16G16B16A16_SFLOAT;
 converted.mask=nowPresent.color; // mask cannot alias final backbuffer
 s=ldgf_fsr_stage::examine(old,now,oldPresent,nowPresent,converted,81,1,clip,clip,22.25f);
 assert(!s.sameDevice&&s.known==0);
 converted.mask=opaque<VkImage>(304);
 nowPresent.color=now.color; // candidate Pre-UI cannot alias final
 s=ldgf_fsr_stage::examine(old,now,oldPresent,nowPresent,converted,81,1,clip,clip,22.25f);
 assert(!s.sameDevice&&s.known==0);
 nowPresent.color=opaque<VkImage>(211);
 now.device=opaque<VkDevice>(999);
 s=ldgf_fsr_stage::examine(old,now,oldPresent,nowPresent,converted,81,1,clip,clip,22.25f);
 assert(!s.sameDevice&&s.known==0);
 return 0;
}
