// SPDX-License-Identifier: MIT
#pragma once
// LDGF F7 engine-camera witness: a by-value, order-paired candidate.
// This is NOT a shader-camera or world-depth authenticity certificate.
// The producer emits this immediately BEFORE Type 8 on the same thread.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cmath>
namespace ldgf_bridge {
constexpr uint32_t F7EngineCameraType=9,F7EngineCameraVersion=1;
enum F7EngineCameraStatus:uint32_t {
 F7EngineCameraUnavailable=1,F7EngineCameraBadMatrices=2,
 F7EngineCameraReady=3
};
#pragma pack(push,4)
struct F7EngineCameraWitness {
 uint32_t version=F7EngineCameraVersion,epoch=0;
 uint32_t width=0,height=0,thread=0,status=F7EngineCameraUnavailable;
 uint64_t serial=0;
 float worldToScreen[16]{},worldToView[16]{};
};
#pragma pack(pop)
static_assert(sizeof(F7EngineCameraWitness)==160,"F7 engine camera by-value wire ABI");
inline bool f7Camera(const void* bytes,size_t len,
                     F7EngineCameraWitness& out)noexcept {
 out={};
 if(!bytes||len!=sizeof(out))return false;
 std::memcpy(&out,bytes,len);
 if(out.version!=F7EngineCameraVersion||!out.epoch||
    !out.width||!out.height||out.width>4096||out.height>4096||
    !out.thread||!out.serial||
    out.status<F7EngineCameraUnavailable||
    out.status>F7EngineCameraReady)return false;
 if(out.status==F7EngineCameraReady){
  bool screenNonzero=false,viewNonzero=false;
  for(float f:out.worldToScreen){
   if(!std::isfinite(f)||std::abs(f)>1e8f)return false;
   screenNonzero|=f!=0.f;
  }
  for(float f:out.worldToView){
   if(!std::isfinite(f)||std::abs(f)>1e8f)return false;
   viewNonzero|=f!=0.f;
  }
  if(!screenNonzero||!viewNonzero)return false;
 } else {
  // Missing/unverified camera must never carry untrusted matrix data.
  for(float f:out.worldToScreen)if(f!=0.f)return false;
  for(float f:out.worldToView)if(f!=0.f)return false;
 }
 return true;
}
} // namespace ldgf_bridge
