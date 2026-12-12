// SPDX-License-Identifier: MIT
#pragma once
// Admission for an OFFSCREEN private GPU conversion while the current
// source is still inside its original BeforePresent Host callback.
// This is never a Layer/FFX Submit authorization.
#include "fsr_f7_early_fence_contract.h"
#include "fsr_c03_exact_ticket_contract.h"
#include <cstdint>
namespace ldgf_c03_private_convert {
enum class Decision:std::uint8_t {
 Missing,OldSourceUnready,CurrentWindowClosed,Unfenced,
 WrongSourcePair,WrongTicketPair,NativeResourcesMismatch,
 PrivateOnly
};
inline Decision assess(
 const ldgf_f7_early_fence::Source& previous,
 const ldgf_f7_early_fence::Source& current,
 const ldgf_c03_exact_ticket::Source& previousTicket,
 const ldgf_c03_exact_ticket::Source& currentTicket,
 std::uint32_t exactBeforePresentUid,
 bool oldPrivateImagesReady,bool currentPrivateImagesReady,
 bool sameNativeQueueAndFormat,bool distinctImages)noexcept{
 if(!exactBeforePresentUid||!previous.generation||!current.generation||
    !previous.serial||!current.serial)return Decision::Missing;
 if(!previous.presentConfirmed||!previousTicket.sourcePresentConfirmed)
    return Decision::OldSourceUnready;
 if(current.presentConfirmed||current.presentUid||
    currentTicket.sourcePresentConfirmed||currentTicket.presentUid)
    return Decision::CurrentWindowClosed;
 const auto fenced=ldgf_f7_early_fence::assess(
    previous,current,exactBeforePresentUid);
 if(fenced==ldgf_f7_early_fence::Decision::Unfenced)
    return Decision::Unfenced;
 if(fenced!=ldgf_f7_early_fence::Decision::EvidenceOnly)
    return Decision::WrongSourcePair;
 if(ldgf_c03_exact_ticket::assess(
     previousTicket,currentTicket,exactBeforePresentUid)!=
    ldgf_c03_exact_ticket::Decision::EvidenceOnly)
    return Decision::WrongTicketPair;
 if(!oldPrivateImagesReady||!currentPrivateImagesReady||
    !sameNativeQueueAndFormat||!distinctImages)
    return Decision::NativeResourcesMismatch;
 return Decision::PrivateOnly;
}
} // namespace ldgf_c03_private_convert
