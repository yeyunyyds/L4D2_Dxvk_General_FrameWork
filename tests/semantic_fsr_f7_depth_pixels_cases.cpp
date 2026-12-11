// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_f7_depth_pixels.h"
#include <array>
#include <cassert>
using namespace ldgf_f7_pixels;
int main(){
 static_assert(Tiles==25&&Samples==1600&&Bytes==6400);
 static_assert(offset(1920,0)==316&&offset(1200,4)==996);
 static_assert(offset(64,0)+8<=64);
 std::array<uint32_t,Samples> words{};
 for(auto& w:words)w=0xAaffffffu;
 auto s=analyze(words.data(),words.size());
 assert(s.count==Samples&&s.full==Samples&&!s.nonFlat);
 assert(!s.nontrivial&&s.zero==0&&s.min==Mask);
 words.fill(0xff000000u);
 s=analyze(words.data(),words.size());
 assert(s.zero==Samples&&s.full==0&&!s.nontrivial);
 words.fill(0x01000000u);
 words[0]=0xffff0000u; // mid-range low 24 bits, high 8 ignored.
 words[1]=0x00555555u;
 words[PixelsPerTile]=Mask;
 s=analyze(words.data(),words.size());
 assert(s.nonFlat&&s.nontrivial&&s.variedTiles==2);
 assert(s.zero==Samples-3&&s.full==1&&s.intermediate==2);
 assert(s.min==0&&s.max==Mask&&s.buckets>=3);
 assert(analyze(nullptr,Samples).count==0);
 assert(analyze(words.data(),Samples-1).count==0);
}
