// SPDX-License-Identifier: MIT
#include "../tools/f7_stage/f7_camera_claim.h"
#include "../integration/host_extension/f7_camera_witness.h"
#if defined(NDEBUG)
#undef NDEBUG // Make Windows Release test assertions executable.
#endif
#include <cassert>
#include <cstdint>
#include <limits>
using namespace ldgf_f7_camera_claim;
int main(){
 static_assert(LegacyCap==24u);
 static_assert(ContinuousCheckpoint==16384u);
 static_assert(cap(false)==LegacyCap);
 static_assert(cap(true)==Unbounded);
 static_assert(!emit(0,LegacyCap,false));
 static_assert(emit(0,LegacyCap,true));
 static_assert(emit(23,LegacyCap,true));
 static_assert(!emit(24,LegacyCap,true));
 static_assert(!emit(0,ContinuousCheckpoint,true)); // no stale 16K limit
 static_assert(!emit(0,ContinuousCheckpoint+1,true));
 static_assert(emit(0,Unbounded,true));
 static_assert(emit(24,Unbounded,true)); // former 24-camera truncation
 static_assert(emit(ContinuousCheckpoint,Unbounded,true)); // former session stop
 static_assert(emit(uint64_t(ContinuousCheckpoint)*16u,Unbounded,true));
 static_assert(emit(uint64_t(1)<<40,Unbounded,true));
 static_assert(emit(std::numeric_limits<uint64_t>::max()-1,Unbounded,true));
 static_assert(!emit(ContinuousCheckpoint,Unbounded,false));
 std::uint64_t cameraClaims=0,stageClaims=0;
 constexpr std::uint64_t Samples=uint64_t(ContinuousCheckpoint)*4u+17u;
 for(std::uint64_t i=0;i<Samples;++i){
  const bool stage=withinLimit(i,Unbounded);
  const bool camera=emit(i,Unbounded,true);
  assert(camera==stage);
  cameraClaims+=unsigned(camera);
  stageClaims+=unsigned(stage);
 }
 assert(cameraClaims==Samples&&stageClaims==Samples);
 std::uint32_t legacyClaims=0;
 for(std::uint64_t i=0;i<Samples;++i)
  legacyClaims+=unsigned(emit(i,LegacyCap,true));
 assert(legacyClaims==LegacyCap);
 // Producer and camera witnesses remain identical by-value serial scope.
 ldgf_bridge::F7EngineCameraWitness camera{};
 camera.epoch=1;camera.serial=Samples;
 camera.thread=3;camera.width=1920;camera.height=1080;
 camera.status=ldgf_bridge::F7EngineCameraUnavailable;
 ldgf_bridge::F7EngineCameraWitness decoded{};
 assert(ldgf_bridge::f7Camera(&camera,sizeof(camera),decoded));
 assert(decoded.serial==camera.serial);
 assert(decoded.status==ldgf_bridge::F7EngineCameraUnavailable);
 return 0;
}
