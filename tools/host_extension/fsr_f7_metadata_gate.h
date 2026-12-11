// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
// Read-only metadata preflight; NOT a Vulkan image lease or GPU-copy gate.
// VK_IMAGE_USAGE_TRANSFER_SRC_BIT == 0x1, VK_SAMPLE_COUNT_1_BIT == 0x1.
namespace ldgf_f7_meta {
struct ImageDescription {
 bool nativeQualified=false,surfaceDescOk=false;
 uint32_t vkFormat=0,vkLayout=0,vkUsage=0,vkSamples=0,vkFlags=0,vkTiling=0;
 uint32_t vkWidth=0,vkHeight=0,vkDepth=0,vkMipLevels=0,vkLayers=0;
 uint32_t d3dFormat=0,d3dWidth=0,d3dHeight=0,d3dMsaa=0,d3dQuality=0;
};
enum Refusal : uint32_t {
 NativeMissing=1u<<0,SurfaceDescriptionMissing=1u<<1,
 ExtentMismatch=1u<<2,Multisample=1u<<3,
 TransferSourceMissing=1u<<4,InvalidLayout=1u<<5,
 DepthFormatUnsupported=1u<<6,MissingSurfaceAgreement=1u<<7
};
struct Review {
 uint32_t refusal=0;
 bool metadataCandidate=false;
 bool renderPhaseCertified=false,depthPixelsVerified=false;
 bool ownershipEstablished=false,gpuCopyAllowed=false,fsrDispatchAllowed=false;
};
constexpr bool depthFormat(uint32_t format) noexcept {
 // Vulkan: D32_SFLOAT=126, D24_UNORM_S8_UINT=129, D32_SFLOAT_S8_UINT=130
 return format==126||format==129||format==130;
}
constexpr Review inspect(const ImageDescription& c,
                         const ImageDescription& d) noexcept {
 Review out{};
 if(!c.nativeQualified||!d.nativeQualified)out.refusal|=NativeMissing;
 if(!c.surfaceDescOk||!d.surfaceDescOk)
  out.refusal|=SurfaceDescriptionMissing;
 if(!c.vkWidth||!c.vkHeight||c.vkWidth!=d.vkWidth||
    c.vkHeight!=d.vkHeight||c.vkDepth!=1||d.vkDepth!=1||
    c.vkWidth>4096||c.vkHeight>4096||
    c.vkMipLevels!=1||d.vkMipLevels!=1||
    c.vkLayers!=1||d.vkLayers!=1)
  out.refusal|=ExtentMismatch;
 if(c.vkSamples!=1||d.vkSamples!=1||c.d3dMsaa||d.d3dMsaa)
  out.refusal|=Multisample;
 if((c.vkUsage&1u)==0||(d.vkUsage&1u)==0)
  out.refusal|=TransferSourceMissing;
 if(!c.vkLayout||!d.vkLayout)out.refusal|=InvalidLayout;
 if(!depthFormat(d.vkFormat))out.refusal|=DepthFormatUnsupported;
 if(c.d3dWidth!=c.vkWidth||c.d3dHeight!=c.vkHeight||
    d.d3dWidth!=d.vkWidth||d.d3dHeight!=d.vkHeight||
    c.d3dMsaa!=d.d3dMsaa||c.d3dQuality!=d.d3dQuality)
  out.refusal|=MissingSurfaceAgreement;
 out.metadataCandidate=out.refusal==0;
 // GPU authority intentionally always false, including when metadata passes.
 return out;
}
} // namespace ldgf_f7_meta
