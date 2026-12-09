#pragma once
#include "semantic_wire.h"

namespace ldgf::semantic {
// Observer only: never claims the markers contain actual retained GPU images.
// One instance per bound device; only the serialized Device dispatcher mutates it.
enum class ObservedStage : uint8_t { Idle, Main, Depth, Scene, Invalid };
struct ObservationStats {
  uint64_t accepted=0,rejected=0,presents=0,complete=0,partial=0,failed=0,resets=0,unmarked=0;
};
class BoundaryObserver {
  uint64_t device_=0, generation_=0, lastFrame_=0, sequence_=0;
  uint32_t expectedWidth_=0,expectedHeight_=0;
  bool requireNewGeneration_=false;
  ObservedStage stage_=ObservedStage::Idle;
  ObservationStats stats_{};
  bool reject() noexcept {
    ++stats_.rejected; stage_=ObservedStage::Invalid; return false;
  }
public:
  explicit BoundaryObserver(uint64_t device) noexcept : device_(device) {}
  bool marker(const wire::Marker& m) noexcept {
    if(!m.key.valid() || m.key.device!=device_ || !m.sequence || stage_==ObservedStage::Invalid)
      return reject();
    if(m.kind==wire::Kind::Main) {
      if(stage_!=ObservedStage::Idle || !m.camera.valid() || m.key.generation<generation_
         || (requireNewGeneration_ && m.key.generation<=generation_)
         || (m.key.generation==generation_ && m.key.frame<=lastFrame_)) return reject();
      generation_=m.key.generation; lastFrame_=m.key.frame; sequence_=m.sequence;
      expectedWidth_=m.camera.extent.width;expectedHeight_=m.camera.extent.height;
      requireNewGeneration_=false; stage_=ObservedStage::Main;
    } else {
      if(stage_==ObservedStage::Idle || m.key.generation!=generation_ ||
          m.key.frame!=lastFrame_ || m.sequence<=sequence_) return reject();
      sequence_=m.sequence;
      if(m.kind==wire::Kind::Invalidate) { stage_=ObservedStage::Invalid; ++stats_.accepted; return true; }
      if(m.kind==wire::Kind::WorldDepth && stage_==ObservedStage::Main) stage_=ObservedStage::Depth;
      else if(m.kind==wire::Kind::SceneBeforeHud && stage_==ObservedStage::Depth) stage_=ObservedStage::Scene;
      else return reject();
    }
    ++stats_.accepted; return true;
  }
  bool packet(const void* bytes,size_t size) noexcept {
    wire::Marker m{};
    if(!wire::decode(static_cast<const uint8_t*>(bytes),size,m)) return reject();
    return marker(m);
  }
  // Only a confirmed primary native Present closes an observation.
  bool present(bool succeeded) noexcept {
    ++stats_.presents;
    const bool complete=succeeded && stage_==ObservedStage::Scene;
    if(!succeeded) ++stats_.failed;
    if(complete) ++stats_.complete;
    else if(stage_==ObservedStage::Idle) ++stats_.unmarked;
    else ++stats_.partial;
    stage_=ObservedStage::Idle; sequence_=0;
    expectedWidth_=expectedHeight_=0;return complete;
  }
  void reset() noexcept {
    stage_=ObservedStage::Idle; sequence_=0;expectedWidth_=expectedHeight_=0;
    requireNewGeneration_=true; ++stats_.resets;
  }
  void invalidate() noexcept { reject(); }
  ObservationStats stats() const noexcept { return stats_; }
  ObservedStage stage() const noexcept { return stage_; }
  uint64_t generation() const noexcept { return generation_; }
  bool matchesCameraExtent(uint32_t w,uint32_t h) const noexcept {
    return expectedWidth_&&expectedHeight_&&w==expectedWidth_&&h==expectedHeight_&&
           (stage_==ObservedStage::Depth||stage_==ObservedStage::Scene);
  }
};
}
