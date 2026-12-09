#include "../integration/semantic/pose_motion_admission.h"
#include <cassert>
using namespace ldgf::motion_admission;
int main() {
 Evidence e{};
 constexpr uint32_t all=NoAssociatedPose|NoTemporalPair|NoVerifiedNativeFrame|
  NoOwnedMeshRevision|NoValidBindSpace|NoWorldPassCoverage|NoVisibleDepth|
  NoVkQueueLease|NoGpuLifetime;
 assert(missing(e)==all&&!canRasterMotion(e));
 e.associatedPose=true;
 e.temporalPair=true;
 assert(missing(e)==(all&~(NoAssociatedPose|NoTemporalPair)));
 assert(!canRasterMotion(e));
 e.nativeFrame=e.meshRevision=e.bindSpace=e.worldCoverage=true;
 assert(!canRasterMotion(e));
 e.visibleDepth=e.queueLease=e.gpuLifetime=true;
 assert(missing(e)==0&&canRasterMotion(e));
 e.gpuLifetime=false;
 assert(missing(e)==NoGpuLifetime&&!canRasterMotion(e));
 e.gpuLifetime=true;e.meshRevision=false;
 assert(missing(e)==NoOwnedMeshRevision&&!canRasterMotion(e));
 return 0;
}
