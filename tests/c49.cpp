// SPDX-License-Identifier: MIT
#include "../tools/host_extension/c49_gate.h"
#include <cassert>
#include <cstring>
struct Input { unsigned serial,generation,sourceEpoch; };
struct Pair { Input previous,current; };
struct Item {
 Pair sources{{20,1,2},{21,1,2}};
 bool active=true,copying=false,wantClone43=false,cloneQueuedBeforePresent=false;
 unsigned outputSlot=2;
};
struct Output {
 unsigned currentSerial=21,previousSerial=20,generation=1,epoch=2,slot=2;
 bool fenceComplete=true,currentDepth=true,previousDepth=true,motion=true;
};
int main(){
 Item i{};Output o{};
 auto ready=[&](){return c49::matches(i,o,1,2,22);};
 assert(ready());
 i.copying=true;assert(!ready());i={};
 i.wantClone43=true;assert(!ready());i={};
 i.cloneQueuedBeforePresent=true;assert(!ready());i={};
 i.sources.current.generation++;assert(!ready());i={};
 i.sources.previous.sourceEpoch++;assert(!ready());i={};
 i.active=false;assert(!ready());i={};
 o.fenceComplete=false;assert(!ready());o={};
 o.motion=false;assert(!ready());o={};
 ++o.slot;assert(!ready());o={};
 ++o.previousSerial;assert(!ready());o={};
 assert(!c49::matches(i,o,1,2,21));
 c49::Flow f{};
 for(unsigned k=1;k<512;k++)if(f.reserve(k))assert(k==2+16*(f.attempts-1));
 assert(f.attempts==8&&!f.reserve(10));
 FILE* log=std::tmpfile();assert(log);
 f.generation=1;f.serial=9;f.epoch=2;f.last=10;f.arrival=80010;f.captured=80050;
 f.trace(log,1,6,80080,80980,81000,true);
 f.trace(log,1,7,170000,171000,171030,true);
 std::rewind(log);
 char row[512];
 assert(std::fgets(row,512,log)&&std::strstr(row,"linked=1 total_us=80990 to_stage_us=80000 capture_us=40 to_before_us=30 present_us=900 after_us=20"));
 assert(std::fgets(row,512,log)&&std::strstr(row,"linked=0"));
 std::fclose(log);
 c50::enabled=true;
 c49::Flow trace{};
 FILE* test=std::tmpfile();assert(test);
 trace.last=1;
 for(int n=1;n<=110;n++)trace.trace(test,2,n,0,0,n*70000+1,true);
 trace.generation=2;trace.serial=7;trace.epoch=3;trace.arrival=trace.last+97000;trace.captured=trace.arrival+50;
 trace.trace(test,2,300,trace.captured+20,trace.captured+100,trace.captured+200,true);
 assert(trace.linked==1&&trace.unlinked==110&&trace.spikes==111);
 std::rewind(test);
 int lines=0;
 while(std::fgets(row,512,test))if(++lines==5)assert(std::strstr(row,"serial=7 uid=300 linked=1"));
 assert(lines==5);std::fclose(test);
 for(unsigned j=1;j<=10000;j++)if(trace.reserve(j))assert(c50::sample(j)&&!trace.reserve(j));
 assert(trace.attempts==8);
 assert(c50::spare(3,1,3,true,false,false));
 assert(!c50::spare(3,4,3,true,false,false)&&!c50::spare(3,1,3,true,true,false));
 assert(!c50::spare(3,1,3,false,false,false)&&!c50::spare(3,1,2,true,false,false));
 c49::Flow cost{};cost.epoch=1;cost.generation=2;cost.last=1;
 auto* temp=std::tmpfile();assert(temp);
 for(unsigned j=1;j<=256;j++){
  cost.serial=j;cost.arrival=cost.last+(j==150?20000:3000);cost.captured=cost.arrival+200;
  cost.trace(temp,2,j,cost.captured+500,cost.captured+600,cost.captured+700,true);
 }
 std::rewind(temp);
 assert(std::fgets(row,512,temp)&&std::strstr(row,"over10=1 over16=1 capture_over1=0")&&
    std::strstr(row,"sum_capture=51200")&&std::strstr(row,"peak_us=20900 peak_stage=20000"));
 std::fclose(temp);
 std::puts("C49_GUARDS_PASS");
}
