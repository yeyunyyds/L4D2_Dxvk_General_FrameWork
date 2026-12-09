// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

// Device-dispatcher-owned metadata on actual D3D9 surfaces observed
// at semantic marker boundaries. A successful observation confirms
// only RT/depth format and extent AT the ordered marker; it does not
// prove the game's final world draw, HUD exclusion, or a Vulkan copy.
namespace ldgf::semantic {
struct SurfaceWitness {
 uint64_t device=0,generation=0,frame=0,sequence=0;
 uint32_t width=0,height=0;
 uint32_t rtFormat=0,depthFormat=0;
 uint32_t rtSamples=0,depthSamples=0;
 // Canonical IUnknown identities from the same Bridge process; never exported.
 uint64_t rtIdentity=0,depthIdentity=0;
 bool hasTarget=false,hasDepth=false;
 bool valid() const noexcept {
  return device&&generation&&frame&&sequence&&
         width>=64&&height>=64&&width<=4096&&height<=4096&&
         rtFormat&&depthFormat&&rtIdentity&&depthIdentity&&
         rtSamples==0&&depthSamples==0&&
         hasTarget&&hasDepth;
 }
};
struct CapturedPhases {
 SurfaceWitness depth{},beforeHud{};
 bool candidate() const noexcept {
  return depth.valid()&&beforeHud.valid()&&
   depth.device==beforeHud.device&&
   depth.generation==beforeHud.generation&&
   depth.frame==beforeHud.frame&&
   depth.sequence<beforeHud.sequence&&
   depth.width==beforeHud.width&&depth.height==beforeHud.height&&
   depth.rtFormat==beforeHud.rtFormat&&
   depth.depthFormat==beforeHud.depthFormat&&
   depth.rtIdentity==beforeHud.rtIdentity&&
   depth.depthIdentity==beforeHud.depthIdentity;
 }
 void clear() noexcept {depth={};beforeHud={};}
};
}
