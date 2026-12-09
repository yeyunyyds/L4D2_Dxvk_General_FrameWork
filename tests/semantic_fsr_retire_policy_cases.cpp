#include "../tools/host_extension/fsr_retire_policy.h"
#include <cassert>
using namespace ldgf_fsr_retire;
int main(){
 Pending p{};
 assert(!quarantine(p));
 p.converter=true;assert(quarantine(p));p.converter=false;
 p.sceneCurrent=true;assert(quarantine(p));p.sceneCurrent=false;
 p.scenePrevious=true;assert(quarantine(p));p.scenePrevious=false;
 p.presentCurrent=true;assert(quarantine(p));p.presentCurrent=false;
 p.presentPrevious=true;assert(quarantine(p));p.presentPrevious=false;
 assert(!quarantine(p));
 return 0;
}
