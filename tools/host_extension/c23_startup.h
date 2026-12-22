// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
namespace c23 {
// One-use startup permission. No old resource handles survive in the token.
struct Startup {
 unsigned device=0,generation=0,uid=0;
 bool ledger=false;
 void before(unsigned d,unsigned g,unsigned u,bool pristine) noexcept {
  bool clean=pristine&&!uid&&d&&g&&g!=UINT32_MAX&&u;
  *this={};
  if(clean){device=d;generation=g+1;uid=u;}
 }
 bool finish(unsigned d,unsigned g,unsigned u,bool success,bool empty) noexcept {
  bool ok=uid&&ledger&&success&&empty&&d==device&&g==generation&&u==uid;
  *this={};return ok;
 }
};
inline bool select(unsigned submitted, unsigned long long source,
                   unsigned long long reserved,bool complete) noexcept {
 if(!source||submitted>=32)return false;
 return !reserved||complete||source<=reserved||source-reserved>3;
}
template<class S> bool idle(const S& s) noexcept {
 if(s.f7PreHud||s.f7DisplayGpu||s.f7AsyncGpu||s.f7ShadowLatestEpoch||
    s.f7ShadowLatestPresentSerial||s.f7CopyAttempts||s.f7CopyDisabled||
    s.f7CopyQuarantined||s.f7NativeV2Provider)return false;
 for(const auto& r:s.f7ResidualFrames)
  if(r.snapshot||r.submitted||r.quarantined||r.receipt.serial)return false;
 return true;
}
}
