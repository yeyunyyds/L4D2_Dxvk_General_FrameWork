// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
namespace c25 {
constexpr unsigned count=9, stride=512, bytes=count*stride;
constexpr unsigned xy[count][2]={{50,50},{25,50},{75,50},{50,25},{50,75},{10,92},{38,92},{67,92},{93,92}};
constexpr unsigned origin(unsigned size,unsigned i,unsigned axis){
 return size*xy[i][axis]/100-4;
}
constexpr bool sample(std::uint64_t serial){
 return serial&&(serial<=8||serial%128<2);
}
struct Diff {std::uint64_t mask=0;unsigned changed=0,peak=0,sum=0;};
inline Diff compare(const unsigned char* finalRow,const unsigned char* pre){
 Diff d;
 for(unsigned i=0;i<64;++i){
  unsigned peak=0;
  for(unsigned j=0;j<3;++j){
   const int delta=int(finalRow[4*i+j])-int(pre[4*i+j]);
   const auto v=unsigned(delta<0?-delta:delta);
   d.sum+=v;if(v>peak)peak=v;
  }
  if(peak){++d.changed;d.mask|=std::uint64_t(1)<<i;}
  if(peak>d.peak)d.peak=peak;
 }
 return d;
}
}
