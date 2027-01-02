// SPDX-License-Identifier: MIT
#pragma once
#include <cmath>
#include <algorithm>
#include <cstdint>
namespace ldgf_depth {
// Row-major prevVP * inverse(curVP), column vectors. Source's convention is
// a candidate until native geometry/depth agreement has been measured.
inline bool transform(const float* now,const float* prev,float* out) {
 double a[4][8]{};
 for(unsigned i=0;i<4;++i){for(unsigned j=0;j<4;++j){if(!std::isfinite(now[4*i+j])||!std::isfinite(prev[4*i+j]))return false;a[i][j]=now[4*i+j];}a[i][4+i]=1;}
 for(unsigned c=0;c<4;++c){
  unsigned pivot=c;for(unsigned i=c+1;i<4;++i)if(std::abs(a[i][c])>std::abs(a[pivot][c]))pivot=i;
  if(std::abs(a[pivot][c])<1e-12)return false;
  for(unsigned j=0;j<8;++j)std::swap(a[c][j],a[pivot][j]);
  double d=a[c][c];for(unsigned j=0;j<8;++j)a[c][j]/=d;
  for(unsigned i=0;i<4;++i)if(i!=c){double f=a[i][c];for(unsigned j=0;j<8;++j)a[i][j]-=f*a[c][j];}
 }
 for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j){double x=0;for(unsigned k=0;k<4;++k)x+=double(prev[i*4+k])*a[k][4+j];if(!std::isfinite(x)||std::abs(x)>1e8)return false;out[4*i+j]=float(x);}
 return true;
}

// P = VP * inverse(V). Normalized projection comparison (translation/rotation
// of a rigid view cancels); reject FOV/aspect/near/far changes, not camera moves.
inline bool projectionCompatible(const float* nowVP,const float* nowV,const float* prevVP,const float* prevV,float& difference) {
 float a[16]{},b[16]{};
 difference=1e9f;
 if(!transform(nowV,nowVP,a)||!transform(prevV,prevVP,b))return false;
 float scaleA=0,scaleB=0;
 for(unsigned i=0;i<16;++i){scaleA=(std::max)(scaleA,std::abs(a[i]));scaleB=(std::max)(scaleB,std::abs(b[i]));}
 if(scaleA<1e-8f||scaleB<1e-8f)return false;
 difference=0;
 for(unsigned i=0;i<16;++i)difference=(std::max)(difference,std::abs(a[i]/scaleA-b[i]/scaleB));
 return difference<=0.002f;
}
}
