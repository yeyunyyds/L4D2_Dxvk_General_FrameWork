#include "../integration/host_extension/diagnostic_wire.h"
#include <cassert>
#include <cstring>
int main(){
 using namespace ldgf_bridge;
 NearPhase a{};
 a.phase=NearBefore;a.view=16;a.generation=2;
 a.width=1920;a.height=1080;a.format=97;
 a.renderUid=41;a.commandUid=61;a.producer=17;
 NearPhase p{};
 assert(nearPhase(&a,sizeof(a),p));
 assert(p.view==16&&p.phase==NearBefore);
 a.phase=NearAfter;
 assert(nearPhase(&a,sizeof(a),p));
 assert(!nearPhase(&a,sizeof(a)-1,p));
 a.version=0;assert(!nearPhase(&a,sizeof(a),p));
 a.version=NearPhaseVersion;a.producer=0;
 assert(!nearPhase(&a,sizeof(a),p));
 a.producer=17;a.format=44;
 assert(!nearPhase(&a,sizeof(a),p));
 a.format=97;a.reserved=1;
 assert(!nearPhase(&a,sizeof(a),p));
 a.reserved=0;a.phase=99;
 assert(!nearPhase(&a,sizeof(a),p));
 return 0;
}
