// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
namespace c47 {
inline bool enabled=false;
struct Window {
 unsigned age=0;
 bool admitted=false;
 enum Action{Wait,Claim,Join,Expire};
 Action step(bool valid,bool colorReady,bool resourcesReady) noexcept {
  if(!valid||++age>6)return Expire;
  if(admitted)return resourcesReady?Join:Wait;
  if(!colorReady)return Wait;
  return Claim;
 }
};
}
