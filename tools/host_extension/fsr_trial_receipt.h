// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

// P8-A Host observation-only receipt. It deliberately does NOT assert
// SourceQualified, OwnInputLease or ProducerRecorded: only the producer
// of real same-frame GPU images may make those assertions.
// No engine hooks or SDK references.
namespace ldgf_fsr_receipt {
struct Receipt {
  uint32_t generation=0, view=0, cameraUid=0, presentUid=0;
  uint32_t width=0, height=0;
  bool candidate=false;
};
class Tracker {
  uint32_t generation_=0, view_=0, cameraUid_=0;
  uint32_t width_=0, height_=0, beforeUid_=0, lastPresentUid_=0;
  bool candidate_=false, before_=false;
public:
  void reset(uint32_t generation) noexcept {
    generation_=generation;
    view_=cameraUid_=width_=height_=beforeUid_=lastPresentUid_=0;
    candidate_=before_=false;
  }
  void camera(uint32_t generation,uint32_t view,uint32_t uid,
              uint32_t width,uint32_t height,
              uint32_t kind,uint32_t call,uint32_t flags) noexcept {
    if(generation!=generation_||!view||!uid||uid<=cameraUid_||
       !width||!height||width>4096||height>4096){
      candidate_=false;return;
    }
    if(view<view_){candidate_=false;return;}
    // A precise observed phase candidate, NOT a validated final world draw.
    // The last camera in a RenderView must remain the observed candidate.
    view_=view;cameraUid_=uid;width_=width;height_=height;
    candidate_=kind==2&&call==1&&flags==1;
  }
  void before(uint32_t uid) noexcept {
    if(!uid||uid<=lastPresentUid_){
      before_=false;candidate_=false;return;
    }
    beforeUid_=uid;before_=true;
  }
  Receipt after(uint32_t uid,bool primarySuccess) noexcept {
    const bool matched=before_&&primarySuccess&&uid==beforeUid_&&
       uid>cameraUid_&&uid>lastPresentUid_&&candidate_&&view_;
    before_=false;
    candidate_=false; // one candidate cannot be reused by two Presents
    if(!primarySuccess||!uid||uid<=lastPresentUid_)return {};
    lastPresentUid_=uid;
    return {generation_,view_,cameraUid_,uid,width_,height_,matched};
  }
};
} // namespace ldgf_fsr_receipt
