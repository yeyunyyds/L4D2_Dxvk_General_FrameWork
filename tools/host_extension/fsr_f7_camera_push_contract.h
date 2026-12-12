// SPDX-License-Identifier: MIT
#pragma once
// Source-serial-attested, rigid CAMERA reprojection only. Candidate output
// is not model motion, world-geometry validation or FFX display admission.
#include "depth_math.h"
#include <array>
#include <cstdint>
#include <cstring>
namespace ldgf_f7_camera_push {
struct Frame {
 std::uint32_t generation=0,epoch=0;
 std::uint64_t serial=0;
 bool presented=false,cameraCandidate=false;
 std::array<float,16> worldToScreen{},worldToView{};
};
inline bool prepare(const Frame& previous,const Frame& current,
                    float (&outRows)[16],
                    bool currentPrePresentQualified=false)noexcept {
 std::memset(outRows,0,sizeof(float)*16);
 if(!previous.generation||previous.generation!=current.generation||
    !previous.epoch||previous.epoch!=current.epoch||
    !previous.serial||current.serial<=previous.serial||
    current.serial-previous.serial!=1u||
    !previous.presented||
    !(current.presented||currentPrePresentQualified)||
    !previous.cameraCandidate||!current.cameraCandidate)return false;
 float delta=0.f;
 if(!ldgf_depth::projectionCompatible(
       current.worldToScreen.data(),current.worldToView.data(),
       previous.worldToScreen.data(),previous.worldToView.data(),delta))
   return false;
 float rows[16]{};
 if(!ldgf_depth::transform(current.worldToScreen.data(),
                            previous.worldToScreen.data(),rows))return false;
 std::memcpy(outRows,rows,sizeof rows);
 return true;
}
} // namespace ldgf_f7_camera_push
