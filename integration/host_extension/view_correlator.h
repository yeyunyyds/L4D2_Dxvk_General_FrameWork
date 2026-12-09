// SPDX-License-Identifier: MIT
#pragma once
#include "diagnostic_wire.h"
#include "frame_envelope.h"
#include <cstdint>

// Portable, diagnostic-only camera/producer envelope correlation.
// Bridge UID is only compared with other Bridge UIDs; producer sequence
// is only compared with producer sequence. Neither certifies native Present.
namespace ldgf_bridge {
enum class Correlation : uint8_t {
  Matched, NoCamera, WrongView, WrongExtent, WrongOrder,
  DuplicateOrReplayed, WrongProducer, UnsupportedKind
};
struct ViewCorrelator {
 uint32_t cameraView=0,cameraWidth=0,cameraHeight=0,cameraUid=0;
 uint64_t lastSequence=0,lastProducer=0;
 uint32_t matchedView=0;
 bool cameraPending=false;
 void reset() noexcept {
   cameraView=cameraWidth=cameraHeight=cameraUid=0;
   lastSequence=lastProducer=0;matchedView=0;cameraPending=false;
 }
 void camera(const Camera& c,uint32_t uid) noexcept {
   cameraView=c.view;cameraWidth=c.width;cameraHeight=c.height;
   cameraUid=uid;cameraPending=true;matchedView=0;
 }
 bool verifiedPoseAssociated(uint32_t view) const noexcept {
   return !cameraPending&&view&&view==matchedView;
 }
 Correlation observe(const FrameEnvelope& e,uint32_t uid) noexcept {
   if(e.kind!=FrameObservedView||e.flags!=1) return Correlation::UnsupportedKind;
   if(!cameraPending) return Correlation::NoCamera;
   if(e.view!=cameraView||e.frame!=cameraView) return Correlation::WrongView;
   if(e.width!=cameraWidth||e.height!=cameraHeight) return Correlation::WrongExtent;
   if(uid<=cameraUid) return Correlation::WrongOrder;
   if(lastProducer&&e.producer!=lastProducer) return Correlation::WrongProducer;
   if(lastSequence&&e.sequence<=lastSequence) return Correlation::DuplicateOrReplayed;
   lastProducer=e.producer;lastSequence=e.sequence;
   matchedView=cameraView;cameraPending=false;
   return Correlation::Matched;
 }
};
} // namespace ldgf_bridge
