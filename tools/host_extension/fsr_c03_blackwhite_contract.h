// SPDX-License-Identifier: MIT
#pragma once
// Strict semantic eligibility for counterfactual UI alpha reconstruction.
//
// Known mix on two initial backgrounds with exactly the same UI draws:
//   black = effectivePremultipliedUi
//   white = black + (1 - effectiveAlpha)
//   effectiveAlpha = 1 - (white - black)
// The equation only holds if ALL relevant draws use source alpha and
// inverse-source-alpha (or premultiplied ONE + inverse-source-alpha),
// with no sRGB conversion, read-feedback, multi-sampling, or state
// differences between original, black and white passes.
// This contract is NOT satisfied by PR #15's pre/post backbuffer copies.
#include <cstdint>
namespace ldgf_c03_blackwhite {
inline constexpr std::uint32_t BlendAdd=1u;
inline constexpr std::uint32_t BlendOne=2u;
inline constexpr std::uint32_t BlendSrcAlpha=5u;
inline constexpr std::uint32_t BlendInvSrcAlpha=6u;
inline constexpr std::uint32_t AllChannels=0x0fu;
enum class Decision:std::uint8_t{
 MissingIdentity,NoReplay,DrawMismatch,WrongSourceSerial,WrongWindow,
 UnsafeBlend,UnsafeState,ImagesUnfenced,PrivateAlphaCandidateOnly
};
struct Trace{
 std::uint32_t generation=0,epoch=0,thread=0;
 std::uint64_t serial=0;
 std::uint32_t stageUid=0,firstAlphaUid=0,lastDrawUid=0,presentUid=0;
 std::uint32_t width=0,height=0,format=0;
 std::uint32_t drawCount=0,blackDraws=0,whiteDraws=0;
 std::uint64_t originalDrawHash=0,blackDrawHash=0,whiteDrawHash=0;
 std::uint32_t srcBlend=0,dstBlend=0,blendOp=0,colorWriteMask=0;
 bool blendEnabled=false,depthEnabled=false,stencilEnabled=false;
 bool separateAlphaBlend=false,srgbWrite=false,feedbackRead=false;
 bool multiSample=false,shaderChangesByTarget=false;
 bool privateBlackFenced=false,privateWhiteFenced=false;
 bool originalPresentSucceeded=false,originalSourcePreserved=false;
};
inline Decision assess(const Trace& x)noexcept{
 if(!x.generation||!x.epoch||!x.thread||!x.serial||
    !x.width||!x.height||!x.format||!x.stageUid)
  return Decision::MissingIdentity;
 if(!x.drawCount||!x.blackDraws||!x.whiteDraws)
  return Decision::NoReplay;
 if(x.drawCount!=x.blackDraws||x.drawCount!=x.whiteDraws||
    !x.originalDrawHash||
    x.originalDrawHash!=x.blackDrawHash||
    x.originalDrawHash!=x.whiteDrawHash)
  return Decision::DrawMismatch;
 if(!(x.stageUid<x.firstAlphaUid&&
      x.firstAlphaUid<=x.lastDrawUid&&
      x.lastDrawUid<x.presentUid)||!x.originalPresentSucceeded)
  return Decision::WrongWindow;
 if(!x.blendEnabled||
    (x.srcBlend!=BlendSrcAlpha&&x.srcBlend!=BlendOne)||
    x.dstBlend!=BlendInvSrcAlpha||
    x.blendOp!=BlendAdd||x.colorWriteMask!=AllChannels)
  return Decision::UnsafeBlend;
 if(x.depthEnabled||x.stencilEnabled||x.separateAlphaBlend||
    x.srgbWrite||x.feedbackRead||x.multiSample||
    x.shaderChangesByTarget||!x.originalSourcePreserved)
  return Decision::UnsafeState;
 if(!x.privateBlackFenced||!x.privateWhiteFenced)
  return Decision::ImagesUnfenced;
 return Decision::PrivateAlphaCandidateOnly;
}
inline bool matchesSource(const Trace& trace,
 std::uint32_t generation,std::uint32_t epoch,
 std::uint64_t serial,std::uint32_t presentUid)noexcept{
 return trace.generation==generation&&trace.epoch==epoch&&
        trace.serial==serial&&trace.presentUid==presentUid;
}
} // namespace ldgf_c03_blackwhite
