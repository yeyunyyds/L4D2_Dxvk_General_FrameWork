// SPDX-License-Identifier: MIT
#pragma once
// C03 early-window OBSERVATION contract. EvidenceOnly never authorizes
// FFX Submit: scene/UI provenance, exact Layer Acquire, producer queue
// ownership and native window overlap remain separate mandatory gates.
#include <cstdint>
namespace ldgf_f7_early_fence {
struct Source {
 std::uint32_t generation=0,epoch=0,stageUid=0,presentUid=0;
 std::uint32_t width=0,height=0;
 std::uint64_t serial=0;
 bool copyFenced=false,returnFenced=false,presentConfirmed=false;
};
enum class Decision:std::uint8_t {
 Missing,WrongGeneration,WrongIdentity,WrongExtent,NotAdjacent,
 Unfenced,EvidenceOnly
};
inline Decision assess(const Source& previous,const Source& current,
                       std::uint32_t actualBeforePresentUid) noexcept {
 if(!previous.generation||!current.generation||
    !previous.epoch||!current.epoch||!previous.serial||!current.serial||
    !previous.stageUid||!previous.presentUid||!current.stageUid||
    !actualBeforePresentUid||!previous.width||!previous.height||
    !current.width||!current.height)return Decision::Missing;
 if(previous.generation!=current.generation||
    previous.epoch!=current.epoch)return Decision::WrongGeneration;
 // Current Present must NOT already have returned. Neither a later
 // Acquire nor a post-Present clone can be relabelled as early evidence.
 if(!previous.presentConfirmed||current.presentConfirmed||
    current.presentUid!=0||previous.stageUid>=previous.presentUid||
    current.stageUid>=actualBeforePresentUid||
    previous.presentUid>=actualBeforePresentUid||
    previous.stageUid>=current.stageUid||
    previous.serial>=current.serial)return Decision::WrongIdentity;
 if(previous.width!=current.width||previous.height!=current.height)
    return Decision::WrongExtent;
 if(current.serial-previous.serial!=1u)return Decision::NotAdjacent;
 if(!previous.copyFenced||!previous.returnFenced||
    !current.copyFenced||!current.returnFenced)
    return Decision::Unfenced;
 return Decision::EvidenceOnly;
}
} // namespace ldgf_f7_early_fence
