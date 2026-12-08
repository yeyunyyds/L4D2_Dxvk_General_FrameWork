#include "semantic_interval.h"
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace ldgf::semantic;
using namespace ldgf::semantic::protection;
using namespace ldgf::semantic::interval;
static void check(bool ok,const char* msg){if(!ok){std::cerr<<msg<<'\n';std::exit(1);}}
int main(){
 const Key key{1,2,3}; const Extent extent{1920,1080};
 Capture c{key,{1,2,10,extent,1},{1,2,11,extent,1},20,30,5,5,1,1,true,true,true,true,Hud};
 const RGB black{0,0,0},white{1,1,1},hdr{4,0,0},near{0.000001f,0,0};
 check(eligible(key,extent,c),"exact pair");
 check(candidate(key,extent,c,black,white,0)==Hud,"visible change");
 check(candidate(key,extent,c,black,black,0)==0,"same color unknown");
 check(candidate(key,extent,c,black,near,.00001f)==0,"threshold");
 check(candidate(key,extent,c,black,hdr,0)==Hud,"HDR not clamped");
 auto bad=c;bad.afterSequence=20;check(!eligible(key,extent,bad),"order");
 bad=c;bad.after.id=10;check(!eligible(key,extent,bad),"aliased snapshot");
 bad=c;bad.after.generation=3;check(!eligible(key,extent,bad),"stale generation");
 bad=c;bad.key.frame=2;check(!eligible(key,extent,bad),"stale frame");
 bad=c;bad.afterTargetToken=6;check(!eligible(key,extent,bad),"target changed");
 bad=c;bad.afterColorEncoding=2;check(!eligible(key,extent,bad),"encoding changed");
 bad=c;bad.authoritativePhase=false;check(!eligible(key,extent,bad),"heuristic phase");
 bad=c;bad.onlyCategoryWrites=false;check(!eligible(key,extent,bad),"mixed postprocessing");
 bad=c;bad.pixelAligned=false;check(!eligible(key,extent,bad),"alignment");
 bad=c;bad.retained=false;check(!eligible(key,extent,bad),"retention");
 bad=c;bad.after.samples=4;check(!eligible(key,extent,bad),"MSAA");
 bad=c;bad.category=Dynamic;check(!eligible(key,extent,bad),"unsupported category");
 RGB nan{1,std::numeric_limits<float>::quiet_NaN(),0};
 check(!changed(black,nan,0)&&!changed(black,white,-1),"invalid sample");
 // Even a validated positive color difference must never clear protection.
 Evidence partial{key,{1,2,12,extent,1},true,true,true,true,Hud,0};
 auto p=plan(key,extent,{Mode::ReplaceVerified,All},partial);
 check(p.replace==0&&resolve(p,Hud,0)==Hud,"no negative inference");
 check(resolve(p,Dynamic,Hud)==(Dynamic|Hud),"category augmentation");
 std::cout<<"semantic isolated interval: passed\n";
}
