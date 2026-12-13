// SPDX-License-Identifier: MIT
#pragma once
// Fail-closed *queue-submitted* private-source consumer contract.
// This differs from a signaled VkFence. Same Vulkan queue plus a
// transfer-write -> shader-read barrier can order the later GPU consumer,
// but does not authorize FFX/Layer Present or certify game scene/HUD.
#include "fsr_f7_early_fence_contract.h"
#include "fsr_c03_exact_ticket_contract.h"
#include <cstdint>
namespace ldgf_c03_gpu_ordered {
enum class Decision : std::uint8_t {
 Missing,PreviousUnfenced,SourceWindowClosed,WrongStageOrder,
 WrongSourceGeneration,WrongSerial,NotBothQueued,
 UnverifiedLayerPair,WrongNativeQueue,PrivateQueueOnly
};
struct Claim {
 std::uint32_t generation=0,epoch=0,stageUid=0,presentUid=0;
 std::uint64_t serial=0;
 bool presented=false,copyFenced=false,returnFenced=false;
 bool copySubmitted=false,returnMarkerSubmitted=false;
};
inline Decision assess(
 const Claim& previous,const Claim& current,
 const ldgf_c03_exact_ticket::Source& oldTicket,
 const ldgf_c03_exact_ticket::Source& newTicket,
 std::uint32_t beforeUid,bool sameQueue,bool privateImagesDistinct,
 bool privateSourceLayoutExpected)noexcept{
 if(!previous.generation||!current.generation||!previous.epoch||
    !current.epoch||!beforeUid||!previous.stageUid||
    !current.stageUid||!previous.presentUid||
    !previous.serial||!current.serial)return Decision::Missing;
 if(!previous.presented||!previous.copyFenced||!previous.returnFenced)
    return Decision::PreviousUnfenced;
 if(current.presented||current.presentUid)
    return Decision::SourceWindowClosed;
 if(previous.stageUid>=previous.presentUid||
    previous.presentUid>=beforeUid||
    previous.stageUid>=current.stageUid||
    current.stageUid>=beforeUid)
    return Decision::WrongStageOrder;
 if(previous.generation!=current.generation||
    previous.epoch!=current.epoch)
    return Decision::WrongSourceGeneration;
 if(current.serial<=previous.serial||
    current.serial-previous.serial!=1u)
    return Decision::WrongSerial;
 if(!current.copySubmitted||!current.returnMarkerSubmitted)
    return Decision::NotBothQueued;
 if(ldgf_c03_exact_ticket::assess(oldTicket,newTicket,beforeUid)!=
    ldgf_c03_exact_ticket::Decision::EvidenceOnly)
    return Decision::UnverifiedLayerPair;
 if(!sameQueue||!privateImagesDistinct||!privateSourceLayoutExpected)
    return Decision::WrongNativeQueue;
 return Decision::PrivateQueueOnly;
}
} // namespace ldgf_c03_gpu_ordered
