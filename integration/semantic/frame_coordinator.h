#pragma once
// Independent semantic frame coordinator. Serialized Host device dispatcher only.
// Not a wire struct: adapters must encode fields explicitly, never memcpy ABI layout.
#include "../ldb/camera_state.h"
#include <cstdint>
#include <cmath>

namespace ldgf::semantic {
enum class Stage : uint8_t { Idle, Main, Depth, Scene, AwaitPresent, Invalid };
enum class Decision : uint8_t { Native, Warmup, Interpolate };
enum class Reason : uint8_t { None, Missing, Ordering, Identity, Camera, Resource, Discontinuity, PresentFailed };
enum class DepthEncoding : uint8_t { Device01, ReversedDevice01 };
struct Key {
  uint64_t device=0, generation=0, frame=0;
  bool valid() const noexcept { return device && generation && frame; }
  bool operator==(const Key& b) const noexcept {
    return device==b.device && generation==b.generation && frame==b.frame;
  }
};
struct Extent {
  uint32_t width=0, height=0;
  bool valid() const noexcept { return width && height && width<=16384 && height<=16384; }
  bool operator==(const Extent& b) const noexcept { return width==b.width && height==b.height; }
};
struct Camera {
  ldb_camera::Matrix viewProjection{};
  float nearPlane=0, farPlane=0, verticalFov=0;
  Extent extent{};
  bool valid() const noexcept {
    std::array<double,16> inv{};
    return extent.valid() && std::isfinite(nearPlane) && std::isfinite(farPlane)
      && std::isfinite(verticalFov) && nearPlane>0 && farPlane>nearPlane
      && verticalFov>0 && verticalFov<3.141593f && ldb_camera::inverse(viewProjection,inv);
  }
};
// ID refers to a verified Host resource snapshot, not an engine pointer.
// lifetime/format/layout/fence ownership remain with existing GPU input leases.
struct Resource {
  uint64_t device=0,generation=0,id=0;
  Extent extent{};
  uint32_t samples=0;
  bool valid(const Key& k,const Extent& e) const noexcept {
    return id && device==k.device && generation==k.generation && extent==e && samples==1;
  }
};
struct Frame {
  Key key{};
  Camera camera{};
  Resource depth{}, scene{};
  DepthEncoding depthEncoding=DepthEncoding::Device01;
};
struct Candidate {
  Decision decision=Decision::Native;
  Reason reason=Reason::Missing;
  Frame current{};
  Camera previousCamera{};
};
struct Stats {
  uint64_t rejected=0, native=0, warmup=0, interpolate=0, committed=0, resets=0;
};
// No locks, allocations, waits or callbacks. One instance per Host device.
// Depth and scene markers denote snapshots already placed in the ordered GPU stream.
// Auxiliary views must be excluded by the producer; ambiguous main views invalidate.
class Coordinator {
  Stage stage_=Stage::Idle;
  Reason error_=Reason::None;
  Frame current_{};
  Key previousKey_{}, lastAttempt_{};
  DepthEncoding previousDepthEncoding_=DepthEncoding::Device01;
  Camera previousCamera_{};
  bool history_=false, pending_=false, eligible_=false;
  uint64_t seq_=0;
  Stats stats_{};
  void clearHistory() noexcept { history_=false; previousKey_={}; previousCamera_={}; }
  bool reject(Reason why) noexcept {
    if(stage_!=Stage::Invalid) { ++stats_.rejected; error_=why; }
    stage_=Stage::Invalid; eligible_=false; clearHistory(); return false;
  }
  bool step(const Key& key,uint64_t seq,Stage expected) noexcept {
    if(stage_==Stage::Invalid) return false;
    if(stage_!=expected || !seq || seq<=seq_) return reject(Reason::Ordering);
    if(!(key==current_.key)) return reject(Reason::Identity);
    seq_=seq; return true;
  }
public:
  void reset() noexcept {
    stage_=Stage::Idle; error_=Reason::None; current_={}; seq_=0;
    pending_=false; eligible_=false; lastAttempt_={}; clearHistory(); ++stats_.resets;
  }
  // Call on camera cuts, map changes, pause/resume, device loss or ambiguous views.
  void invalidate() noexcept { reject(Reason::Discontinuity); }
  bool begin(const Key& key,uint64_t seq,const Camera& camera) noexcept {
    if(stage_!=Stage::Idle || pending_) return reject(Reason::Ordering);
    if(!key.valid()) return reject(Reason::Identity);
    if(!seq) return reject(Reason::Ordering);
    if(lastAttempt_.valid() && (key.device!=lastAttempt_.device || key.generation<lastAttempt_.generation ||
      (key.generation==lastAttempt_.generation && key.frame<=lastAttempt_.frame)))
      return reject(Reason::Identity);
    if(!camera.valid()) return reject(Reason::Camera);
    current_={}; current_.key=key; current_.camera=camera;
    seq_=seq; stage_=Stage::Main; error_=Reason::None; return true;
  }
  bool depth(const Key& key,uint64_t seq,const Resource& res,DepthEncoding encoding) noexcept {
    if(!step(key,seq,Stage::Main)) return false;
    if(!res.valid(key,current_.camera.extent)
      || (encoding!=DepthEncoding::Device01 && encoding!=DepthEncoding::ReversedDevice01))
      return reject(Reason::Resource);
    current_.depth=res; current_.depthEncoding=encoding; stage_=Stage::Depth; return true;
  }
  bool scene(const Key& key,uint64_t seq,const Resource& res) noexcept {
    if(!step(key,seq,Stage::Depth)) return false;
    if(!res.valid(key,current_.camera.extent) || res.id==current_.depth.id)
      return reject(Reason::Resource);
    current_.scene=res; stage_=Stage::Scene; return true;
  }
  Candidate beforePresent(const Key& key,uint64_t seq) noexcept {
    if(pending_) { reject(Reason::Ordering); return {Decision::Native,Reason::Ordering,{},{}}; }
    pending_=true;
    if(!step(key,seq,Stage::Scene)) {
      ++stats_.native;
      return {Decision::Native,error_,{},{}};
    }
    stage_=Stage::AwaitPresent; eligible_=true; lastAttempt_=key;
    const bool adjacent=history_ && previousKey_.device==key.device
      && previousKey_.generation==key.generation && key.frame>previousKey_.frame
      && key.frame-previousKey_.frame==1 && previousCamera_.extent==current_.camera.extent && previousDepthEncoding_==current_.depthEncoding;
    if(!adjacent) {
      clearHistory(); ++stats_.warmup;
      return {Decision::Warmup,Reason::Discontinuity,current_,{}};
    }
    ++stats_.interpolate;
    return {Decision::Interpolate,Reason::None,current_,previousCamera_};
  }
  // Input accepted means the same frame's GPU snapshots were retained by the
  // backend (including warmup); success refers to the original native Present.
  bool afterPresent(const Key& key,bool inputAccepted,bool presentSucceeded) noexcept {
    const bool commit=pending_ && eligible_ && stage_==Stage::AwaitPresent
      && key==current_.key && inputAccepted && presentSucceeded;
    if(commit) {
      previousKey_=current_.key; previousCamera_=current_.camera;
      previousDepthEncoding_=current_.depthEncoding; history_=true;
      ++stats_.committed;
    } else { clearHistory(); }
    stage_=Stage::Idle; current_={}; seq_=0; pending_=false; eligible_=false; error_=Reason::None;
    return commit;
  }
  Stage stage() const noexcept { return stage_; }
  Stats stats() const noexcept { return stats_; }
  bool hasHistory() const noexcept { return history_; }
};
} // namespace ldgf::semantic
