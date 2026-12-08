// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

// P8-A experimental FSR3 admission, independent of Vulkan and SDK headers.
// These are caller-attested identities, NOT independently established engine
// boundaries. The caller must execute source conversion and FSR on the same
// ordered queue; otherwise this gate must never be used to authorize output.
namespace ldgf_fsr_trial {

constexpr uint32_t Version = 1;
constexpr uint32_t SourceQualified = 1u << 0;
constexpr uint32_t SameRenderView = 1u << 1;
constexpr uint32_t OwnedInputLease = 1u << 2;
constexpr uint32_t SourceProducerRecorded = 1u << 3;
constexpr uint32_t Required = SourceQualified | SameRenderView |
                              OwnedInputLease | SourceProducerRecorded;
constexpr uint32_t AllFlags = Required;

struct Frame {
  uint32_t size = sizeof(Frame), version = Version;
  uint32_t flags = 0, reserved = 0;
  uint64_t generation = 0, frameId = 0;
  uint64_t sourceViewId = 0, presentTicket = 0;
  uint64_t colorFrame = 0, depthFrame = 0, motionFrame = 0;
  uint64_t producerQueue = 0, consumerQueue = 0;
  uint64_t producerCommand = 0, consumerCommand = 0;
};

enum class Decision : uint32_t { Reject = 0, Reset = 1, Continue = 2 };

class Gate {
  bool valid_ = false, bound_ = false;
  uint64_t generation_ = 0, frame_ = 0, ticket_ = 0;
public:
  Decision inspect(const Frame &f) const noexcept {
    if (f.size != sizeof(Frame) || f.version != Version ||
        f.flags != AllFlags || f.reserved != 0 ||
        !f.generation || !f.frameId || !f.sourceViewId ||
        !f.presentTicket || !f.producerQueue ||
        f.producerQueue != f.consumerQueue ||
        !f.producerCommand ||
        f.producerCommand != f.consumerCommand ||
        f.colorFrame != f.frameId ||
        f.depthFrame != f.frameId ||
        f.motionFrame != f.frameId)
      return Decision::Reject;
    if (bound_ && f.generation != generation_)
      return Decision::Reject;
    if (!valid_)
      return Decision::Reset;
    // Vulkan borrowed views, FFX contexts and image leases belong to the
    // original swapchain/device lifetime. History reset alone cannot make
    // those resources valid in a new generation: recreate the backend.
    if (f.generation != generation_)
      return Decision::Reject;
    // Do not silently convert a repeated, reordered, or missing frame into
    // usable optical-flow history. The host must explicitly abandon history.
    if (frame_ == UINT64_MAX || ticket_ == UINT64_MAX ||
        f.frameId != frame_ + 1 || f.presentTicket <= ticket_)
      return Decision::Reject;
    return Decision::Continue;
  }
  void commit(const Frame &f) noexcept {
    valid_ = true;
    bound_ = true;
    generation_ = f.generation;
    frame_ = f.frameId;
    ticket_ = f.presentTicket;
  }
  void reset() noexcept {
    valid_ = false;
    // Preserve first-seen generation even after explicit reset. A fresh
    // backend Gate object is necessary to accept a new resource lifetime.
    frame_ = ticket_ = 0;
  }
};
} // namespace ldgf_fsr_trial
