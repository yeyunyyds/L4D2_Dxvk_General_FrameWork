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
// Projection agreement alone can hide the same scale/shear in V and VP.
// Accept either handedness, but require affine orthonormal camera axes.
inline bool rigidView(const std::array<float,16>& v) noexcept {
 for(float x:v)if(!std::isfinite(x))return false;
 for(unsigned j=0;j<4;++j)
  if(std::abs(v[12+j]-(j==3?1.f:0.f))>1e-5f)return false;
 for(unsigned i=0;i<3;++i)for(unsigned j=i;j<3;++j){
  double dot=0;
  for(unsigned k=0;k<3;++k)dot+=double(v[i*4+k])*v[j*4+k];
  if(std::abs(dot-(i==j?1.:0.))>0.002)return false;
 }
 return true;
}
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
 if(!rigidView(previous.worldToView)||!rigidView(current.worldToView))return false;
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
