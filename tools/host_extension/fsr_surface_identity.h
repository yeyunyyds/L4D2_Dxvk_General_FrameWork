// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

// P8-A read-only phase-to-present image identity. IDs are ephemeral borrowed
// Vulkan image handles; never retain them as resource leases or log addresses.
namespace ldgf_fsr_surface {
struct Image {
  uint64_t id=0;
  uint32_t format=0, layout=0, width=0, height=0;
  bool valid=false;
};
struct Pair {
  Image color{},depth{};
  uint32_t generation=0, view=0, cameraUid=0;
  bool full() const noexcept {
    return generation&&view&&cameraUid&&color.valid&&depth.valid&&
           color.id&&depth.id&&color.id!=depth.id&&
           color.width==depth.width&&color.height==depth.height&&
           color.width>=64&&color.height>=64;
  }
};
struct Comparison {
  bool qualifiedObservation=false;
  bool sameColor=false, sameDepth=false, sameExtent=false;
  bool sameFormats=false, sameLayouts=false;
};
class Tracker {
  Pair camera_{};
  bool armed_=false;
public:
  void clear() noexcept {camera_={};armed_=false;}
  void capture(const Pair& candidate) noexcept {
    // Later incorrect/partial markers invalidate earlier observations,
    // rather than silently reaching back to an obsolete rendering phase.
    camera_=candidate;
    armed_=candidate.full();
  }
  Comparison compare(uint32_t generation,uint32_t view,uint32_t presentUid,
                     const Image& color,const Image& depth) noexcept {
    Comparison result{};
    result.qualifiedObservation=armed_&&camera_.full()&&
       camera_.generation==generation&&camera_.view==view&&
       camera_.cameraUid<presentUid&&color.valid&&depth.valid&&
       color.id&&depth.id&&color.id!=depth.id;
    if(result.qualifiedObservation){
      result.sameColor=camera_.color.id==color.id;
      result.sameDepth=camera_.depth.id==depth.id;
      result.sameExtent=camera_.color.width==color.width&&
        camera_.color.height==color.height&&
        camera_.depth.width==depth.width&&
        camera_.depth.height==depth.height;
      result.sameFormats=camera_.color.format==color.format&&
                          camera_.depth.format==depth.format;
      result.sameLayouts=camera_.color.layout==color.layout&&
                          camera_.depth.layout==depth.layout;
    }
    clear();
    return result;
  }
};
} // namespace ldgf_fsr_surface
