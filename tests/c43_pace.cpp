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
 std::fclose(file);std::puts("C43_ABBA_PASS");
}
