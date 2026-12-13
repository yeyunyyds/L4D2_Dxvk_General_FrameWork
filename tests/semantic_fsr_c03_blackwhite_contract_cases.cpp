// SPDX-License-Identifier: MIT
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_c03_blackwhite_contract.h"
#include <cassert>
using namespace ldgf_c03_blackwhite;
int main(){
 Trace s{};
 s.generation=12;s.epoch=4;s.thread=27;s.serial=131072;
 s.width=1920;s.height=1080;s.format=21;
 s.stageUid=100;s.firstAlphaUid=110;s.lastDrawUid=130;s.presentUid=140;
 s.drawCount=s.blackDraws=s.whiteDraws=28;
 s.originalDrawHash=s.blackDrawHash=s.whiteDrawHash=0x4dab12bc78u;
 s.srcBlend=BlendSrcAlpha;s.dstBlend=BlendInvSrcAlpha;
 s.blendOp=BlendAdd;s.colorWriteMask=AllChannels;
 s.blendEnabled=true;s.originalSourcePreserved=true;
 s.privateBlackFenced=s.privateWhiteFenced=true;
 s.originalPresentSucceeded=true;
 assert(assess(s)==Decision::PrivateAlphaCandidateOnly);
 assert(matchesSource(s,12,4,131072,140));
 assert(!matchesSource(s,12,4,131073,140));
 assert(!matchesSource(s,12,4,131072,141));
 s.srcBlend=BlendOne;assert(assess(s)==Decision::PrivateAlphaCandidateOnly);
 s.srcBlend=BlendSrcAlpha;
 auto bad=s;
 bad.serial=0;assert(assess(bad)==Decision::MissingIdentity);
 bad=s;bad.blackDraws=27;assert(assess(bad)==Decision::DrawMismatch);
 bad=s;bad.whiteDrawHash++;assert(assess(bad)==Decision::DrawMismatch);
 bad=s;bad.drawCount=0;assert(assess(bad)==Decision::NoReplay);
 bad=s;bad.firstAlphaUid=99;assert(assess(bad)==Decision::WrongWindow);
 bad=s;bad.originalPresentSucceeded=false;
 assert(assess(bad)==Decision::WrongWindow);
 bad=s;bad.srcBlend=7;assert(assess(bad)==Decision::UnsafeBlend);
 bad=s;bad.dstBlend=BlendOne;assert(assess(bad)==Decision::UnsafeBlend);
 bad=s;bad.blendOp=2;assert(assess(bad)==Decision::UnsafeBlend);
 bad=s;bad.blendEnabled=false;assert(assess(bad)==Decision::UnsafeBlend);
 bad=s;bad.colorWriteMask=7;assert(assess(bad)==Decision::UnsafeBlend);
 bad=s;bad.srgbWrite=true;assert(assess(bad)==Decision::UnsafeState);
 bad=s;bad.feedbackRead=true;assert(assess(bad)==Decision::UnsafeState);
 bad=s;bad.stencilEnabled=true;assert(assess(bad)==Decision::UnsafeState);
 bad=s;bad.depthEnabled=true;assert(assess(bad)==Decision::UnsafeState);
 bad=s;bad.multiSample=true;assert(assess(bad)==Decision::UnsafeState);
 bad=s;bad.separateAlphaBlend=true;assert(assess(bad)==Decision::UnsafeState);
 bad=s;bad.shaderChangesByTarget=true;
 assert(assess(bad)==Decision::UnsafeState);
 bad=s;bad.originalSourcePreserved=false;
 assert(assess(bad)==Decision::UnsafeState);
 bad=s;bad.privateWhiteFenced=false;
 assert(assess(bad)==Decision::ImagesUnfenced);
 bad=s;bad.privateBlackFenced=false;
 assert(assess(bad)==Decision::ImagesUnfenced);
 // PR #15's two plain before/after colors have never undergone UI
 // replays on independent black+white backgrounds, and remain invalid.
 bad=s;bad.blackDraws=bad.whiteDraws=0;
 assert(assess(bad)==Decision::NoReplay);
 return 0;
}
