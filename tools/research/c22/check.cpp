// SPDX-License-Identifier: MIT
#include "../../f7_stage/c22_budget.h"
#include "../../host_extension/fsr_f7_continuous_source.h"
#include <cstdio>
using namespace ldgf_f7_continuous;
#include "../../host_extension/c23_startup.h"
int main(){
 for(unsigned mask=0;mask<128;mask++){
  c23::Startup a;
  a.before(2,1,30137,!(mask&1));a.ledger=!(mask&2);
  if(a.finish(mask&4?3:2,mask&8?1:2,mask&16?30138:30137,!(mask&32),!(mask&64))!=(mask==0))return 20;
  if(a.finish(2,2,30137,true,true))return 21;
 }
 c23::Startup nested;
 nested.before(2,1,1,true);nested.before(2,2,2,true);nested.ledger=true;
 if(nested.finish(2,3,2,true,true))return 22;
 if(!c23::select(0,2,2,false)||c23::select(0,3,2,false)||!c23::select(1,3,2,true)||c23::select(32,1,0,false))return 23;

 c22::Budget budget{};
 if(budget.open(0,1)||budget.open(1,0))return 1;
 for(unsigned s=1;s<=4096;++s){
  unsigned hits=0;
  for(unsigned i=1;i<=1000;++i){
   bool hit=budget.open(1,s)&&budget.take();
   if(hit!=(i==1||(s%128==0&&(i==8||i==32||i==128))))return 2;
   hits+=hit;
  }
  if(hits!=(s%128==0?4u:1u))return 3;
 }
 if(!budget.open(2,1)||!budget.take())return 4;
 ldgf_bridge::F7StageWitness f{};
 f.epoch=1;f.thread=9;f.serial=1;f.width=1920;f.height=1200;
 ldgf_bridge::F7PreHudWitness w{};
 w.epoch=1;w.thread=9;w.serial=1;w.width=1920;w.height=1200;w.format=21;w.drawKind=2;
 Gate g;
 if(g.offer(2,100,f)!=Result::Accepted)return 5;
 unsigned stage=0;
 if(g.preHudCandidate(1,101,w)||g.preHudCandidate(2,100,w))return 6;
 ++w.serial;if(g.preHudCandidate(2,101,w))return 7;--w.serial;
 if(!g.preHudCandidate(2,101,w,&stage)||stage!=100)return 8;
 if(g.discardDifferentTarget(1,100,101)||g.discardDifferentTarget(2,99,101)||g.discardDifferentTarget(2,100,102))return 9;
 if(!g.discardDifferentTarget(2,100,101)||g.preHudCandidate(2,101,w))return 10;
 if(!g.preHudCandidate(2,102,w)||g.preHudCandidate(2,103,w)||!g.before(2,104))return 11;
 if(g.discardDifferentTarget(2,100,102)||g.preHudCandidate(2,105,w))return 12;
 auto rec=g.after(2,104,true,1000000);
 if(rec.preHudCandidateUid!=102||rec.generatedPresent||rec.preHudVerified)return 13;
 Gate b;
 if(b.offer(2,100,f)!=Result::Accepted)return 14;
 for(unsigned u=101;u<=104;++u)
  if(!b.preHudCandidate(2,u,w)||!b.discardDifferentTarget(2,100,u))return 15;
 if(b.preHudCandidate(2,105,w)||!b.before(2,106)||b.after(2,106,true,1000000).preHudCandidate)return 16;
 puts("C23 startup, delayed selection, budget, stale/retry, exact source, sealed winner, all rejected and cutoff controls passed");
}
