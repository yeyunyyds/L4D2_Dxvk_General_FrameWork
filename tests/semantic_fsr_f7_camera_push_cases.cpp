// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_f7_camera_push_contract.h"
#include <cassert>
#include <cmath>
#include <limits>
using namespace ldgf_f7_camera_push;
using Matrix=std::array<float,16>;
static Matrix multiply(const Matrix& a,const Matrix& b){
 Matrix out{};
 for(unsigned r=0;r<4;++r)for(unsigned c=0;c<4;++c)
  for(unsigned k=0;k<4;++k)out[r*4+c]+=a[r*4+k]*b[k*4+c];
 return out;
}
int main(){
 const Matrix perspective={1,0,0,0, 0,1,0,0, 0,0,1,1, 0,0,-1,0};
 const Matrix oldView={1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
 const Matrix nowView={1,0,0,-0.25f, 0,1,0,0, 0,0,1,0, 0,0,0,1};
 Frame a{},b{};
 a.generation=b.generation=3;a.epoch=b.epoch=12;
 a.serial=20;b.serial=21;
 a.presented=b.presented=true;
 a.cameraCandidate=b.cameraCandidate=true;
 a.worldToView=oldView;b.worldToView=nowView;
 a.worldToScreen=multiply(perspective,oldView);
 b.worldToScreen=multiply(perspective,nowView);
 float rows[16]{};
 assert(prepare(a,b,rows));
 assert(std::abs(rows[3])>0.01f);
 b.presented=false;
 assert(!prepare(a,b,rows)); // historical post-Present contract
 assert(prepare(a,b,rows,true)); // explicit private-only early admission
 assert(std::abs(rows[3])>0.01f);
 b.cameraCandidate=false;
 assert(!prepare(a,b,rows,true));
 b.cameraCandidate=true;
 assert(prepare(a,b,rows,true));
 for(float value:rows)assert(value==0.0f);
 b.presented=true;b.serial=23;assert(!prepare(a,b,rows));
 b.serial=21;b.generation=4;assert(!prepare(a,b,rows));
 b.generation=3;b.epoch=11;assert(!prepare(a,b,rows));
 b.epoch=12;b.cameraCandidate=false;assert(!prepare(a,b,rows));
 b.cameraCandidate=true;b.worldToScreen[0]*=1.2f;
 assert(!prepare(a,b,rows)); // projection/FOV change invalidates history
 b.worldToScreen=multiply(perspective,nowView);
 b.worldToScreen[0]=std::numeric_limits<float>::quiet_NaN();
 assert(!prepare(a,b,rows));
 b.worldToScreen={};assert(!prepare(a,b,rows)); // singular clip
 b.worldToScreen=multiply(perspective,nowView);
 assert(prepare(a,b,rows));
 return 0;
}
