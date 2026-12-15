// SPDX-License-Identifier: MIT
#pragma once
// Only original Host x64 source-identical real shadow/pre-HUD GPU copies
// may join. This is SOURCE OWNERSHIP admission, not independent HUD/FG proof.
#include <cstdint>
namespace ldgf_c03_shadow_join {
struct Frame{
 std::uint32_t generation=0,epoch=0,width=0,height=0,format=0;
 std::uint32_t stageUid=0,candidateUid=0,presentUid=0;
 std::uint64_t serial=0;
 bool originalPresentOk=false,realD3D9Copy=false;
};
struct Native{
 std::uint64_t device=0,physical=0,queue=0;
 // Native Vulkan format is NOT numerically identical to D3DFORMAT.
 std::uint32_t family=UINT32_MAX,width=0,height=0,format=0;
 std::uint64_t firstImage=0,secondImage=0;
 bool bothGpuFencesComplete=false,privateOwnersPinned=false;
};
enum class Decision:std::uint8_t {
 MissingSource,WrongSerial,WrongUidWindow,ExtentOrFormatMismatch,
 NativeDeviceMismatch,UnfencedSources,AliasedImages,
 PrivateUnverifiedThreeImagesOnly
};
constexpr Decision assess(const Frame& blackWhite,
                           const Frame& originalScene,
                           const Native& shadows,
                           const Native& scene)noexcept{
 if(!blackWhite.generation||!blackWhite.epoch||!blackWhite.serial||
    !blackWhite.stageUid||!originalScene.serial||
    !blackWhite.realD3D9Copy||!originalScene.realD3D9Copy||
    !blackWhite.originalPresentOk||!originalScene.originalPresentOk)
  return Decision::MissingSource;
 if(blackWhite.generation!=originalScene.generation||
    blackWhite.epoch!=originalScene.epoch||
    blackWhite.serial!=originalScene.serial)return Decision::WrongSerial;
 if(!(blackWhite.stageUid<blackWhite.candidateUid&&
      blackWhite.candidateUid<blackWhite.presentUid)||
    !(originalScene.stageUid<originalScene.candidateUid&&
      originalScene.candidateUid<originalScene.presentUid))
  return Decision::WrongUidWindow;
 if(blackWhite.stageUid!=originalScene.stageUid||
    blackWhite.candidateUid!=originalScene.candidateUid||
    blackWhite.presentUid!=originalScene.presentUid||
    !blackWhite.presentUid)return Decision::WrongUidWindow;
 if(!blackWhite.width||!blackWhite.height||!blackWhite.format||
    blackWhite.width!=originalScene.width||
    blackWhite.height!=originalScene.height||
    blackWhite.format!=originalScene.format||
    blackWhite.width!=shadows.width||
    blackWhite.width!=scene.width||
    blackWhite.height!=shadows.height||
    blackWhite.height!=scene.height||
    !shadows.format||shadows.format!=scene.format)return Decision::ExtentOrFormatMismatch;
 if(!shadows.device||!shadows.physical||!shadows.queue||
    shadows.family==UINT32_MAX||
    shadows.device!=scene.device||
    shadows.physical!=scene.physical||
    shadows.queue!=scene.queue||
    shadows.family!=scene.family)return Decision::NativeDeviceMismatch;
 if(!shadows.bothGpuFencesComplete||
    !scene.bothGpuFencesComplete||
    !shadows.privateOwnersPinned||!scene.privateOwnersPinned)
  return Decision::UnfencedSources;
 if(!shadows.firstImage||!shadows.secondImage||
    !scene.firstImage||!scene.secondImage||
    shadows.firstImage==shadows.secondImage||
    shadows.firstImage==scene.firstImage||
    shadows.secondImage==scene.firstImage||
    scene.firstImage==scene.secondImage||
    shadows.firstImage==scene.secondImage||
    shadows.secondImage==scene.secondImage)return Decision::AliasedImages;
 return Decision::PrivateUnverifiedThreeImagesOnly;
}
} // namespace ldgf_c03_shadow_join
