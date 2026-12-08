#include "semantic_protection.h"
#include <cstdlib>
#include <iostream>
using namespace ldgf::semantic;
using namespace ldgf::semantic::protection;
static void check(bool b,const char* what){if(!b){std::cerr<<what<<'\n';std::exit(1);}}
int main(){
 const Key k{1,2,3};const Extent size{1920,1080};
 const Evidence good{k,{1,2,99,size,1},true,true,true,true,All,All};
 Policy cfg{};check(resolve(plan(k,size,cfg,good),All,0)==All,"default legacy");
 cfg.mode=Mode::Augment;
 check(resolve(plan(k,size,cfg,good),Hud,Dynamic)==(Hud|Dynamic),"augment retains legacy");
 cfg.mode=Mode::ReplaceVerified;
 auto partial=good;partial.completeCategories=Hud;
 check(resolve(plan(k,size,cfg,partial),All,0)==(Viewmodel|Body|Dynamic),"complete HUD only may clear");
 check(resolve(plan(k,size,cfg,partial),All,Hud)==All,"overlapping positive preserved");
 check(resolve(plan(k,size,cfg,partial),0,Body)==Body,"partial positive accepted");
 auto p=plan(k,size,cfg,good);
 check(resolve(p,All,0)==0&&resolve(p,0,All)==All,"complete substitution");
 auto bad=good;bad.key.frame--;
 check(resolve(plan(k,size,cfg,bad),All,0)==All,"stale frame");
 bad=good;bad.mask.generation--;
 check(resolve(plan(k,size,cfg,bad),All,0)==All,"stale generation");
 bad=good;bad.mask.extent={1280,720};
 check(resolve(plan(k,size,cfg,bad),All,0)==All,"extent");
 bad=good;bad.mask.samples=4;
 check(resolve(plan(k,size,cfg,bad),All,0)==All,"samples");
 bad=good;bad.mask.id=0;
 check(resolve(plan(k,size,cfg,bad),All,0)==All,"no retained resource ID");
 bad=good;bad.orderedBoundary=false;
 check(resolve(plan(k,size,cfg,bad),All,0)==All,"unknown phase");
 bad=good;bad.visibleCoverage=false;
 check(resolve(plan(k,size,cfg,bad),All,0)==All,"candidate silhouette");
 bad=good;bad.retained=false;
 check(resolve(plan(k,size,cfg,bad),All,0)==All,"unready resource");
 bad=good;bad.pixelAligned=false;
 check(resolve(plan(k,size,cfg,bad),All,0)==All,"misalignment");
 bad=good;bad.positiveCategories=Hud;
 check(resolve(plan(k,size,cfg,bad),All,0)==All,"contradictory categories");
 bad=good;bad.positiveCategories=uint8_t(All|16);
 check(resolve(plan(k,size,cfg,bad),All,0)==All,"unknown bit");
 // Exhaustive valid per-category truth table, including disabled settings.
 for(unsigned enabled=0;enabled<=All;++enabled)for(unsigned pos=0;pos<=All;++pos)
 for(unsigned complete=0;complete<=All;++complete){
  if(complete&~pos)continue;
  auto e=good;e.positiveCategories=uint8_t(pos);e.completeCategories=uint8_t(complete);
  cfg.enabled=uint8_t(enabled);
  for(auto mode:{Mode::Legacy,Mode::Augment,Mode::ReplaceVerified}){
   cfg.mode=mode;auto decision=plan(k,size,cfg,e);
   for(unsigned l=0;l<=All;++l)for(unsigned s=0;s<=All;++s){
    unsigned expected=0;
    for(unsigned bit=1;bit<=Dynamic;bit*=2){
     if(!(enabled&bit))continue;
     const bool replacement=mode==Mode::ReplaceVerified&&(complete&bit);
     const bool keep=(l&bit)&&!replacement;
     const bool add=mode!=Mode::Legacy&&(pos&bit)&&(s&bit);
     if(keep||add)expected|=bit;
    }
    check(resolve(decision,uint8_t(l),uint8_t(s))==expected,"truth table");
   }
  }
 }
 std::cout<<"semantic protection policy: passed\n";
}
