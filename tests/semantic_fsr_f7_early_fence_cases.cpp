// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_f7_early_fence_contract.h"
#include <cassert>
using namespace ldgf_f7_early_fence;
int main(){
 Source a{7,21,100,104,1920,1080,50,true,true,true};
 Source b{7,21,105,0,1920,1080,51,true,true,false};
 assert(assess(a,b,108)==Decision::EvidenceOnly);
 b.returnFenced=false;
 assert(assess(a,b,108)==Decision::Unfenced);
 b.returnFenced=true;b.copyFenced=false;
 assert(assess(a,b,108)==Decision::Unfenced);
 b.copyFenced=true;b.presentConfirmed=true;
 assert(assess(a,b,108)==Decision::WrongIdentity);
 b.presentConfirmed=false;b.presentUid=108;
 assert(assess(a,b,108)==Decision::WrongIdentity);
 b.presentUid=0;
 assert(assess(a,b,105)==Decision::WrongIdentity);
 assert(assess(a,b,104)==Decision::WrongIdentity);
 b.serial=53;
 assert(assess(a,b,108)==Decision::NotAdjacent);
 b.serial=51;b.epoch=22;
 assert(assess(a,b,108)==Decision::WrongGeneration);
 b.epoch=21;b.width=1280;
 assert(assess(a,b,108)==Decision::WrongExtent);
 b.width=1920;
 a.presentConfirmed=false;
 assert(assess(a,b,108)==Decision::WrongIdentity);
 a.presentConfirmed=true;
 a.returnFenced=false;
 assert(assess(a,b,108)==Decision::Unfenced);
 a.returnFenced=true;
 b.generation=0;
 assert(assess(a,b,108)==Decision::Missing);
 // A proof candidate is not a real native Submit authorization.
 b.generation=7;
 assert(assess(a,b,108)==Decision::EvidenceOnly);
 return 0;
}
