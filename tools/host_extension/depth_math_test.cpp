#include "depth_math.h"
#include <cmath>
int main(){
 float a[16]={2,0,0,3,0,2,0,0,0,0,1,0,0,0,0,1},b[16]={2,0,0,5,0,2,0,0,0,0,1,0,0,0,0,1},out[16]{};
 if(!ldgf_depth::transform(a,b,out))return 1;
 for(int i=0;i<16;++i){float want=i==3?2.f:(i%5==0?1.f:0.f);if(std::abs(out[i]-want)>1e-5f)return 2;}
 float va[16]={1,0,0,1.5f,0,1,0,0,0,0,1,0,0,0,0,1};
 float vb[16]={1,0,0,2.5f,0,1,0,0,0,0,1,0,0,0,0,1};
 float delta=0;if(!ldgf_depth::projectionCompatible(a,va,b,vb,delta))return 4;
 b[0]=1;if(ldgf_depth::projectionCompatible(a,va,b,vb,delta))return 5;
 a[0]=0;if(ldgf_depth::transform(a,b,out))return 3;
 return 0;
}
