// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
// Real L4D2 frame-generation display authorization.
// Each requirement MUST come from the same verified native frame/generation.
// Diagnostic receipts are evidence, never substitutes for these claims.
namespace ldgf_fsr_gate {
enum Missing : uint32_t {
 NativeWorldPhase    = 1u<<0,
 DisplayCorrectColor = 1u<<1,
 PreHudBoundary      = 1u<<2,
 DynamicObjectMotion = 1u<<3,
 CalibratedCamera    = 1u<<4,
 GeneratedPixels     = 1u<<5,
 NativePresentTicket = 1u<<6,
 NativeQueueLease    = 1u<<7,
 FramePacing         = 1u<<8,
 UserDisplayOptIn    = 1u<<9,
 ResetLifetime       = 1u<<10,
 FullImageCompositor = 1u<<11
};
inline constexpr uint32_t All =
 NativeWorldPhase|DisplayCorrectColor|PreHudBoundary|DynamicObjectMotion|
 CalibratedCamera|GeneratedPixels|NativePresentTicket|NativeQueueLease|
 FramePacing|UserDisplayOptIn|ResetLifetime|FullImageCompositor;
struct Evidence {
 bool nativeWorldPhase=false;
 bool displayCorrectColor=false;
 bool preHudBoundary=false;
 bool dynamicObjectMotion=false;
 bool calibratedCamera=false;
 bool generatedPixels=false;
 bool nativePresentTicket=false;
 bool nativeQueueLease=false;
 bool framePacing=false;
 bool userDisplayOptIn=false;
 bool resetLifetime=false;
 bool fullImageCompositor=false;
};
inline constexpr uint32_t missing(const Evidence& e) noexcept {
 return (e.nativeWorldPhase?0u:NativeWorldPhase)|
  (e.displayCorrectColor?0u:DisplayCorrectColor)|
  (e.preHudBoundary?0u:PreHudBoundary)|
  (e.dynamicObjectMotion?0u:DynamicObjectMotion)|
  (e.calibratedCamera?0u:CalibratedCamera)|
  (e.generatedPixels?0u:GeneratedPixels)|
  (e.nativePresentTicket?0u:NativePresentTicket)|
  (e.nativeQueueLease?0u:NativeQueueLease)|
  (e.framePacing?0u:FramePacing)|
  (e.userDisplayOptIn?0u:UserDisplayOptIn)|
  (e.resetLifetime?0u:ResetLifetime)|
  (e.fullImageCompositor?0u:FullImageCompositor);
}
inline constexpr bool authorized(const Evidence& e) noexcept {
 return missing(e)==0;
}
static_assert(missing(Evidence{})==All, "Fail closed on no evidence");
static_assert(!authorized(Evidence{}), "No automatic Present substitution");
} // namespace ldgf_fsr_gate
