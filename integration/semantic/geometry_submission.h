// SPDX-License-Identifier: MIT
#pragma once
// Positive-only CPU upload recipe for the already tested semantic motion pass.
// This is NOT native render-pass authority, Vulkan GPU ownership, or a mask.
#include "geometry_cache.h"
#include "native_model_identity.h"
#include "native_geometry_binding.h"
#include <memory>
#include <vector>
#include <utility>

namespace ldgf::semantic::submission {
constexpr uint32_t maxDraws=1024;
enum class Status : uint8_t {
  Prepared, InvalidFrame, InvalidResources, UnverifiedSource, UnorderedDraw,
  MissingGeometry, MissingHistory, InvalidPalette, UnsupportedGeometry, Capacity
};
// These are obligations of an authoritative *native render producer*.
// An x86 Studio diagnostic view serial or opaque pose hash is NOT proof.
// No field may be inferred merely from a model name, render-call ordinal,
// stable pointer address, a nonzero depth texel, or a previous frame mask.
struct Proof {
  Key key{}, previous{};
  pose::Identity identity{};
  geometry::Revision revision{};
  uint64_t mainSequence=0, modelDrawSequence=0, worldDepthSequence=0;
  uint64_t sceneSequence=0, presentSequence=0;
  geometry::Space matrixSpace=geometry::Space::BoneToWorld;
  bool entityIncarnationVerified=false, hardwareRevisionVerified=false;
  bool nativeMainWorldPass=false, exactSkinningSpaceVerified=false;
  bool opaqueDepthWriteVerified=false, positiveVisibilityVerified=false;
  bool cameraDepthPixelAligned=false, gpuResourcesRetained=false;
};
// Owned CPU-side plan; the actual GPU uploader must *independently* acquire
// and retain Vulkan resource leases before dispatch, and free them only
// after the corresponding GPU timeline/fence retires.
// The packet deliberately contains no Vulkan handles and cannot replace
// incomplete category protection or authorize absence of model coverage.
struct Batch {
  Key key{}, previous{};
  pose::Identity identity{};
  geometry::Revision revision{};
  std::shared_ptr<const geometry::Mesh> mesh;
  Camera currentCamera{}, previousCamera{};
  Resource currentDepth{}, previousDepth{};
  std::vector<geometry::Draw> draws;
  std::vector<motion::Affine> currentPalette, previousPalette;
  bool valid() const noexcept {
    return key.valid()&&previous.valid()&&bool(mesh)&&!draws.empty()&&
      currentPalette.size()==previousPalette.size()&&!currentPalette.empty();
  }
};
inline bool sameRevision(const geometry::Revision& a,const geometry::Revision& b) noexcept {
  return !(a<b)&&!(b<a);
}
inline Status prepare(const Frame& current,const Frame& prior,const Proof& proof,
                      const geometry::Cache& cache,const pose::History& poses,
                      Batch& out) {
  out={}; // Failed / retried input must never reuse the previous valid batch.
  if(!current.key.valid()||!prior.key.valid()||!(current.key==proof.key)||
     !(prior.key==proof.previous)||current.key.device!=prior.key.device||
     current.key.generation!=prior.key.generation||
     current.key.frame<=prior.key.frame||
     current.key.frame-prior.key.frame!=1||current.depthEncoding!=prior.depthEncoding||
     !current.camera.valid()||!prior.camera.valid()||
     !(current.camera.extent==prior.camera.extent))
    return Status::InvalidFrame;
  const auto extent=current.camera.extent;
  if(!current.depth.valid(current.key,extent)||!prior.depth.valid(prior.key,extent)||
     !current.scene.valid(current.key,extent)||!prior.scene.valid(prior.key,extent)||
     current.depth.id==prior.depth.id||current.scene.id==prior.scene.id)
    return Status::InvalidResources;
  if(!proof.identity.valid()||!proof.revision.valid()||
     !proof.entityIncarnationVerified||!proof.hardwareRevisionVerified||
     !proof.nativeMainWorldPass||!proof.exactSkinningSpaceVerified||
     !proof.opaqueDepthWriteVerified||!proof.positiveVisibilityVerified||
     !proof.cameraDepthPixelAligned||!proof.gpuResourcesRetained||
     (proof.matrixSpace!=geometry::Space::BoneToWorld&&
      proof.matrixSpace!=geometry::Space::PoseToWorld))
    return Status::UnverifiedSource;
  if(!proof.mainSequence||
     !(proof.mainSequence<proof.modelDrawSequence&&
       proof.modelDrawSequence<proof.worldDepthSequence&&
       proof.worldDepthSequence<proof.sceneSequence&&
       proof.sceneSequence<proof.presentSequence))
    return Status::UnorderedDraw;
  auto mesh=cache.find(proof.revision);
  if(!mesh||!sameRevision(mesh->revision,proof.revision))
    return Status::MissingGeometry;
  const auto pair=poses.pair(current.key,proof.identity);
  if(!pair||pair.count!=mesh->bind.size())return Status::MissingHistory;
  if(mesh->ranges.size()>maxDraws)return Status::Capacity;
  Batch candidate;
  candidate.currentPalette.resize(pair.count);
  candidate.previousPalette.resize(pair.count);
  if(!geometry::normalize(*mesh,proof.matrixSpace,pair.current,pair.count,
                          candidate.currentPalette.data())||
     !geometry::normalize(*mesh,proof.matrixSpace,pair.previous,pair.count,
                          candidate.previousPalette.data()))
    return Status::InvalidPalette;
  candidate.draws.resize(mesh->ranges.size());
  auto planned=geometry::plan(*mesh,proof.identity.lod,proof.identity.body,pair,
                              true,candidate.draws.data(),
                              uint32_t(candidate.draws.size()));
  if(planned.status==geometry::PlanStatus::Capacity)return Status::Capacity;
  if(planned.status!=geometry::PlanStatus::Ready)return Status::UnsupportedGeometry;
  candidate.draws.resize(planned.count);
  candidate.key=current.key;
  candidate.previous=prior.key;
  candidate.identity=proof.identity;
  candidate.revision=proof.revision;
  candidate.mesh=std::move(mesh);
  candidate.currentCamera=current.camera;
  candidate.previousCamera=prior.camera;
  candidate.currentDepth=current.depth;
  candidate.previousDepth=prior.depth;
  out=std::move(candidate);
  return Status::Prepared;
}
// Source route: derives entity/model identity from the canonical handle and
// verified bytes, never from the diagnostic pointer hash. Native frame
// boundary, opaque depth visibility, palette space, and GPU lease proofs
// remain separate obligations of the actual renderer/Host adapter.
inline Status prepareNative(const Frame& current,const Frame& prior,
                            const native_model::Observation& observed,
                            Proof proof,const geometry::Cache& cache,
                            const pose::History& poses,Batch& out) {
  out={};
  pose::Identity identity{};
  if(native_model::identity(observed,identity)!=native_model::Status::Accepted)
    return Status::UnverifiedSource;
  proof.identity=identity;
  proof.revision=observed.revision;
  proof.entityIncarnationVerified=true;
  proof.hardwareRevisionVerified=true;
  // An opaque-only source request does NOT certify actual current-depth
  // coverage, shader alpha/decal effects, phase, or GPU lifetime.
  return prepare(current,prior,proof,cache,poses,out);
}
// Strict preflight for callers that also possess the same draw's verified
// Type3 EHANDLE pose. Only the independent renderer + GPU proof may authorize
// the actual CPU batch; a matching checksum alone never supplies those flags.
inline Status prepareNativeBound(const Frame& current,const Frame& prior,
                                 const native_model::Observation& observed,
                                 const ldgf_bridge::Pose& verifiedPose,
                                 Proof proof,const geometry::Cache& cache,
                                 const pose::History& poses,Batch& out) {
 out={};
 native_geometry::Binding bound{};
 const auto status=native_geometry::bind(observed,verifiedPose,cache,bound);
 if(status!=native_geometry::Status::Bound)
  return status==native_geometry::Status::MissingMesh ?
    Status::MissingGeometry : Status::UnverifiedSource;
 // Defend against a caller supplying a different claimed native entity.
 if(!bound||!sameRevision(bound.mesh->revision,observed.revision))
  return Status::UnverifiedSource;
 return prepareNative(current,prior,observed,proof,cache,poses,out);
}

} // namespace ldgf::semantic::submission
