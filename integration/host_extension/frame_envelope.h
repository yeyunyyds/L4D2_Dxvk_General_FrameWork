// SPDX-License-Identifier: MIT
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include "diagnostic_wire.h"

// New producer-generated frame envelope for the EXISTING typed extension channel.
// An observation identifies a capture; it is NOT a verified engine phase, GPU
// snapshot or authenticated renderer lease. Host must bind execution separately.
namespace ldgf_bridge {
constexpr uint32_t FrameEnvelopeType=5,FrameEnvelopeVersion=1;
constexpr uint32_t FrameMain=1,FrameWorldDepth=2,FrameBeforeHud=3,
                   FrameInvalidate=4,FrameObservedView=5;
#pragma pack(push,4)
struct FrameEnvelope {
 uint32_t version=FrameEnvelopeVersion,kind=0;
 // flags=1 only for FrameObservedView: frame is RenderView ordinal, not Present.
 uint32_t generation=0,width=0,height=0,flags=0;
 uint64_t frame=0,sequence=0,view=0;
 uint64_t producer=0;
};
#pragma pack(pop)
static_assert(sizeof(FrameEnvelope)==56,"LDGF frame envelope V1 layout");
static_assert(sizeof(FrameEnvelope)<=16384,"existing extension message limit");
// No supplied frame/sequence means no ordered identity. A decoded packet
// describes claimed producer data; it cannot attest the game render phase.
inline bool frameEnvelope(const void* bytes,size_t size,FrameEnvelope& out) noexcept {
 out={};
 if(!bytes||size!=sizeof(FrameEnvelope))return false;
 std::memcpy(&out,bytes,size);
 return out.version==FrameEnvelopeVersion&&
  (out.kind==FrameMain||out.kind==FrameWorldDepth||
   out.kind==FrameBeforeHud||out.kind==FrameInvalidate||
   out.kind==FrameObservedView)&&
  out.generation&&out.frame&&out.sequence&&out.view&&out.producer&&
  out.width>=64&&out.height>=64&&out.width<=16384&&out.height<=16384&&
  (out.flags==0||(out.kind==FrameObservedView&&out.flags==1));
}
} // namespace ldgf_bridge
