// SPDX-License-Identifier: MIT
#pragma once
#include "semantic_protection.h"
#include <array>
#include <cmath>
namespace ldgf::semantic::interval {
// A color-difference interval is not an object coverage mask. In particular,
// transparent/same-color draws can leave identical before/after pixels.
// No claim of completeness is permitted by this producer.
struct Capture {
 Key key{};
 Resource before{}, after{};
 uint64_t beforeSequence=0,afterSequence=0;
 uint64_t targetToken=0,afterTargetToken=0;
 uint32_t colorEncoding=0,afterColorEncoding=0;
 bool authoritativePhase=false,onlyCategoryWrites=false,pixelAligned=false,retained=false;
 uint8_t category=0;
};
inline bool eligible(const Key& key,const Extent& extent,const Capture& c) noexcept {
 return key.valid()&&extent.valid()&&key==c.key&&c.before.valid(key,extent)&&
 c.after.valid(key,extent)&&c.before.id!=c.after.id&&
 c.beforeSequence&&c.afterSequence>c.beforeSequence&&
 c.targetToken&&c.targetToken==c.afterTargetToken&&c.colorEncoding&&
 c.colorEncoding==c.afterColorEncoding&&c.authoritativePhase&&
 c.onlyCategoryWrites&&c.pixelAligned&&c.retained&&
 (c.category==protection::Hud||c.category==protection::Viewmodel);
}
using RGB=std::array<float,3>;
inline bool changed(const RGB& a,const RGB& b,float epsilon) noexcept {
 if(!std::isfinite(epsilon)||epsilon<0)return false;
 bool difference=false;
 for(unsigned i=0;i<3;++i){
  if(!std::isfinite(a[i])||!std::isfinite(b[i]))return false;
  difference|=std::abs(a[i]-b[i])>epsilon;
 }
 return difference;
}
// The caller must independently validate visible contribution and alignment
// before treating this candidate image as positive semantic evidence.
inline uint8_t candidate(const Key& key,const Extent& extent,const Capture& c,
 const RGB& before,const RGB& after,float epsilon) noexcept {
 return eligible(key,extent,c)&&changed(before,after,epsilon)?c.category:0;
}
}
