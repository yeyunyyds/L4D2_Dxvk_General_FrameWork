#include "geometry_submission.h"
#include <iostream>
#include <cstdlib>
#include <limits>
#include <cstring>
using namespace ldgf::semantic;
using namespace ldgf::semantic::submission;
namespace {
void check(bool b,const char* msg){if(!b){std::cerr<<msg<<'\n';std::exit(1);}}
template<class T>void put(std::vector<uint8_t>& a,const T& t){
 const auto* p=reinterpret_cast<const uint8_t*>(&t);a.insert(a.end(),p,p+sizeof(t));
}
motion::Affine shift(float x){return {1,0,0,x,0,1,0,0,0,0,1,0};}
std::shared_ptr<const geometry::Mesh> make(geometry::Cache& cache){
 std::vector<uint8_t> a={'L','D','G','1'};
 for(uint32_t n:{1u,2358u,1u,3u,3u,1u})put(a,n);
 a.resize(124,0x42);
 put(a,shift(0));
 for(unsigned i=0;i<3;++i){
  geometry::Vertex v{{float(i)*.1f,0,.5f},{0,0,0,0},{1,0,0,0}};
  put(a,v);
 }
 geometry::Range g{0,0,1,1,0,3,0};put(a,g);
 for(uint32_t n:{0u,1u,2u})put(a,n);
 return cache.insert(a.data(),a.size());
}
Frame frame(uint64_t number,uint64_t depthId,uint64_t colorId,uint64_t generation=1){
 Frame f{};f.key={10,generation,number};
 f.camera.extent={100,100};f.camera.nearPlane=.1f;f.camera.farPlane=1000;f.camera.verticalFov=1;
 f.camera.viewProjection={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
 f.depth={10,generation,depthId,{100,100},1};
 f.scene={10,generation,colorId,{100,100},1};
 return f;
}
Proof proof(const Frame& f,const Frame& previous,const geometry::Mesh& m,
            const pose::Identity& id){
 Proof e{};e.key=f.key;e.previous=previous.key;e.identity=id;e.revision=m.revision;
 e.mainSequence=1;e.modelDrawSequence=2;e.worldDepthSequence=3;
 e.sceneSequence=4;e.presentSequence=5;
 e.matrixSpace=geometry::Space::BoneToWorld;
 e.entityIncarnationVerified=e.hardwareRevisionVerified=true;
 e.nativeMainWorldPass=e.exactSkinningSpaceVerified=true;
 e.opaqueDepthWriteVerified=e.positiveVisibilityVerified=true;
 e.cameraDepthPixelAligned=e.gpuResourcesRetained=true;
 return e;
}
}
int main(){
 geometry::Cache cache(1024*1024);
 auto mesh=make(cache);check(bool(mesh),"mesh");
 pose::History hist(8,32);
 pose::Identity id{123,99,42,8,11,1,0,0,0}; // view=stable class, not RenderView serial
 Frame prior=frame(1,101,201),now=frame(2,102,202);
 auto older=shift(0),current=shift(.2f);
 check(hist.begin(prior.key),"begin previous");
 check(hist.capture(prior.key,id,&older,1)==pose::Result::Accepted,"capture previous");
 check(hist.seal(prior.key),"seal previous");
 check(hist.finish(prior.key,true),"accept previous");
 check(hist.begin(now.key),"begin current");
 check(hist.capture(now.key,id,&current,1)==pose::Result::Accepted,"capture current");
 check(hist.seal(now.key),"seal current");
 Proof e=proof(now,prior,*mesh,id);Batch batch{};
 check(prepare(now,prior,e,cache,hist,batch)==Status::Prepared&&batch.valid(),"prepared");
 check(batch.draws.size()==1&&batch.draws[0].indexCount==3,"GPU draw range");
 check(batch.currentPalette.size()==1&&batch.previousPalette.size()==1,"owned palettes");
 check(std::abs(batch.currentPalette[0][3]-.2f)<1e-5,"bind-to-world normalization");
 motion::Vertex vertex{{0,0,.5},{0,0,0,0},{1,0,0,0}};
 auto v=motion::skinned(now.camera.viewProjection,prior.camera.viewProjection,
                        vertex,batch.currentPalette.data(),batch.previousPalette.data(),1,100,100);
 check(v.valid&&std::abs(v.x+10)<1e-4&&std::abs(v.y)<1e-4,"GPU motion CPU oracle");
 auto invalid=e;invalid.positiveVisibilityVerified=false;
 check(prepare(now,prior,invalid,cache,hist,batch)==Status::UnverifiedSource&&!batch.valid(),
       "never reuse stale ready packet");
 invalid=e;invalid.entityIncarnationVerified=false;
 check(prepare(now,prior,invalid,cache,hist,batch)==Status::UnverifiedSource,"diagnostic hash is not incarnation");
 invalid=e;invalid.exactSkinningSpaceVerified=false;
 check(prepare(now,prior,invalid,cache,hist,batch)==Status::UnverifiedSource,"unknown matrix space");
 invalid=e;invalid.modelDrawSequence=3;
 check(prepare(now,prior,invalid,cache,hist,batch)==Status::UnorderedDraw,"ambiguous draw boundary");
 invalid=e;invalid.revision.hashes[0]^=0x20;
 check(prepare(now,prior,invalid,cache,hist,batch)==Status::MissingGeometry,"changed mesh cache revision");
 invalid=e;invalid.identity.incarnation++;
 check(prepare(now,prior,invalid,cache,hist,batch)==Status::MissingHistory,"entity reincarnation");
 invalid=e;invalid.identity.view++;
 check(prepare(now,prior,invalid,cache,hist,batch)==Status::MissingHistory,"view-class mismatch");
 Frame bad=now;bad.depth.id=prior.depth.id;
 check(prepare(bad,prior,e,cache,hist,batch)==Status::InvalidResources,"overwritten depth resource");
 bad=now;bad.scene.id=prior.scene.id;
 check(prepare(bad,prior,e,cache,hist,batch)==Status::InvalidResources,"overwritten scene resource");
 bad=now;bad.camera.nearPlane=-1;
 check(prepare(bad,prior,e,cache,hist,batch)==Status::InvalidFrame,"camera invalidation");
 bad=now;bad.key.generation++;
 check(prepare(bad,prior,e,cache,hist,batch)==Status::InvalidFrame,"generation change");
 bad=now;bad.key.frame++;
 check(prepare(bad,prior,e,cache,hist,batch)==Status::InvalidFrame,"frame gap");
 invalid=e;invalid.gpuResourcesRetained=false;
 check(prepare(now,prior,invalid,cache,hist,batch)==Status::UnverifiedSource,"GPU lease not retained");
 invalid=e;invalid.opaqueDepthWriteVerified=false;
 check(prepare(now,prior,invalid,cache,hist,batch)==Status::UnverifiedSource,"translucency untrusted");
 invalid=e;invalid.nativeMainWorldPass=false;
 check(prepare(now,prior,invalid,cache,hist,batch)==Status::UnverifiedSource,"weapon/auxiliary excluded");
 check(hist.finish(now.key,false)==false,"failed present cannot commit");
 check(prepare(now,prior,e,cache,hist,batch)==Status::MissingHistory,"no borrowed palette after finish");
 // A fully copied prepared recipe does not dangle when history rolls over.
 check(hist.begin(frame(3,103,203).key),"next begin");
 check(hist.capture(frame(3,103,203).key,id,&current,1)==pose::Result::Accepted,"next capture");
 check(hist.seal(frame(3,103,203).key),"next seal");
 check(prepare(now,prior,e,cache,hist,batch)==Status::MissingHistory,"old frame not accepted");
 // Exercise the native handle contract through the real CPU upload plan;
 // these records must come from a verified high-level client producer.
 pose::History canonical(8,32);
 Frame oldNative=frame(21,1201,2201),newNative=frame(22,1202,2202);
 native_model::Observation obs{};
 obs.refEHandle=0x0150003au;obs.renderMode=0;obs.studioFlags=1;
 obs.revision=mesh->revision;
 obs.clientAbiVerified=obs.clientEntityChainVerified=true;
 obs.liveAssetRevisionVerified=obs.paletteCapturedAtDraw=true;
 obs.synchronousWorldView=true;
 pose::Identity stable{};
 check(native_model::identity(obs,stable)==native_model::Status::Accepted,"native handle");
 check(canonical.begin(oldNative.key),"canonical old begin");
 check(canonical.capture(oldNative.key,stable,&older,1)==pose::Result::Accepted,"canonical old capture");
 check(canonical.seal(oldNative.key)&&canonical.finish(oldNative.key,true),"canonical old present");
 check(canonical.begin(newNative.key),"canonical now begin");
 check(canonical.capture(newNative.key,stable,&current,1)==pose::Result::Accepted,"canonical now capture");
 check(canonical.seal(newNative.key),"canonical now seal");
 auto nativeProof=proof(newNative,oldNative,*mesh,stable);
 Batch nativeBatch{};
 check(prepareNative(newNative,oldNative,obs,nativeProof,cache,canonical,nativeBatch)==Status::Prepared
       &&nativeBatch.valid(),"native handle matched palette and geometry");
 ldgf_bridge::Pose witness{};
 witness.h.version=ldgf_bridge::VerifiedPoseVersion;
 witness.h.view=77; // RenderView ordinal, not the stable native view class
 witness.h.kind=0;witness.h.identity=obs.refEHandle;
 witness.h.checksum=obs.revision.checksum;witness.h.bones=1;
 witness.h.lod=obs.lod;witness.h.body=obs.body;witness.h.skin=obs.skin;
 witness.matrices[0]=1;
 check(prepareNativeBound(newNative,oldNative,obs,witness,nativeProof,cache,canonical,nativeBatch)==Status::Prepared
       &&nativeBatch.valid(),"verified pose bound to owned geometry");
 witness.h.identity+=(1u<<12);
 check(prepareNativeBound(newNative,oldNative,obs,witness,nativeProof,cache,canonical,nativeBatch)==Status::UnverifiedSource
       &&!nativeBatch.valid(),"recycled handle rejected even with old history");
 witness.h.identity=obs.refEHandle;witness.h.bones=2;
 check(prepareNativeBound(newNative,oldNative,obs,witness,nativeProof,cache,canonical,nativeBatch)==Status::UnverifiedSource
       &&!nativeBatch.valid(),"wrong palette size rejected");
 witness.h.bones=1;
 nativeProof.opaqueDepthWriteVerified=false;
 check(prepareNative(newNative,oldNative,obs,nativeProof,cache,canonical,nativeBatch)==Status::UnverifiedSource
       &&!nativeBatch.valid(),"opaque request is not depth coverage");
 nativeProof.opaqueDepthWriteVerified=true;
 obs.clientEntityChainVerified=false;
 check(prepareNative(newNative,oldNative,obs,nativeProof,cache,canonical,nativeBatch)==Status::UnverifiedSource
       &&!nativeBatch.valid(),"Studio hash cannot impersonate client handle");
 obs.clientEntityChainVerified=true;obs.refEHandle+=(1u<<12);
 check(prepareNative(newNative,oldNative,obs,nativeProof,cache,canonical,nativeBatch)==Status::MissingHistory
       &&!nativeBatch.valid(),"recycled entity slot cannot pair bone history");
 std::cout<<"native geometry-pose submission gate: passed\n";
}
