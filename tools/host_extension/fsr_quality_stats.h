// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include <cstddef>
// Pure CPU, bounded 25-tile generated-frame vs source-frame comparison.
// Diagnostic only: no image-space interpolation, occlusion or HUD verdict.
// All RGB metrics are RGBA8 absolute byte distances for equal coordinates.
namespace ldgf_fsr_quality {
inline constexpr uint32_t Tiles=25,TilePixels=64,Pixels=Tiles*TilePixels;
inline constexpr uint32_t Bytes=Pixels*4;
struct Stats {
 uint32_t count=0,generatedNonBlack=0,alphaZero=0,alphaOpaque=0,
          alphaPartial=0,tileDifferent=0;
 uint32_t sourceMotionPixels=0;
 uint64_t hash=14695981039346656037ull;
 uint64_t sumGeneratedVsPrev=0,sumGeneratedVsCurrent=0,
          sumPrevVsCurrent=0;
 uint8_t channelMin[4]{255,255,255,255};
 uint8_t channelMax[4]{};
};
inline constexpr uint32_t absolute(uint8_t a,uint8_t b) noexcept {
 return a>=b?uint32_t(a-b):uint32_t(b-a);
}
inline Stats analyze(const uint8_t* generated,
                     const uint8_t* previous,
                     const uint8_t* current,
                     size_t bytes) noexcept {
 Stats s{};
 if(!generated||!previous||!current||bytes!=Bytes)return s;
 s.count=Pixels;
 uint64_t firstTile=0;
 for(uint32_t t=0;t<Tiles;++t){
  uint64_t tileHash=14695981039346656037ull;
  for(uint32_t q=0;q<TilePixels;++q){
   const uint32_t pos=(t*TilePixels+q)*4u;
   bool moved=false;
   for(uint32_t c=0;c<4;++c){
    const auto v=generated[pos+c];
    if(v<s.channelMin[c])s.channelMin[c]=v;
    if(v>s.channelMax[c])s.channelMax[c]=v;
    s.hash^=v;s.hash*=1099511628211ull;
    tileHash^=v;tileHash*=1099511628211ull;
    if(c<3){
     s.sumGeneratedVsPrev+=absolute(v,previous[pos+c]);
     s.sumGeneratedVsCurrent+=absolute(v,current[pos+c]);
     s.sumPrevVsCurrent+=absolute(previous[pos+c],current[pos+c]);
     if(absolute(previous[pos+c],current[pos+c])>8u)moved=true;
    }
   }
   if(moved)++s.sourceMotionPixels;
   if(generated[pos]||generated[pos+1]||generated[pos+2])
    ++s.generatedNonBlack;
   const auto alpha=generated[pos+3];
   if(alpha==0)++s.alphaZero;
   else if(alpha==255)++s.alphaOpaque;
   else ++s.alphaPartial;
  }
  if(t==0)firstTile=tileHash;
  else if(tileHash!=firstTile)++s.tileDifferent;
 }
 return s;
}
} // namespace ldgf_fsr_quality
