// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_f7_metadata_gate.h"
#include <cassert>
using namespace ldgf_f7_meta;
static constexpr ImageDescription color() {
 ImageDescription x{};x.nativeQualified=true;x.surfaceDescOk=true;
 x.vkFormat=97;x.vkLayout=5;x.vkUsage=0x11;x.vkSamples=1;
 x.vkWidth=1920;x.vkHeight=1200;x.vkDepth=1;x.vkMipLevels=1;x.vkLayers=1;
 x.d3dWidth=1920;x.d3dHeight=1200;return x;
}
static constexpr ImageDescription depth(){
 auto x=color();x.vkFormat=129;x.vkLayout=3;return x;
}
int main() {
 static_assert(depthFormat(126)&&depthFormat(129)&&depthFormat(130));
 static_assert(!depthFormat(44));
 constexpr auto ok=inspect(color(),depth());
 static_assert(ok.metadataCandidate&&ok.refusal==0);
 static_assert(!ok.renderPhaseCertified&&!ok.depthPixelsVerified);
 static_assert(!ok.ownershipEstablished&&!ok.gpuCopyAllowed&&!ok.fsrDispatchAllowed);
 auto c=color(),d=depth();
 d.vkSamples=4;
 assert(inspect(c,d).refusal&Multisample);
 d=depth();d.vkUsage=0;
 assert(inspect(c,d).refusal&TransferSourceMissing);
 d=depth();d.vkFormat=44;
 assert(inspect(c,d).refusal&DepthFormatUnsupported);
 d=depth();d.d3dWidth=1280;
 assert(inspect(c,d).refusal&MissingSurfaceAgreement);
 d=depth();d.nativeQualified=false;
 assert(inspect(c,d).refusal&NativeMissing);
 d=depth();d.surfaceDescOk=false;
 assert(inspect(c,d).refusal&SurfaceDescriptionMissing);
 c=color();c.vkLayout=0;
 assert(inspect(c,d).refusal&InvalidLayout);
 c=color();d=depth();
 auto yes=inspect(c,d);
 assert(yes.metadataCandidate&&!yes.gpuCopyAllowed);
}
