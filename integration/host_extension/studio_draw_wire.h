// SPDX-License-Identifier: MIT
#pragma once
// Type 6 is an OBSERVED Studio draw candidate and never a native main pass,
// live asset revision, actual depth coverage or an authenticated Present.
#include "diagnostic_wire.h"
#include <cstdint>
#include <cstddef>
#include <cstring>
namespace ldgf_bridge {
constexpr uint32_t StudioDrawType=6u,StudioDrawVersion=1u;
#pragma pack(push,4)
struct StudioDraw {
 uint32_t version=StudioDrawVersion;
 uint32_t view=0,kind=0,refEHandle=0xffffffffu;
 uint32_t checksum=0,lod=0,body=0,skin=0,bones=0;
 uint32_t studioFlags=0,callerRva=0;
 uint32_t clientClass=0,handleStatus=0;
 unsigned char modelName[64]{};
};
#pragma pack(pop)
static_assert(sizeof(StudioDraw)==116,"Studio draw wire size");
inline bool studioDraw(const void* data,size_t n,StudioDraw& out) noexcept {
 StudioDraw candidate{};
 if(!data||n!=sizeof(StudioDraw)){out={};return false;}
 std::memcpy(&candidate,data,n);
 const bool valid=candidate.version==StudioDrawVersion&&candidate.view&&
  (candidate.kind==0||candidate.kind==2)&&
  validRefEHandle(candidate.refEHandle)&&
  candidate.checksum&&candidate.bones&&candidate.bones<=MaxBones&&
  candidate.clientClass&&candidate.handleStatus==6u&&
  // Exact studiorender.dll callback RVAs from the pinned x86 experiment:
  // single DrawModel and direct Array2, NOT queued Array2 (0x681ce).
  ((candidate.kind==0u&&candidate.callerRva==0x6a35du)||
   (candidate.kind==2u&&candidate.callerRva==0x6a7a1u&&
    candidate.studioFlags==1u));
 out=valid?candidate:StudioDraw{};
 return valid;
}
inline bool drawMatchesPose(const StudioDraw& d,const Pose& p) noexcept {
 return p.h.version==VerifiedPoseVersion&&
  d.view==p.h.view&&d.kind==p.h.kind&&
  d.refEHandle==p.h.identity&&d.checksum==p.h.checksum&&
  d.lod==p.h.lod&&d.body==p.h.body&&d.skin==p.h.skin&&
  d.bones==p.h.bones&&d.studioFlags==p.h.flags&&
  !std::memcmp(d.modelName,p.h.modelName,64);
}
// Host command UID is an independent sequence domain from Studio view IDs.
// A receipt may only match a later packet; no UID arithmetic is assumed.
struct StudioDrawReceipt {
 StudioDraw candidate{};
 uint32_t uid=0;
 bool pending=false;
 void reset() noexcept {candidate={};uid=0;pending=false;}
 void observe(const StudioDraw& d,uint32_t messageUid) noexcept {
  candidate=d;uid=messageUid;pending=bool(messageUid);
 }
 bool consume(const Pose& p,uint32_t poseUid) noexcept {
  const bool valid=pending&&poseUid>uid&&drawMatchesPose(candidate,p);
  reset();
  return valid;
 }
};
} // namespace ldgf_bridge
