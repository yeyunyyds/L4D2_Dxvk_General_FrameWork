// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

// Vulkan command buffer/fence lifecycle independent of any render source.
// No SDK recording may occur until source semantic certification exists.
namespace ldgf_fsr_submit {
enum class Stage:uint32_t {
 Fresh=0,Recording=1,Recorded=2,Submitted=3,Retired=4,Poisoned=5
};
class Lifecycle {
 Stage stage_=Stage::Fresh;
public:
 Stage state()const noexcept{return stage_;}
 bool begin() noexcept {
  if(stage_!=Stage::Fresh)return false;
  stage_=Stage::Recording;return true;
 }
 bool end(bool ok) noexcept {
  if(stage_!=Stage::Recording)return poison();
  if(!ok)return poison();
  stage_=Stage::Recorded;return true;
 }
 bool submit(bool ok) noexcept {
  if(stage_!=Stage::Recorded)return poison();
  // Submission failure may be ambiguous with respect to driver work.
  if(!ok)return poison();
  stage_=Stage::Submitted;return true;
 }
 bool fence(bool completed) noexcept {
  if(stage_!=Stage::Submitted)return poison();
  if(!completed)return poison(); // MUST drain queue before destroying owners
  stage_=Stage::Retired;return true;
 }
 bool reusable() const noexcept {return stage_==Stage::Retired;}
 bool poisoned() const noexcept {return stage_==Stage::Poisoned;}
private:
 bool poison() noexcept {stage_=Stage::Poisoned;return false;}
};
} // namespace ldgf_fsr_submit
