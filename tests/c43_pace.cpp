// SPDX-License-Identifier: MIT
#include "../tools/host_extension/c43_pace.h"
#include <cassert>
#include <cstring>
int main(){
 c43::Pace p; c43::enabled=true;
 auto file=std::tmpfile();assert(file);
 long long clock=100;
 auto tick=[&](int us,bool valid=true){
  clock+=us;p.begin=clock-100;p.source();p.finish(clock,valid,2,file);
 };
 for(int i=0;i<160;++i)tick(5000);
 for(unsigned k=1;k<=5;++k){
  assert(p.phase==k&&p.allow()==(k==1||k==4));
  for(int i=0;i<32;++i)tick(90000);
  tick(100,false);tick(5000);
  for(int i=0;i<384;++i)tick(i>=380?12500:5000);
 }
 assert(!p.allow());c43::enabled=false;assert(p.allow());
 std::rewind(file);char row[1024]{};
 for(int k=0;k<5;++k){
  assert(std::fgets(row,sizeof(row),file));
  assert(std::strstr(row,"samples=384 invalid=2")&&std::strstr(row,"low4_fps=80.00")&&
    std::strstr(row,"p50_us=5000 p95_us=5000 p99_us=12500 max_us=12500 present_span_p99_us=100 jump2ms=1 over10ms=4 streak=4"));
 }
 c43::enabled=c43::bounded44=true;p={};
 for(int i=0;i<160;++i)tick(5000);
 assert(!p.allow());
 for(int i=0;i<32;++i)tick(5000);
 for(int i=0;i<384;++i){int us=i==60?75000:5000;p.after44=clock+us-50;tick(us);}
 assert(!p.allow()&&p.phase==5);
 std::rewind(file);bool found=false;
 while(std::fgets(row,sizeof(row),file))if(std::strstr(row,"total_us=75000 outside_us=74900 before_to_after_us=50 after_work_us=50 prior_us=5000 next_us=5000"))found=true;
 assert(found);
 std::fclose(file);std::puts("C43_ABBA_PASS");
}
