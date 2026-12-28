// SPDX-License-Identifier: MIT
#pragma once
#include "c25_regions.h"
#include <cmath>
namespace c41 {
// Sample short runs only. Never bridge an epoch, missing serial or changed extent.
constexpr bool sample(std::uint64_t serial) noexcept {
 return serial&&(serial<=8||serial%128<5);
}
struct Result {
 unsigned changed=0, weak=0, rejected=0, predicted=0, partial=0, failed=0;
 bool tested=false;
};
// In stored RGB codes, fit final=t*source+offset from frames A and B.
// C never contributes to the fit. A matching local effect is not HUD proof.
inline Result check(const c26::Frame& a,const c26::Frame& b,const c26::Frame& c) noexcept{
 Result r{};
 if(!c26::adjacent(a,b)||!c26::adjacent(b,c))return r;
 r.tested=true;
 for(unsigned k=0;k<c25::count;k++)for(unsigned p=0;p<64;p++){
  const auto i=k*c25::stride+4*p;
  double xx=0,xy=0;
  bool changed=false;
  for(unsigned j=i;j<i+3;j++){
   const int x=int(b.data[j+256])-a.data[j+256],y=int(b.data[j])-a.data[j];
   xx+=x*x;xy+=x*y;
   changed|=a.data[j]!=a.data[j+256]||b.data[j]!=b.data[j+256]||c.data[j]!=c.data[j+256];
  }
  if(!changed)continue;
  ++r.changed;
  if(xx<1024){++r.weak;continue;}
  const double t=xy/xx;
  bool valid=t>=0&&t<=1,hit=true;
  for(unsigned j=i;j<i+3;j++){
   const double u=a.data[j]-t*a.data[j+256],v=b.data[j]-t*b.data[j+256];
   const double offset=(u+v)*0.5;
   valid&=std::abs(u-v)<=4&&offset>=-2&&offset<=255*(1-t)+2;
   hit&=std::abs(c.data[j]-t*c.data[j+256]-offset)<=4;
  }
  if(!valid)++r.rejected;
  else if(!hit)++r.failed;
  else {++r.predicted;if(t>0.05&&t<0.95)++r.partial;}
 }
 return r;
}
struct History {
 c26::Frame first{},last{};
 Result push(const c26::Frame& next,bool local) noexcept {
  if(!local){first.serial=last.serial=0;return {};}
  auto r=check(first,last,next);
  if(c26::adjacent(last,next))first=last;else first.serial=0;
  last=next;return r;
 }
};
}
