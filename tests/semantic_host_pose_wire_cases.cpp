// Verified x86 EHANDLE transport and bounded x64 host history.
#include "../integration/host_extension/diagnostic_wire.h"
#include "../tools/host_extension/pose_candidate.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <cstring>
static void check(bool v){if(!v)std::exit(1);}
int main(){
 using namespace ldgf_bridge;
 VerifiedPose src{};
 src.h.view=100;src.h.kind=0;src.h.refEHandle=(7u<<12)|42u;
 src.h.checksum=0xabcd;src.h.bones=2;
 std::memcpy(src.h.modelName,"models/infected/hunter.mdl",27);
 src.matrices[0]=1.f;
 Pose parsed{};
 check(verifiedPose(&src,sizeof(src.h)+96u,parsed));
 check(parsed.h.version==VerifiedPoseVersion&&parsed.h.identity==src.h.refEHandle);
 check(parsed.h.identity>>12==7u&&(parsed.h.identity&0xfffu)==42u);
 check(!verifiedPose(&src,sizeof(src.h)+95u,parsed));
 check(!verifiedPose(&src,sizeof(src.h)+97u,parsed));
 check(!verifiedPose(nullptr,sizeof(src.h)+96u,parsed));
 src.h.refEHandle=0xffffffffu;
 check(!verifiedPose(&src,sizeof(src.h)+96u,parsed));
 src.h.refEHandle=(7u<<12);
 check(!verifiedPose(&src,sizeof(src.h)+96u,parsed));
 src.h.refEHandle=(7u<<12)|42u;src.h.version=1;
 check(!verifiedPose(&src,sizeof(src.h)+96u,parsed));
 src.h.version=VerifiedPoseVersion;src.matrices[0]=std::numeric_limits<float>::quiet_NaN();
 check(!verifiedPose(&src,sizeof(src.h)+96u,parsed));
 src.matrices[0]=1.f;
 check(verifiedPose(&src,sizeof(src.h)+96u,parsed));
 Pose legacy{};legacy.h.view=100;legacy.h.identity=src.h.refEHandle;
 legacy.h.bones=2;legacy.h.checksum=src.h.checksum;
 Pose oldParsed{};
 check(pose(&legacy,sizeof(legacy.h)+96u,oldParsed));
 ldgf_host_pose::Frame previous{},current{};
 ldgf_host_pose::Frame refused{};
 check(!ldgf_host_pose::addAssociated(refused,parsed,false));
 check(refused.count==0);
 check(ldgf_host_pose::addAssociated(refused,parsed,true));
 check(refused.count==1);
 check(!previous.add(oldParsed));
 check(previous.add(parsed));previous.frame=1;
 auto later=parsed;later.h.view=101;later.matrices[0]=2.f;
 check(current.add(later));
 auto pair=ldgf_host_pose::pairs(current,previous,2);
 check(pair.pairs==1&&pair.bones==2&&pair.moving==1);
 ldgf_host_pose::Frame recycled{};
 auto reused=later;reused.h.identity=(8u<<12)|42u;
 check(recycled.add(reused));
 check(ldgf_host_pose::pairs(recycled,previous,2).pairs==0);
 auto changed=later;changed.h.checksum++;
 ldgf_host_pose::Frame changedModel{};
 check(changedModel.add(changed));
 check(ldgf_host_pose::pairs(changedModel,previous,2).pairs==0);
 current.clear();check(current.add(later));
 later.matrices[0]=3.f;check(!current.add(later));
 check(ldgf_host_pose::pairs(current,previous,2).pairs==0);
 check(ldgf_host_pose::pairs(changedModel,previous,4).pairs==0);
 std::cout<<"verified raw EHANDLE wire + host identity: passed\n";
}
