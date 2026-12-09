// SPDX-License-Identifier: MIT
#pragma once
// Portable reference only. Never use this per-vertex CPU oracle as a
// substitute for the eventual GPU raster or verified native frame lease.
#include "geometry_cache.h"
#include "motion_reference.h"
#include <array>
#include <cstddef>
namespace ldgf::semantic::geometry {
enum class MotionStatus:uint8_t {
 Ready,NoHistory,BadVertex,BadBoneSpace,InvalidProjection
};
struct MotionSample {
 MotionStatus status=MotionStatus::NoHistory;
 motion::Velocity pixels{};
};
inline MotionSample sampleVertex(const Mesh& mesh,const pose::Pair& pair,
                                Space inputSpace,std::size_t vertex,
                                const Matrix& currentVp,const Matrix& previousVp,
                                uint32_t width,uint32_t height) noexcept {
 if(!pair||!pair.count||pair.count!=mesh.bind.size()||pair.count>256)
  return {MotionStatus::NoHistory,{}};
 if(vertex>=mesh.vertices.size())return {MotionStatus::BadVertex,{}};
 std::array<motion::Affine,256> current{},previous{};
 if(!normalize(mesh,inputSpace,pair.current,pair.count,current.data())||
    !normalize(mesh,inputSpace,pair.previous,pair.count,previous.data()))
  return {MotionStatus::BadBoneSpace,{}};
 const auto& v=mesh.vertices[vertex];
 motion::Vertex skin{};
 skin.bindPosition={v.position[0],v.position[1],v.position[2]};
 for(unsigned k=0;k<4;++k) {
  if(v.joints[k]>65535u)return {MotionStatus::BadVertex,{}};
  skin.bone[k]=static_cast<uint16_t>(v.joints[k]);
  skin.weight[k]=v.weights[k];
 }
 const auto pixels=motion::skinned(currentVp,previousVp,skin,
     current.data(),previous.data(),pair.count,width,height);
 return pixels.valid?MotionSample{MotionStatus::Ready,pixels}:
                     MotionSample{MotionStatus::InvalidProjection,{}};
}
} // namespace ldgf::semantic::geometry
