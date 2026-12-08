#include "native_model_identity.h"
#include "geometry_submission.h"
#include <iostream>
#include <cstdlib>
using namespace ldgf::semantic;
using namespace ldgf::semantic::native_model;
namespace {
void check(bool ok,const char* name){if(!ok){std::cerr<<"FAILED: "<<name<<'\n';std::exit(1);}}
Observation valid(uint32_t h=0x134005au) {
 Observation v{};
 v.refEHandle=h;v.renderMode=0;v.studioFlags=1;v.lod=0;v.body=1;v.skin=2;
 v.revision.checksum=123;v.revision.hashes[0]=24;v.revision.hashes[95]=199;
 v.clientAbiVerified=true;v.clientEntityChainVerified=true;
 v.liveAssetRevisionVerified=true;v.paletteCapturedAtDraw=true;
 v.synchronousWorldView=true;return v;
}
}
int main(){
 pose::Identity id{},out{};auto v=valid();
 check(decode(v.refEHandle).entry==(v.refEHandle&4095u),"12-bit entry");
 check(decode(v.refEHandle).serial==(v.refEHandle>>12),"20-bit serial");
 check(identity(v,id)==Status::Accepted&&id.valid(),"source record");
 check(id.view==mainWorldViewClass&&id.instance==uint64_t((v.refEHandle&4095u)+1u),"stable view");
 check(id.incarnation==uint64_t((v.refEHandle>>12)+1u),"serialized incarnation");
 auto same=valid();check(identity(same,out)==Status::Accepted&&out==id,"same slot+serial");
 auto reused=valid(v.refEHandle+(1u<<12));
 check(identity(reused,out)==Status::Accepted&&!(out==id),"slot recycling");
 auto different=valid();different.revision.hashes[23]^=1;
 check(identity(different,out)==Status::Accepted&&!(out==id),"hot model replacement");
 different=valid();different.body++;
 check(identity(different,out)==Status::Accepted&&!(out==id),"body variant");
 different=valid();different.skin++;
 check(identity(different,out)==Status::Accepted&&!(out==id),"skin variant");
 auto invalid=valid(0xffffffffu);
 check(identity(invalid,out)==Status::InvalidHandle&&!out.valid(),"sentinel rejected");
 invalid=valid(0u);check(identity(invalid,out)==Status::InvalidHandle,"world slot");
 invalid=valid();invalid.renderMode=1;check(identity(invalid,out)==Status::WrongRenderPass,"shadow depth");
 invalid=valid();invalid.renderMode=2;check(identity(invalid,out)==Status::WrongRenderPass,"rtt shadow");
 invalid=valid();invalid.studioFlags=3;check(identity(invalid,out)==Status::WrongRenderPass,"translucent");
 invalid=valid();invalid.studioFlags=0x201;check(identity(invalid,out)==Status::WrongRenderPass,"shadow flags");
 invalid=valid();invalid.lod=1;check(identity(invalid,out)==Status::WrongRenderPass,"untested lod");
 invalid=valid();invalid.clientAbiVerified=false;
 check(identity(invalid,out)==Status::UnknownSource,"unverified binary");
 invalid=valid();invalid.clientEntityChainVerified=false;
 check(identity(invalid,out)==Status::UnknownSource,"raw Studio hash");
 invalid=valid();invalid.paletteCapturedAtDraw=false;
 check(identity(invalid,out)==Status::UnknownSource,"unknown palette");
 invalid=valid();invalid.synchronousWorldView=false;
 check(identity(invalid,out)==Status::UnknownSource,"renderView serial");
 invalid=valid();invalid.liveAssetRevisionVerified=false;
 check(identity(invalid,out)==Status::UnknownRevision,"name/hash not matching live model");
 invalid=valid();invalid.revision={};
 check(identity(invalid,out)==Status::UnknownRevision,"empty revision");
 check(id.valid(),"valid original retained locally");
 auto changedAsset=valid();changedAsset.revision.hashes[2]^=0x80;
 check(fingerprint(v.revision)!=fingerprint(changedAsset.revision),"different source hashes");
 std::cout<<"native source entity handle identity: passed\n";
}
