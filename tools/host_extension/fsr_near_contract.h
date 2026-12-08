// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

// P8-A near-field source eligibility only. No sender in the existing
// Camera/Pose wire can provide these boundaries, and a claimed phase token
// does not independently prove a game draw has taken place.
// Native VkImages must be copied into separately owned, fenced RGBA16F images.
namespace ldgf_fsr_near {
constexpr uint32_t WireVersion=1u;
enum class Phase:uint32_t { BeforeNear=1u, AfterNear=2u };
struct Marker {
 uint32_t version=WireVersion,phase=0,view=0,generation=0;
 uint32_t width=0,height=0,format=0,reserved=0;
 uint64_t renderUid=0,commandUid=0,producer=0;
};
enum class Status:uint32_t { Reject=0, Before=1, Pair=2 };
class Gate {
 Marker before_{};
 bool armed_=false,finished_=false;
public:
 void reset() noexcept {before_={};armed_=finished_=false;}
 Status observe(const Marker& m) noexcept {
  constexpr uint32_t Rgba16Float=97u; // VkFormat R16G16B16A16_SFLOAT
  if(finished_||m.version!=WireVersion||m.reserved||!m.generation||
     !m.view||!m.renderUid||!m.commandUid||!m.producer||
     m.width<64||m.height<64||m.width>4096||m.height>4096||
     m.format!=Rgba16Float ||
     (m.phase!=uint32_t(Phase::BeforeNear)&&
      m.phase!=uint32_t(Phase::AfterNear))){
    reset();finished_=true;return Status::Reject;
  }
  if(!armed_){
   if(m.phase!=uint32_t(Phase::BeforeNear)){
    finished_=true;return Status::Reject;
   }
   before_=m;armed_=true;return Status::Before;
  }
  if(m.phase!=uint32_t(Phase::AfterNear)||
     m.generation!=before_.generation||m.view!=before_.view||
     m.width!=before_.width||m.height!=before_.height||
     m.format!=before_.format||m.producer!=before_.producer||
     m.renderUid<=before_.renderUid||m.commandUid<=before_.commandUid){
   reset();finished_=true;return Status::Reject;
  }
  finished_=true;return Status::Pair;
 }
 bool finished() const noexcept {return finished_;}
};
// This is an independent semantic boundary from Camera and Pose.
// VerifiedPair remains false until GPU ownership, real engine-source
// proof and two separately fenced images are verified.
struct VerifiedPair {
 bool markerSequence=false;
 bool producerAuthenticated=false;
 bool independentImages=false;
 bool gpuFenceComplete=false;
 bool matchingFrame=false;
 bool eligible() const noexcept {
  return markerSequence&&producerAuthenticated&&independentImages&&
         gpuFenceComplete&&matchingFrame;
 }
};
} // namespace ldgf_fsr_near
