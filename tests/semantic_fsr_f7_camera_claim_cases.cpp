// SPDX-License-Identifier: MIT
#include "../tools/f7_stage/f7_camera_claim.h"
#include "../integration/host_extension/f7_camera_witness.h"
#include <cassert>
#include <cstdint>
using namespace ldgf_f7_camera_claim;
int main(){
 static_assert(LegacyCap==24);
 static_assert(ContinuousCap==16384);
 static_assert(cap(false)==LegacyCap);
 static_assert(cap(true)==ContinuousCap);
 static_assert(!emit(0,0,true));
 static_assert(!emit(24,LegacyCap,true));
 static_assert(!emit(ContinuousCap,ContinuousCap,true));
 static_assert(emit(24,ContinuousCap,true)); // historical truncation regression
 static_assert(emit(ContinuousCap-1,ContinuousCap,true));
 static_assert(!emit(ContinuousCap-1,ContinuousCap,false));
 static_assert(!emit(0,ContinuousCap+1,true));
 static_assert(!emit(0,32,true));
 std::uint32_t cameraClaims=0,stageClaims=0;
 for(std::uint32_t i=0;i<ContinuousCap+2;++i){
  const bool stage=i<ContinuousCap;
  const bool camera=emit(i,ContinuousCap,true);
  assert(camera==stage);
  cameraClaims+=unsigned(camera);
  stageClaims+=unsigned(stage);
 }
 assert(cameraClaims==ContinuousCap);
 assert(stageClaims==ContinuousCap);
 std::uint32_t legacyClaims=0;
 for(std::uint32_t i=0;i<ContinuousCap;++i)
  legacyClaims+=unsigned(emit(i,LegacyCap,true));
 assert(legacyClaims==LegacyCap);
 // Camera and source receipts remain by-value; the budget extends
 // metadata availability, not authority over shader-camera provenance.
 ldgf_bridge::F7EngineCameraWitness camera{};
 camera.epoch=1;camera.serial=ContinuousCap;
 camera.thread=3;camera.width=1920;camera.height=1080;
 camera.status=ldgf_bridge::F7EngineCameraUnavailable;
 ldgf_bridge::F7EngineCameraWitness decoded{};
 assert(ldgf_bridge::f7Camera(&camera,sizeof(camera),decoded));
 assert(decoded.serial==camera.serial);
 assert(decoded.status==ldgf_bridge::F7EngineCameraUnavailable);
 return 0;
}
