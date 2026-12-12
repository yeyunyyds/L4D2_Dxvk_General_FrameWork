// SPDX-License-Identifier: MIT
#pragma once
// F7 consecutive PRIVATE GPU source-image ownership only.
// A validated pair is NOT proof of native world/HUD stage, dynamic
// motion, game-correct color, FFX dispatch or display eligibility.
#include <cstdint>
namespace ldgf_f7_gpu_pair {
struct Source {
 std::uint32_t generation=0,epoch=0,width=0,height=0;
 std::uint32_t colorFormat=0,depthFormat=0;
 std::uint32_t stageUid=0,presentUid=0;
 std::uint64_t serial=0,device=0,queue=0,colorImage=0,depthImage=0;
 bool privateImageLayoutsReady=false;
 bool copyFenceCompleted=false,dxvkReturnCompleted=false;
 bool originalPresentAccepted=false;
};
enum class Decision:std::uint8_t {
 Accepted,Missing,Unfenced,InvalidIdentity,WrongGeneration,
 WrongDevice,WrongFormat,WrongExtent,Aliased,SourceGap
};
inline Decision assess(const Source& previous,const Source& current)noexcept {
 if(!previous.generation||!current.generation||
    !previous.epoch||!current.epoch||
    !previous.serial||!current.serial||
    !previous.width||!previous.height||!current.width||!current.height||
    !previous.colorImage||!previous.depthImage||
    !current.colorImage||!current.depthImage||
    !previous.device||!current.device||
    !previous.queue||!current.queue)return Decision::Missing;
 if(!previous.privateImageLayoutsReady||!current.privateImageLayoutsReady||
    !previous.copyFenceCompleted||!current.copyFenceCompleted||
    !previous.dxvkReturnCompleted||!current.dxvkReturnCompleted||
    !previous.originalPresentAccepted||!current.originalPresentAccepted)
    return Decision::Unfenced;
 if(!previous.stageUid||!current.stageUid||
    !previous.presentUid||!current.presentUid||
    previous.stageUid>=previous.presentUid||
    current.stageUid>=current.presentUid||
    current.presentUid<=previous.presentUid||
    current.stageUid<=previous.stageUid||
    current.serial<=previous.serial)return Decision::InvalidIdentity;
 if(previous.generation!=current.generation||
    previous.epoch!=current.epoch)return Decision::WrongGeneration;
 if(previous.device!=current.device||previous.queue!=current.queue)
    return Decision::WrongDevice;
 if(previous.width!=current.width||previous.height!=current.height)
    return Decision::WrongExtent;
 if(previous.colorFormat!=current.colorFormat||
    previous.depthFormat!=current.depthFormat)
    return Decision::WrongFormat;
 if(previous.colorImage==previous.depthImage||
    current.colorImage==current.depthImage||
    previous.colorImage==current.colorImage||
    previous.depthImage==current.depthImage||
    previous.colorImage==current.depthImage||
    previous.depthImage==current.colorImage)
    return Decision::Aliased;
 if(current.serial!=previous.serial+1u)return Decision::SourceGap;
 return Decision::Accepted;
}
} // namespace ldgf_f7_gpu_pair
