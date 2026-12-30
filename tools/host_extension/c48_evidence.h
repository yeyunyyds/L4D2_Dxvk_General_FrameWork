// SPDX-License-Identifier: MIT
#pragma once
#include "c25_regions.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
namespace c48 {
inline bool enabled=false;
constexpr unsigned probes=c25::count*64u;
inline bool fits(unsigned w,unsigned h) noexcept {
 if(!w||!h||w>32768||h>32768)return false;
 for(unsigned i=0;i<c25::count;i++)
  if(c25::origin(w,i,0)>w-8||c25::origin(h,i,1)>h-8||w<8||h<8)return false;
 return true;
}
struct Grid {
 unsigned valid=0,boundary=0,moving=0,invalid=0;
 float lo=1,hi=0;
 void observe(const float* data) noexcept {
  const float z=data[0],x=data[1],y=data[2];
  if(data[3]!=1||!(z>=0&&z<=1)||!std::isfinite(x)||!std::isfinite(y)){
   ++invalid;return;
  }
  ++valid;boundary+=z==0||z==1;moving+=std::abs(x)>.01f||std::abs(y)>.01f;
  if(z<lo)lo=z;
  if(z>hi)hi=z;
 }
};
struct Tiles {
 Grid depth{};
 unsigned char input[c25::bytes]{};
 bool known=false,bgra=false;
 unsigned sampled=0,changed=0,expected=0,different=0,alpha=0,invalid=0;
 void compare(unsigned n,const float* result) noexcept {
  if(n>=probes||!known)return;
  auto p=input+(n/64)*c25::stride+(n%64)*4;
  unsigned code[8]{};
  for(unsigned j=0;j<4;++j){
   const float v=result[j];
   if(!(v>=0&&v<=65535)||v!=float(unsigned(v))){++invalid;return;}
   code[2*j]=unsigned(v)&255;code[2*j+1]=unsigned(v)>>8;
  }
  ++sampled;
  bool delta=false,want=false,bad=false;
  for(unsigned c=0;c<4;++c){
   const unsigned b=bgra&&c<3?2-c:c;
   bad|=code[c]!=p[b+256]||code[c+4]!=p[b];
   if(c<3){delta|=code[c]!=code[c+4];want|=p[b]!=p[b+256];}
  }
  changed+=delta;expected+=want;different+=bad;alpha+=code[3]!=code[7];
 }
};
struct Motion {
 unsigned compared=0,aboveHalf=0,bad=0;
 double sum=0,peak=0;
 void observe(float x,float y,float dx,float dy)noexcept{
  const double r=std::hypot(double(x)-dx,double(y)-dy);
  if(!std::isfinite(r)){++bad;return;}
  ++compared;aboveHalf+=r>0.5;sum+=r;if(r>peak)peak=r;
 }
};
struct Tail {
 // Disjoint blocks of 2048 real Host intervals, no allocation on frame path.
 static constexpr unsigned N=2048;
 unsigned samples[N]{},n=0,invalid=0,block=0,copy=0,omit=0;
 struct Report {double low1,low01;unsigned p95,p99,p999,maxUs;};
 Report summarize() noexcept{
  // Only the slowest 5% are needed in order. No full-block sort.
  constexpr unsigned start=(N*95+99)/100-1;
  std::nth_element(samples,samples+start,samples+N);
  std::sort(samples+start,samples+N);
  const auto tail=[&](unsigned divisor){
   const unsigned count=(N+divisor-1)/divisor;
   double sum=0;for(unsigned i=N-count;i<N;++i)sum+=samples[i];
   return count*1e6/sum;
  };
  return {tail(100),tail(1000),samples[(N*95+99)/100-1],samples[(N*99+99)/100-1],
          samples[(N*999+999)/1000-1],samples[N-1]};
 }
};
}
