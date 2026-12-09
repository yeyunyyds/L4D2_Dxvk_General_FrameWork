// SPDX-License-Identifier: MIT
#pragma once
// Fail-closed preflight for binding a verified-EHANDLE pose to a loaded mesh.
// No Source binary inspection, renderer authority, Vulkan calls or GPU lease.
// The external native producer must independently attest the Observation.
#include "native_model_identity.h"
#include "../host_extension/diagnostic_wire.h"
namespace ldgf::semantic::native_geometry {
enum class Status : uint8_t {
 Bound,UnverifiedSource,WrongHandle,WrongVariant,WrongRevision,
 MissingMesh,WrongPaletteSize,InvalidPose
};
struct Binding {
 pose::Identity identity{};
 std::shared_ptr<const geometry::Mesh> mesh{};
 uint32_t poseView=0;
 explicit operator bool() const noexcept {
  return identity.valid()&&bool(mesh)&&poseView!=0;
 }
};
inline Status bind(const native_model::Observation& observed,
                   const ldgf_bridge::Pose& pose,
                   const geometry::Cache& cache,
                   Binding& out) noexcept {
 out={}; // Never retain stale, previously accepted geometry.
 pose::Identity identity{};
 if(native_model::identity(observed,identity)!=native_model::Status::Accepted)
  return Status::UnverifiedSource;
 if(pose.h.version!=ldgf_bridge::VerifiedPoseVersion ||
    !ldgf_bridge::validRefEHandle(pose.h.identity) ||
    !pose.h.view || !pose.h.bones || pose.h.bones>ldgf_bridge::MaxBones ||
    (pose.h.kind!=0&&pose.h.kind!=2) ||
    !ldgf_bridge::finite(pose.matrices,pose.h.bones*12u))
  return Status::InvalidPose;
 if(pose.h.identity!=observed.refEHandle)return Status::WrongHandle;
 if(pose.h.lod!=observed.lod||pose.h.body!=observed.body||
    pose.h.skin!=observed.skin)return Status::WrongVariant;
 // Provisional live checksum contract. Asset byte hash authentication and
 // revision ownership are separately required from the native producer.
 if(pose.h.checksum!=observed.revision.checksum)return Status::WrongRevision;
 auto mesh=cache.find(observed.revision);
 if(!mesh)return Status::MissingMesh;
 if(pose.h.bones!=mesh->bind.size())return Status::WrongPaletteSize;
 // Pose carries RenderView ordinal while identity.view is a stable CLASS.
 // Do not compare them, or assert a native Present correspondence here.
 out.identity=identity;
 out.mesh=std::move(mesh);
 out.poseView=pose.h.view;
 return Status::Bound;
}
} // namespace ldgf::semantic::native_geometry
