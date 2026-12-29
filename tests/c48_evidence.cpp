// SPDX-License-Identifier: MIT
#include "../tools/host_extension/c43_pace.h"
#include <cassert>
#include <cstdio>
#include <cstring>
int main(){
 assert(!c48::enabled&&!c48::fits(10,10)&&c48::fits(1920,1080));
 c48::Tiles t{};
 float result[]={513,1027,1541,2055};
 t.compare(0,result);assert(!t.sampled);
 t.known=true;
 for(unsigned i=0;i<4;i++){t.input[256+i]=i+1;t.input[i]=i+5;}
 t.compare(0,result);assert(t.sampled==1&&t.changed==1&&t.expected==1&&!t.different&&t.alpha==1);
 t.bgra=true;t.compare(0,result);assert(t.different==1);
 result[0]=-1;t.compare(0,result);assert(t.invalid==1&&t.sampled==2);
 c48::Grid grid{};
 float data[]={1,0,0,1};
 grid.observe(data);data[0]=.25f;data[2]=.1f;grid.observe(data);
 data[0]=NAN;grid.observe(data);data[0]=.5f;data[1]=INFINITY;grid.observe(data);
 assert(grid.valid==2&&grid.boundary==1&&grid.lo==.25f&&grid.hi==1&&grid.moving==1&&grid.invalid==2);
 c48::Motion m{};m.observe(1,1,1,1);m.observe(1,1,1,2);m.observe(NAN,0,1,2);
 assert(m.bad==1&&m.compared==2&&m.aboveHalf==1&&m.peak==1);
 c48::Tail tail{};
 for(unsigned i=0;i<tail.N;i++)tail.samples[i]=i<3?20000:5000;
 auto r=tail.summarize();
 assert(r.p99==5000&&r.p999==20000&&r.low01==50&&r.low1==140);
 c43::Pace p;
 c43::enabled=c43::bounded44=c46::enabled=c48::enabled=true;
 FILE* f=std::tmpfile();assert(f);
 long long now=100;unsigned serial=0;
 auto tick=[&]{
  ++serial;p.source();p.begin=now+100;p.after44=now+4900;now+=5000;
  if(p.capture(0,serial))++p.colors;else ++p.omitted;
  p.finish(now,true,7,f);
 };
 for(unsigned i=0;i<160+512;i++)tick();
 for(unsigned w=1;w<=4;++w){
  assert(p.measuring()&&p.colorWindow==w);
  for(unsigned i=0;i<416;++i){
   assert(p.capture(0,serial+1)==(w==1||w==4));tick();
  }
 }
 assert(!p.capture(0,2048)&&!p.measuring()&&p.tail.block==1);
 std::rewind(f);char row[1024]{};unsigned clean=0,tails=0;
 while(std::fgets(row,sizeof(row),f)){
  if(std::strstr(row,"LDGF_C48_ABBA")&&std::strstr(row,"clean_counts=1"))++clean;
  if(std::strstr(row,"low1_fps=200.00 low01_fps=200.00"))++tails;
 }
 std::fclose(f);assert(clean==4&&tails==1);
 std::puts("C48_PIXELS_MOTION_ABBA_TAIL_PASS");
}
