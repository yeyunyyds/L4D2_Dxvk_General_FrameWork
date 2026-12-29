// SPDX-License-Identifier: MIT
#pragma once
#include <cmath>
#include <cstring>
#include "c25_regions.h"
namespace c50 {
struct Deltas {
 unsigned first=0,tail=0,both=0,undone=0,alpha=0;
 void observe(const unsigned char* pair,const unsigned char* mid)noexcept{
  for(unsigned i=0;i<c25::count*64;i++){
   const auto* end=pair+(i/64)*c25::stride+4*(i%64);
   const auto* start=end+256;
   const auto* post=mid+4*i;
   const bool a=std::memcmp(start,post,3)!=0,b=std::memcmp(post,end,3)!=0;
   first+=a;tail+=b;both+=a&&b;undone+=a&&b&&!std::memcmp(start,end,3);
   alpha+=start[3]!=post[3];
  }
 }
};
// Reference for rigid camera motion only. The shader's previous-depth test
// can also reject projected pixels. A missing vector is never counted as a hit.
struct Rigid {
 unsigned scene=0,projected=0,expected=0,matched=0,zero=0,unexpected=0;
 void check(const float (&rows)[16],unsigned w,unsigned h,const float* grid)noexcept{
  for(unsigned i=0;i<c25::count*64;i++){
   auto p=grid+4*i;
   if(!(p[0]>=0&&p[0]<.999999f)||p[3]!=1)continue;
   ++scene;
   const double x=c25::origin(w,i/64,0)+i%8+.5;
   const double y=c25::origin(h,i/64,1)+(i/8)%8+.5;
   const auto row=[&](unsigned k){
    auto m=rows+4*k;
    return m[0]*(2*x/w-1)+m[1]*(1-2*y/h)+double(m[2])*p[0]+m[3];
   };
   const double d=row(3);
   if(!(d>1e-8&&row(2)>=0&&row(2)<=d))continue;
   const double u=(row(0)/d+1)*.5*w,v=(1-row(1)/d)*.5*h;
   if(!(u>=0&&u<w&&v>=0&&v<h))continue;
   ++projected;
   const bool moving=std::abs(p[1])>.01||std::abs(p[2])>.01;
   if(std::hypot(u-x,v-y)<.5){unexpected+=std::hypot(p[1],p[2])>1;continue;}
   ++expected;
   if(!moving)++zero;
   else if(std::hypot(u-x-p[1],v-y-p[2])<=.25)++matched;
   else ++unexpected;
  }
 }
};
}
