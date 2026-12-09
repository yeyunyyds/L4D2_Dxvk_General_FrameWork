// SPDX-License-Identifier: MIT
#pragma once
#include "../fsr_backend_api.h"
#include "fsr_gpu_snapshot.h"
#include "fsr_gpu_convert.h"
#include <cstring>
#include <cmath>

// Preflight-only owner-scoped mapping to the existing 9-image official FSR
// adapter. The missing slots must NOT be synthesized from copies of another
// image: near-field history, HUD-free/pre-UI and output have distinct meaning.
// Neither this structure nor its copied handles extends the owners' lifetime.
namespace ldgf_fsr_stage {
struct Status {
  LdbFsrFrame frame{};
  uint32_t known=0,missing=0x1ffu;
  uint32_t semanticUncertified=0x1b0u;
  bool nearProtectionDisabled=false;
  bool sameDevice=false,conversionFenced=false,projection=false;
  bool measuredCadence=false,sourceLayoutsVerified=false;
  bool outputWritable=false;
  bool sdkReady() const noexcept {
    // A caller must additionally attest source phase, queue ordering,
    // layouts, fences, and successful separate ownership of all nine slots.
    return false;
  }
};
inline Status examine(const ldgf_fsr_snapshot::Snapshot::Resources& old,
                      const ldgf_fsr_snapshot::Snapshot::Resources& now,
                      const ldgf_fsr_snapshot::Snapshot::Resources& oldPresent,
                      const ldgf_fsr_snapshot::Snapshot::Resources& nowPresent,
                      const ldgf_fsr_convert::Converter::PrivateOutputs& out,
                      uint64_t sourceFrame,uint32_t generation,
                      const float* oldClip,const float* nowClip,
                      float measuredFrameTimeMs) noexcept {
  Status s{};
  const bool owners=old.complete&&now.complete&&
    oldPresent.complete&&nowPresent.complete&&out.fenceComplete&&
    oldPresent.device==now.device&&nowPresent.device==now.device&&
    oldPresent.queue==now.queue&&nowPresent.queue==now.queue&&
    oldPresent.physical==now.physical&&nowPresent.physical==now.physical&&
    oldPresent.family==now.family&&nowPresent.family==now.family&&
    oldPresent.width==now.width&&nowPresent.width==now.width&&
    oldPresent.height==now.height&&nowPresent.height==now.height&&
    oldPresent.colorFormat==now.colorFormat&&
    nowPresent.colorFormat==now.colorFormat&&
    old.colorLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
    now.colorLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
    old.depthLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
    now.depthLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
    oldPresent.colorLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
    nowPresent.colorLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
    out.convertedDepthLayout==VK_IMAGE_LAYOUT_GENERAL&&
    out.motionLayout==VK_IMAGE_LAYOUT_GENERAL&&
    out.maskLayout==VK_IMAGE_LAYOUT_GENERAL&&
    oldPresent.color&&nowPresent.color&&
    oldPresent.color!=nowPresent.color&&
    oldPresent.color!=old.color&&oldPresent.color!=now.color&&
    nowPresent.color!=old.color&&nowPresent.color!=now.color&&
    old.device&&old.device==now.device&&now.device==out.device&&
    old.queue&&old.queue==now.queue&&now.queue==out.queue&&
    old.physical==now.physical&&old.family==now.family&&
    old.width&&old.height&&old.width==now.width&&old.height==now.height&&
    now.width==out.width&&now.height==out.height&&
    old.colorFormat==now.colorFormat&&old.depthFormat==now.depthFormat&&
    old.color&&now.color&&old.depth&&now.depth&&
    out.currentDepth&&out.previousDepth&&out.motion&&out.output&&out.mask&&
    out.neutralBefore&&out.neutralAfter&&out.neutralNearProtectedOff&&
    out.neutralFormat==VK_FORMAT_R16G16B16A16_SFLOAT&&
    out.neutralLayout==VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL&&
    out.neutralBefore!=out.neutralAfter&&
    out.neutralBefore!=out.output&&out.neutralAfter!=out.output&&
    out.neutralBefore!=out.mask&&out.neutralAfter!=out.mask&&
    out.mask!=out.output&&out.mask!=oldPresent.color&&
    out.mask!=nowPresent.color&&out.mask!=now.color&&out.mask!=old.color&&
    out.mask!=out.currentDepth&&out.mask!=out.previousDepth&&
    out.mask!=out.motion&&
    out.output!=now.color&&out.output!=old.color&&
    out.output!=oldPresent.color&&out.output!=nowPresent.color&&
    out.output!=now.depth&&out.output!=old.depth&&
    out.output!=out.motion&&out.output!=out.currentDepth&&
    out.output!=out.previousDepth&&
    out.layout==VK_IMAGE_LAYOUT_GENERAL&&
    old.color!=now.color&&old.depth!=now.depth&&
    out.currentDepth!=out.previousDepth&&
    out.currentDepth!=out.motion&&out.previousDepth!=out.motion;
  s.sameDevice=owners;
  s.sourceLayoutsVerified=owners;
  // Converter creates a separately owned R8G8B8A8_STORAGE image in GENERAL.
  // Only an SDK command can populate its otherwise uninitialized pixels.
  s.outputWritable=owners;
  if(!owners||!sourceFrame||!generation||!oldClip||!nowClip)return s;
  s.measuredCadence=std::isfinite(measuredFrameTimeMs)&&
    measuredFrameTimeMs>=4.f&&measuredFrameTimeMs<=250.f;
  if(!s.measuredCadence)return s;
  s.frame.width=now.width;s.frame.height=now.height;s.frame.frame=sourceFrame;
  s.frame.frameTimeMs=measuredFrameTimeMs;
  s.frame.depthFormat=now.depthFormat;s.frame.finalFormat=now.colorFormat;
  std::memcpy(s.frame.viewProjection,nowClip,16*sizeof(float));
  s.projection=ldgf_depth::transform(nowClip,oldClip,s.frame.currentToPrevious);
  s.conversionFenced=out.fenceComplete&&out.historyUsed;
  s.frame.images[0]=now.depth;
  s.frame.images[1]=old.depth;
  // The primary backbuffer is a separate fenced copy from the candidate
  // camera-phase color; those phases must not be silently conflated.
  s.frame.images[2]=nowPresent.color;
  s.frame.images[3]=oldPresent.color;
  s.frame.images[4]=now.color; // candidate pre-UI; not engine-certified
  s.frame.images[5]=out.mask; // GPU-derived risk mask, not authoritative HUD
  s.frame.images[6]=out.output;
  s.frame.images[7]=out.neutralBefore;
  s.frame.images[8]=out.neutralAfter;
  // These are neutral compatibility images, NOT captured near history.
  // Bit 2 (0x4) remains unset so compose never enables near-protection.
  s.frame.flags&=~4u;
  s.nearProtectionDisabled=true;
  s.known=0x1ffu;
  s.missing=0;
  s.semanticUncertified=0x1b0u; // candidate pre-UI, HUD, neutral near pair
  // Candidate scene color is not yet a certified HUD-free draw phase.
  // Converted depth and camera motion are physically owned by Converter,
  // but they do NOT substitute for any missing legacy adapter slots.
  return s;
}
} // namespace ldgf_fsr_stage
