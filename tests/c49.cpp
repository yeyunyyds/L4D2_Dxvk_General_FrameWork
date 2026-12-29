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
 std::puts("C49_GUARDS_PASS");
}
