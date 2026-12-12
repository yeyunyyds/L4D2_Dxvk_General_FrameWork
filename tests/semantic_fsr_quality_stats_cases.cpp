// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_quality_stats.h"
#include <array>
#include <cassert>
#include <cstdio>
using namespace ldgf_fsr_quality;
int main(){
 std::array<uint8_t,Bytes> previous{},current{},generated{};
 assert(analyze(nullptr,previous.data(),current.data(),Bytes).count==0);
 assert(analyze(generated.data(),previous.data(),current.data(),Bytes-4).count==0);
 for(uint32_t i=0;i<Pixels;++i){
  const uint32_t n=i*4u;
  previous[n]=10;previous[n+1]=50;previous[n+2]=90;
  current[n]=30;current[n+1]=70;current[n+2]=110;
  generated[n]=20;generated[n+1]=60;generated[n+2]=100;
  generated[n+3]=0; // Real SDK sample had transparent alpha.
 }
 auto a=analyze(generated.data(),previous.data(),current.data(),Bytes);
 assert(a.count==Pixels && a.generatedNonBlack==Pixels);
 assert(a.alphaZero==Pixels && a.alphaOpaque==0);
 assert(a.sumGeneratedVsPrev==uint64_t(Pixels)*30u);
 assert(a.sumGeneratedVsCurrent==uint64_t(Pixels)*30u);
 assert(a.sumPrevVsCurrent==uint64_t(Pixels)*60u);
 assert(a.sourceMotionPixels==Pixels && a.tileDifferent==0);
 generated[Bytes-4]=200;generated[Bytes-1]=255;
 a=analyze(generated.data(),previous.data(),current.data(),Bytes);
 assert(a.tileDifferent==1);
 assert(a.alphaOpaque==1 && a.alphaZero==Pixels-1u);
 assert(a.channelMin[3]==0 && a.channelMax[3]==255);
 assert(a.sumGeneratedVsPrev>a.sumGeneratedVsCurrent);
 std::puts("LDGF_QUALITY_STATS_PASS paired_source_metrics=1 alpha_hist=1 spatial_variance=1 fail_closed=1");
 return 0;
}
