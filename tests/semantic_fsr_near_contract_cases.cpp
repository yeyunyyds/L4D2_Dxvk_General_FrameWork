#include "../tools/host_extension/fsr_near_contract.h"
#include <cassert>
using namespace ldgf_fsr_near;
static Marker m(uint32_t phase,uint64_t uid,uint64_t cmd) {
 Marker x{};x.phase=phase;x.generation=2;x.view=12;
 x.width=1920;x.height=1080;x.format=97;
 x.renderUid=uid;x.commandUid=cmd;x.producer=7;
 return x;
}
int main(){
 Gate gate;
 assert(gate.observe(m(1,30,90))==Status::Before);
 assert(gate.observe(m(2,31,91))==Status::Pair);
 assert(gate.finished());
 assert(gate.observe(m(1,32,92))==Status::Reject);
 gate.reset();
 assert(gate.observe(m(2,31,91))==Status::Reject);
 gate.reset();
 assert(gate.observe(m(1,30,90))==Status::Before);
 assert(gate.observe(m(1,31,91))==Status::Reject);
 gate.reset();
 assert(gate.observe(m(1,30,90))==Status::Before);
 assert(gate.observe(m(2,30,91))==Status::Reject);
 gate.reset();
 assert(gate.observe(m(1,30,90))==Status::Before);
 auto different=m(2,31,91);different.producer=9;
 assert(gate.observe(different)==Status::Reject);
 gate.reset();
 assert(gate.observe(m(1,30,90))==Status::Before);
 different=m(2,31,91);different.view=13;
 assert(gate.observe(different)==Status::Reject);
 gate.reset();
 auto wrong=m(1,30,90);wrong.format=44;
 assert(gate.observe(wrong)==Status::Reject);
 gate.reset();
 wrong=m(1,30,90);wrong.generation=0;
 assert(gate.observe(wrong)==Status::Reject);
 gate.reset();
 wrong=m(1,30,90);wrong.width=5000;
 assert(gate.observe(wrong)==Status::Reject);
 gate.reset();
 assert(gate.observe(m(1,30,90))==Status::Before);
 different=m(2,31,91);different.generation=3;
 assert(gate.observe(different)==Status::Reject);
 VerifiedPair proof{};
 assert(!proof.eligible());
 proof.markerSequence=proof.independentImages=proof.gpuFenceComplete=
   proof.matchingFrame=true;
 assert(!proof.eligible()); // producer evidence cannot be inferred from a marker
 proof.producerAuthenticated=true;assert(proof.eligible());
 return 0;
}
