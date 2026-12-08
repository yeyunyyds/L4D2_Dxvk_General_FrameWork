#pragma once
#include <cstdint>
namespace ldb_camera {
// A conservative observation of the existing D3D capture path, NOT a
// native engine stage certificate. Unknown or late snapshots stay legacy.
struct SceneCapture {
 uint64_t frame=0, color=0, depth=0;
 uint32_t generation=0;
 uint64_t drawUid=0, copyUid=0;
 bool preNear=false, fullViewport=false;
 constexpr bool eligible(uint64_t presentFrame,uint32_t presentGeneration,
                         uint64_t presentUid,uint64_t sceneColor,uint64_t sceneDepth,
                         uint64_t nearTarget,uint64_t nearDraws,bool nearMaskValid) const noexcept {
  return preNear&&fullViewport&&color&&depth&&frame==presentFrame&&generation==presentGeneration&&
         drawUid<copyUid&&copyUid<presentUid&&color==sceneColor&&depth==sceneDepth&&
         nearTarget==color&&nearDraws>0&&nearMaskValid;
 }
};
}
