#include "motion_reference.h"
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace ldgf::semantic;
using namespace ldgf::semantic::motion;
static void check(bool ok,const char* why){if(!ok){std::cerr<<why<<'\n';std::exit(1);}}
static bool near(double a,double b){return std::abs(a-b)<1e-4;}
static Affine translate(float x,float y,float z){return {1,0,0,x,0,1,0,y,0,0,1,z};}
int main(){
  Matrix vp{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
  check(invertible(vp),"identity matrix");
  Matrix singular=vp;singular[15]=0;check(!invertible(singular),"singular matrix");
  Matrix nan=vp;nan[0]=std::numeric_limits<float>::quiet_NaN();check(!invertible(nan),"non-finite matrix");
  auto v=velocity(vp,vp,{0,0,.5},{0,0,.5},1920,1080);
  check(v.valid&&near(v.x,0)&&near(v.y,0),"static");
  v=rigid(vp,vp,translate(.5f,.5f,0),translate(0,0,0),{0,0,.5},1920,1080);
  check(v.valid&&near(v.x,-480)&&near(v.y,270),"rigid signed pixel motion");
  auto previous=vp;previous[3]=.25f;
  v=velocity(vp,previous,{0,0,.5},{0,0,.5},1920,1080);
  check(v.valid&&near(v.x,240)&&near(v.y,0),"camera only");
  Affine old[2]={translate(0,0,0),translate(0,0,0)};
  Affine now[2]={translate(.5f,0,0),translate(0,.5f,0)};
  Vertex p{{0,0,.5},{0,1,0,0},{.25f,.75f,0,0}};
  v=skinned(vp,vp,p,now,old,2,1920,1080);
  check(v.valid&&near(v.x,-120)&&near(v.y,202.5),"weighted skinning");
  p.bone[1]=2;check(!skinned(vp,vp,p,now,old,2,1920,1080).valid,"bad bone");
  p.bone[1]=1;p.weight[1]=.2f;check(!skinned(vp,vp,p,now,old,2,1920,1080).valid,"bad weights");
  p.weight[1]=.75f;check(!skinned(vp,vp,p,now,nullptr,2,1920,1080).valid,"missing history");
  check(!velocity(vp,vp,{0,0,.5},{2,0,.5},1920,1080).valid,"offscreen history");
  check(!velocity(vp,vp,{0,0,-.5},{0,0,.5},1920,1080).valid,"near plane");
  Matrix perspective{1,0,0,0,0,1,0,0,0,0,1,-.1f,0,0,1,0};
  v=velocity(perspective,perspective,{.5,0,2},{.5,0,1},1920,1080);
  check(v.valid&&near(v.x,240),"perspective divide");
  check(!velocity(perspective,perspective,{0,0,-1},{0,0,1},1920,1080).valid,"behind camera");
  std::cout<<"portable motion reference: passed\n";
}
