#include "pose_history.h"
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace ldgf::semantic;
using namespace ldgf::semantic::pose;
static void check(bool x,const char* m){if(!x){std::cerr<<m<<'\n';std::exit(1);}}
static Affine poseAt(float x){return {1,0,0,x,0,1,0,0,0,0,1,0};}
int main(){
  History h(8,16);Key k{1,1,1};Identity id{3,1,4,1,5,1,0,0,0};
  auto a=poseAt(1);check(h.begin(k),"begin");
  check(h.capture(k,id,&a,1)==Result::Accepted,"capture");
  check(h.capture(k,id,&a,1)==Result::Duplicate,"duplicate");
  a[3]=9;check(h.seal(k),"seal");check(!h.pair(k,id),"first no history");
  check(h.finish(k,true),"commit");
  k.frame++;check(h.begin(k),"second begin");a=poseAt(2);
  check(h.capture(k,id,&a,1)==Result::Accepted,"second capture");
  check(!h.pair(k,id),"unsealed");check(h.seal(k),"second seal");
  auto p=h.pair(k,id);check(p&&p.previous[0][3]==1&&p.current[0][3]==2,"owned pair");
  check(h.finish(k,true),"commit pair");
  k.frame++;auto changed=id;changed.lod=1;
  check(h.begin(k),"lod begin");check(h.capture(k,changed,&a,1)==Result::Accepted,"lod capture");
  h.seal(k);check(!h.pair(k,changed),"lod mismatch");h.finish(k,true);
  k.frame++;check(h.begin(k),"conflict begin");
  check(h.capture(k,changed,&a,1)==Result::Accepted,"capture conflicting");
  a[3]=3;check(h.capture(k,changed,&a,1)==Result::Conflict,"conflict");
  h.seal(k);check(!h.pair(k,changed),"conflict pair");h.finish(k,true);
  k.frame++;check(h.begin(k),"after conflict");
  h.capture(k,changed,&a,1);h.seal(k);check(!h.pair(k,changed),"prior conflict");h.finish(k,true);
  k.frame+=2;check(h.begin(k),"gap");h.capture(k,changed,&a,1);h.seal(k);
  check(!h.pair(k,changed),"gap pair");h.finish(k,true);
  k.frame++;check(h.begin(k),"invalid begin");a[0]=std::numeric_limits<float>::quiet_NaN();
  check(h.capture(k,changed,&a,1)==Result::Invalid,"nan");check(!h.seal(k),"invalid seal");
  check(!h.finish(k,true),"invalid commit");
  k.frame++;a=poseAt(4);check(h.begin(k),"recovery");h.capture(k,id,&a,1);h.seal(k);
  check(!h.pair(k,id),"invalid history discarded");h.finish(k,true);
  k.frame++;check(h.begin(k),"failure");h.capture(k,id,&a,1);h.seal(k);
  check(bool(h.pair(k,id)),"before failed present");check(!h.finish(k,false),"failed present");
  k.frame++;check(h.begin(k),"post failure");h.capture(k,id,&a,1);h.seal(k);
  check(!h.pair(k,id),"failed history");h.finish(k,true);
  check(!h.begin(k),"duplicate frame");k.generation++;k.frame=1;check(h.begin(k),"generation");
  h.capture(k,id,&a,1);h.seal(k);check(!h.pair(k,id),"generation history");h.finish(k,true);
  History small(2,1);check(small.begin(k),"small");check(small.capture(k,id,&a,1)==Result::Accepted,"small first");
  auto other=id;other.instance++;check(small.capture(k,other,&a,1)==Result::Full,"bounded palette");
  check(!small.seal(k)&&!small.finish(k,true),"overflow fallback");
  h.reset();k={1,3,1};check(h.begin(k),"reset");h.capture(k,id,&a,1);h.seal(k);h.finish(k,true);
  for(uint64_t f=2;f<=10001;++f){k.frame=f;check(h.begin(k),"stress begin");h.capture(k,id,&a,1);h.seal(k);
    check(bool(h.pair(k,id)),"stress pair");check(h.finish(k,true),"stress commit");}
  std::cout<<"bounded pose history: passed\n";
}
