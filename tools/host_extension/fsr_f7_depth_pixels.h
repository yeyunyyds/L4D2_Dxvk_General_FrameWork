// SPDX-License-Identifier: MIT
#pragma once
// Offline-only, D24_UNORM_S8_UINT depth-aspect buffer analysis.
// Vulkan packs D24 depth in the low 24 bits of each 32-bit buffer word;
// the high 8 bits are undefined and MUST be ignored. Never assume
// traditional vs reversed-Z, or mistake depth variation for world proof.
#include <array>
#include <cstddef>
#include <cstdint>
namespace ldgf_f7_pixels {
constexpr uint32_t Grid=5, Tile=8, Tiles=Grid*Grid;
constexpr uint32_t PixelsPerTile=Tile*Tile;
constexpr uint32_t Samples=Tiles*PixelsPerTile;
constexpr uint32_t Bytes=Samples*4;
constexpr uint32_t Mask=0x00ffffffu;
constexpr uint32_t Far=Mask;
// Centers are deliberately distributed in the inner 5/6 of the frame.
constexpr uint32_t offset(uint32_t extent,uint32_t coordinate)noexcept {
 if(extent<Tile||coordinate>=Grid)return 0;
 const uint32_t center=(extent*(coordinate+1u))/(Grid+1u);
 const uint32_t start=center>Tile/2u?center-Tile/2u:0u;
 return start+Tile<=extent?start:extent-Tile;
}
struct Summary {
 uint32_t count=0,min=Mask,max=0,zero=0,full=0,intermediate=0;
 uint32_t variedTiles=0,buckets=0;
 // Aggregate-only 5x5 spatial signature, no raw sample values in logs.
 std::array<uint32_t,Tiles> tileMean24{};
 std::array<uint8_t,Tiles> tileFull{};
 std::array<uint8_t,Tiles> tileMid{};
 bool nonFlat=false,nontrivial=false;
};
inline Summary analyze(const uint32_t* words,size_t count)noexcept {
 Summary s{};
 if(!words||count!=Samples)return s; // Never analyze partial transfers.
 s.count=Samples;
 std::array<uint8_t,32> seen{};
 for(uint32_t tile=0;tile<Tiles;++tile){
  uint32_t lo=Mask,hi=0;
  uint64_t sum=0;
  for(uint32_t p=0;p<PixelsPerTile;++p){
   const uint32_t v=words[tile*PixelsPerTile+p]&Mask;
   if(v<lo)lo=v;if(v>hi)hi=v;
   if(v<s.min)s.min=v;if(v>s.max)s.max=v;
   sum+=v;
   if(v==0)++s.zero;
   else if(v==Mask){++s.full;++s.tileFull[tile];}
   else{++s.intermediate;++s.tileMid[tile];}
   seen[v>>19u]=1;
  }
  if(lo!=hi)++s.variedTiles;
  s.tileMean24[tile]=uint32_t(sum/PixelsPerTile);
 }
 for(auto bin:seen)if(bin)++s.buckets;
 s.nonFlat=s.min!=s.max;
 // A spatially varying sample with mid-range depth is a strong
 // non-clear candidate, but still NOT proof of correct scene geometry.
 s.nontrivial=s.nonFlat&&s.intermediate>0;
 return s;
}
// Descriptive temporal comparison; a changing view is NOT a motion vector.
// A different tile-average or non-clear coverage may mean camera motion,
// scene geometry, animation, clear ordering or unrelated depth content.
struct Delta {
 uint32_t changedMeanTiles=0,changedCoverageTiles=0;
 uint32_t greaterMeanTiles=0,lesserMeanTiles=0;
 uint32_t maxMeanDelta24=0;
 bool comparable=false;
};
constexpr uint32_t DepthDeltaThreshold=16384u; // Approx. 0.098% of D24 range.
inline Delta compare(const Summary& previous,const Summary& current)noexcept {
 Delta d{};
 if(previous.count!=Samples||current.count!=Samples)return d;
 d.comparable=true;
 for(uint32_t i=0;i<Tiles;++i){
  const uint32_t a=previous.tileMean24[i],b=current.tileMean24[i];
  const uint32_t diff=a>b?a-b:b-a;
  if(diff>=DepthDeltaThreshold){
   ++d.changedMeanTiles;
   if(a>b)++d.lesserMeanTiles;
   else ++d.greaterMeanTiles;
  }
  if(diff>d.maxMeanDelta24)d.maxMeanDelta24=diff;
  if(previous.tileFull[i]!=current.tileFull[i]||
     previous.tileMid[i]!=current.tileMid[i])++d.changedCoverageTiles;
 }
 return d;
}
} // namespace ldgf_f7_pixels
