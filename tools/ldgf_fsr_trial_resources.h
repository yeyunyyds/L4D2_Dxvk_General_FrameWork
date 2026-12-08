// SPDX-License-Identifier: MIT
#pragma once
#include "fsr_backend_api.h"
#include <cmath>
#include <cstring>

// P8-A strict *shape* check before the experimental SDK path records any
// Vulkan commands. A VkImage handle cannot prove scene phase, layout,
// content, fence retirement, access/ownership or valid memory by itself.
// This is necessary admission only, never sufficient authorization.
namespace ldgf_fsr_trial {
enum class Slot : uint32_t {
  CurrentDepth, PreviousDepth, CurrentColor, PreviousColor,
  BeforeUi, HudMask, Output, NearBefore, NearAfter, Count
};
constexpr uint32_t Slots=static_cast<uint32_t>(Slot::Count);
static_assert(Slots==9,"SDK frame slot contract changed");
inline bool present(VkImage image) noexcept {
  return image!=VK_NULL_HANDLE;
}
inline bool validFrameShape(const LdbFsrFrame& f) noexcept {
  if(f.size!=sizeof(LdbFsrFrame)||!f.width||!f.height||
     f.width>4096||f.height>4096||!f.frame||
     (f.flags&~5u)!=0u ||
     !std::isfinite(f.frameTimeMs)||f.frameTimeMs<=0.f||
     f.frameTimeMs>1000.f)
    return false;
  const bool validDepth=f.depthFormat==VK_FORMAT_D24_UNORM_S8_UINT||
      f.depthFormat==VK_FORMAT_D32_SFLOAT_S8_UINT||
      f.depthFormat==VK_FORMAT_D32_SFLOAT;
  const bool validColor=f.finalFormat==VK_FORMAT_B8G8R8A8_UNORM||
      f.finalFormat==VK_FORMAT_R8G8B8A8_UNORM;
  if(!validDepth||!validColor)return false;
  bool matrixNonzero=false,projectionNonzero=false;
  for(float v:f.currentToPrevious){
    if(!std::isfinite(v))return false;
    matrixNonzero|=(v!=0.f);
  }
  for(float v:f.viewProjection){
    if(!std::isfinite(v))return false;
    projectionNonzero|=(v!=0.f);
  }
  if(!matrixNonzero||!projectionNonzero)return false;
  for(uint32_t i=0;i<Slots;++i){
    if(!present(f.images[i]))return false;
    // Fail closed rather than implicitly accepting one image for two roles,
    // in particular output aliasing any SDK input or unowned near history.
    for(uint32_t j=0;j<i;++j)
      if(f.images[i]==f.images[j])return false;
  }
  return true;
}
} // namespace ldgf_fsr_trial
