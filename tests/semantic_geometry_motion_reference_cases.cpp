#include "../integration/semantic/geometry_motion_reference.h"
#include <cassert>
#include <cmath>
#include <limits>
using namespace ldgf::semantic;
using namespace ldgf::semantic::geometry;
static motion::Affine translate(float x) {
 return {1,0,0,x,0,1,0,0,0,0,1,0};
}
int main(){
 Mesh m{};
 m.revision.checksum=1;m.revision.hashes[0]=1;
 m.bind={translate(0),translate(0)};
 Vertex v{};
 v.position[2]=.5f;v.joints[0]=0;v.joints[1]=1;
 v.weights[0]=.5f;v.weights[1]=.5f;
 m.vertices.push_back(v);
 motion::Affine now[]={translate(.5f),translate(.25f)};
 motion::Affine prev[]={translate(0),translate(0)};
 pose::Pair pair{now,prev,2};
 Matrix identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
 auto x=sampleVertex(m,pair,Space::BoneToWorld,0,identity,identity,1920,1080);
 assert(x.status==MotionStatus::Ready&&x.pixels.valid);
 assert(std::abs(x.pixels.x+360)<.01&&std::abs(x.pixels.y)<.01);
 x=sampleVertex(m,pair,Space::PoseToWorld,0,identity,identity,1920,1080);
 assert(x.status==MotionStatus::Ready&&std::abs(x.pixels.x+360)<.01);
 x=sampleVertex(m,{},Space::BoneToWorld,0,identity,identity,1920,1080);
 assert(x.status==MotionStatus::NoHistory);
 x=sampleVertex(m,pair,Space::BoneToWorld,1,identity,identity,1920,1080);
 assert(x.status==MotionStatus::BadVertex);
 v.joints[1]=100000;m.vertices[0]=v;
 x=sampleVertex(m,pair,Space::BoneToWorld,0,identity,identity,1920,1080);
 assert(x.status==MotionStatus::BadVertex);
 m.vertices[0].joints[1]=1;
 now[0][0]=std::numeric_limits<float>::quiet_NaN();
 x=sampleVertex(m,pair,Space::BoneToWorld,0,identity,identity,1920,1080);
 assert(x.status==MotionStatus::BadBoneSpace);
 now[0]=translate(.5f);
 x=sampleVertex(m,pair,Space::BoneToWorld,0,identity,identity,0,1080);
 assert(x.status==MotionStatus::InvalidProjection);
 return 0;
}
