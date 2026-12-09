#include "../integration/semantic/native_geometry_binding.h"
#include <cassert>
#include <vector>
#include <cstring>
using namespace ldgf::semantic;
using namespace ldgf::semantic::geometry;
using namespace ldgf::semantic::native_geometry;
template<class T>void append(std::vector<uint8_t>& bytes,const T& value) {
 const auto* ptr=reinterpret_cast<const uint8_t*>(&value);
 bytes.insert(bytes.end(),ptr,ptr+sizeof(value));
}
int main() {
 std::vector<uint8_t> b={'L','D','G','1'};
 for(uint32_t v:{1u,123u,1u,3u,3u,1u})append(b,v);
 b.resize(124,0x42);
 motion::Affine bindMatrix{1,0,0,0,0,1,0,0,0,0,1,0};append(b,bindMatrix);
 Vertex v{};v.weights[0]=1;
 for(unsigned i=0;i<3;++i)append(b,v);
 Range range{0,0,1,1,0,3,0};append(b,range);
 for(uint32_t i=0;i<3;++i)append(b,i);
 Cache cache;auto mesh=cache.insert(b.data(),b.size());assert(mesh);
 native_model::Observation obs{};
 obs.refEHandle=(27u<<12)|20u;obs.renderMode=0;obs.studioFlags=1;
 obs.revision=mesh->revision;
 obs.clientAbiVerified=obs.clientEntityChainVerified=true;
 obs.liveAssetRevisionVerified=obs.paletteCapturedAtDraw=true;
 obs.synchronousWorldView=true;
 ldgf_bridge::Pose pose{};
 pose.h.version=ldgf_bridge::VerifiedPoseVersion;
 pose.h.identity=obs.refEHandle;pose.h.view=99;pose.h.kind=0;
 pose.h.checksum=obs.revision.checksum;pose.h.bones=1;
 Binding out{};
 assert(ldgf::semantic::native_geometry::bind(obs,pose,cache,out)==Status::Bound);
 assert(bool(out)&&out.mesh==mesh&&out.poseView==99);
 auto bad=pose;bad.h.identity+=(1u<<12);
 assert(ldgf::semantic::native_geometry::bind(obs,bad,cache,out)==Status::WrongHandle&&!out);
 bad=pose;bad.h.skin++;
 assert(ldgf::semantic::native_geometry::bind(obs,bad,cache,out)==Status::WrongVariant&&!out);
 bad=pose;bad.h.checksum++;
 assert(ldgf::semantic::native_geometry::bind(obs,bad,cache,out)==Status::WrongRevision&&!out);
 bad=pose;bad.h.bones=2;
 assert(ldgf::semantic::native_geometry::bind(obs,bad,cache,out)==Status::WrongPaletteSize&&!out);
 bad=pose;bad.h.version=1;
 assert(ldgf::semantic::native_geometry::bind(obs,bad,cache,out)==Status::InvalidPose&&!out);
 auto untrusted=obs;untrusted.liveAssetRevisionVerified=false;
 assert(ldgf::semantic::native_geometry::bind(untrusted,pose,cache,out)==Status::UnverifiedSource&&!out);
 untrusted=obs;untrusted.revision.hashes[0]^=1;
 assert(ldgf::semantic::native_geometry::bind(untrusted,pose,cache,out)==Status::MissingMesh&&!out);
 return 0;
}
