#include "../integration/host_extension/studio_draw_wire.h"
#include <cassert>
using namespace ldgf_bridge;
int main() {
 StudioDraw candidate{};
 candidate.view=101;candidate.kind=0;
 candidate.refEHandle=(17u<<12)|42u;
 candidate.checksum=0x1234;candidate.bones=3;candidate.callerRva=0x6a35d;
 candidate.handleStatus=6;candidate.clientClass=9;
 std::memcpy(candidate.modelName,"models/infected/hunter.mdl",27);
 StudioDraw parsed{};
 assert(studioDraw(&candidate,sizeof(candidate),parsed));
 assert(studioDraw(&candidate,sizeof(candidate),candidate)); // alias-safe
 assert(!studioDraw(&candidate,sizeof(candidate)-1,parsed));
 assert(parsed.view==0);
 candidate.version=StudioDrawVersion;
 assert(studioDraw(&candidate,sizeof(candidate),parsed));
 Pose pose{};
 pose.h.version=VerifiedPoseVersion;pose.h.view=101;pose.h.kind=0;
 pose.h.identity=candidate.refEHandle;pose.h.checksum=candidate.checksum;
 pose.h.bones=3;
 std::memcpy(pose.h.modelName,candidate.modelName,64);
 assert(drawMatchesPose(candidate,pose));
 auto wrongName=pose;wrongName.h.modelName[5]^=1;
 assert(!drawMatchesPose(candidate,wrongName));
 StudioDrawReceipt receipt{};
 assert(!receipt.consume(pose,102));
 receipt.observe(candidate,100);
 assert(!receipt.consume(pose,100));
 assert(!receipt.consume(pose,102));
 receipt.observe(candidate,103);
 auto wrong=pose;wrong.h.identity+=(1u<<12);
 assert(!receipt.consume(wrong,104));
 receipt.observe(candidate,105);
 wrong=pose;wrong.h.checksum++;
 assert(!receipt.consume(wrong,106));
 receipt.observe(candidate,107);
 wrong=pose;wrong.h.skin++;
 assert(!receipt.consume(wrong,108));
 receipt.observe(candidate,109);
 assert(receipt.consume(pose,110));
 assert(!receipt.consume(pose,111));
 receipt.observe(candidate,112);
 receipt.reset();
 assert(!receipt.consume(pose,113));
 candidate.handleStatus=5;
 assert(!studioDraw(&candidate,sizeof(candidate),parsed));
 candidate.handleStatus=6;candidate.callerRva=0xffffffffu;
 assert(!studioDraw(&candidate,sizeof(candidate),parsed));
 candidate.callerRva=0x681ceu;candidate.kind=2;candidate.studioFlags=1;
 assert(!studioDraw(&candidate,sizeof(candidate),parsed)); // queued caller
 candidate.callerRva=0x6a7a1u;
 assert(studioDraw(&candidate,sizeof(candidate),parsed)); // direct Array2
 candidate.studioFlags=0;
 assert(!studioDraw(&candidate,sizeof(candidate),parsed));
 candidate.kind=0;candidate.callerRva=0x6a7a1u;
 assert(!studioDraw(&candidate,sizeof(candidate),parsed)); // wrong kind

 return 0;
}
