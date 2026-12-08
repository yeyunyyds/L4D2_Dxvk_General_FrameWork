// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <cmath>
#include <initializer_list>
namespace ldgf_bridge {
constexpr uint32_t Channel=0x4647444cu,Version=1,CameraType=1,PoseType=2,MaxBones=256;
// Legacy Type2 carries a pointer hash. Type3 carries a checked EHANDLE.
// Type3 never changes the LDB channel, GPU path, or the original V1 ABI.
constexpr uint32_t VerifiedPoseType=3,VerifiedPoseVersion=2;
// Reserved opt-in near-phase proposal. No L4D2 or bridge producer emits
// this yet; consumers must NOT infer engine-authoritative capture from it.
constexpr uint32_t NearPhaseType=4,NearPhaseVersion=1;
enum NearPhaseKind:uint32_t { NearBefore=1,NearAfter=2 };
#pragma pack(push,4)
constexpr uint32_t CameraVersion=2;
struct Camera {
 uint32_t version=CameraVersion,view=0,kind=0,width=0,height=0;
 float clip[16]{},worldView[16]{};
 uint32_t call=0,flags=0;
};
struct NearPhase {
 uint32_t version=NearPhaseVersion,phase=0,view=0,generation=0;
 uint32_t width=0,height=0,format=0,reserved=0;
 uint64_t renderUid=0,commandUid=0,producer=0;
};
static_assert(sizeof(NearPhase)==56,"near witness wire ABI");
struct PoseHeader {
 uint32_t version=Version,view=0,kind=0,identity=0,checksum=0,lod=0,body=0,skin=0,bones=0,flags=0;
 unsigned char modelName[64]{};
};
struct Pose {
 PoseHeader h{};
 float matrices[MaxBones*12]{};
};
struct VerifiedPoseHeader {
 uint32_t version=VerifiedPoseVersion,view=0,kind=0,refEHandle=0xffffffffu;
 uint32_t checksum=0,lod=0,body=0,skin=0,bones=0,flags=0;
 unsigned char modelName[64]{};
};
struct VerifiedPose {
 VerifiedPoseHeader h{};
 float matrices[MaxBones*12]{};
};
#pragma pack(pop)
static_assert(sizeof(Camera)==156 && sizeof(PoseHeader)==104 && sizeof(Pose)==12392,"LDGF legacy wire size");
static_assert(sizeof(VerifiedPoseHeader)==104 && sizeof(VerifiedPose)==12392,"LDGF verified wire size");
static_assert(offsetof(VerifiedPoseHeader,refEHandle)==offsetof(PoseHeader,identity)
 && offsetof(VerifiedPoseHeader,checksum)==offsetof(PoseHeader,checksum)
 && offsetof(VerifiedPoseHeader,modelName)==offsetof(PoseHeader,modelName),
 "LDGF V2 layout");
// Strict packet syntax only. The producing engine phase, ordering
// relative to draws and actual VkImage ownership remain unproven.
inline bool nearPhase(const void* bytes,size_t n,NearPhase& out) noexcept {
 out={};
 if(!bytes||n!=sizeof(NearPhase))return false;
 std::memcpy(&out,bytes,n);
 return out.version==NearPhaseVersion&&out.reserved==0&&
  (out.phase==NearBefore||out.phase==NearAfter)&&
  out.generation&&out.view&&out.renderUid&&out.commandUid&&out.producer&&
  out.width>=64&&out.height>=64&&
  out.width<=4096&&out.height<=4096&&
  out.format==97u; // VkFormat R16G16B16A16_SFLOAT
}
inline bool validRefEHandle(uint32_t raw) {
 // The lower 12 bits are the entry; the upper 20 are the serial.
 // Zero serials are allowed. World slot zero and all-ones are not.
 return raw!=0xffffffffu && (raw&0xfffu)!=0u;
}
inline bool finite(const float* p,size_t n) {
 for(size_t i=0;i<n;++i)if(!std::isfinite(p[i])||std::abs(p[i])>1e8f)return false;
 return true;
}
inline bool camera(const void* bytes,size_t size,Camera& out) {
 if(!bytes||(size!=sizeof(Camera)&&size!=148))return false;
 out=Camera{};std::memcpy(&out,bytes,size);
 if(size==148){if(out.version!=Version)return false;out.call=0;out.flags=0;}
 else if(out.version!=CameraVersion||!out.call)return false;
 bool nonzero=false;for(float x:out.clip)nonzero|=x!=0;
 return out.view&&out.kind<=2&&out.width&&out.width<=16384&&out.height&&out.height<=16384&&nonzero&&finite(out.clip,16)&&finite(out.worldView,16);
}
inline bool pose(const void* bytes,size_t size,Pose& out) {
 if(!bytes||size<sizeof(PoseHeader)||size>sizeof(Pose))return false;
 std::memcpy(&out.h,bytes,sizeof(out.h));
 const auto& h=out.h;
 if(h.version!=Version||!h.view||(h.kind!=0&&h.kind!=2)||!h.identity||!h.checksum||!h.bones||h.bones>MaxBones||size!=sizeof(PoseHeader)+h.bones*48u)return false;
 std::memcpy(out.matrices,static_cast<const unsigned char*>(bytes)+sizeof(PoseHeader),h.bones*48u);
 return finite(out.matrices,h.bones*12u);
}
// Parse Type3 into the bounded existing Host Pose value. This retains the
// complete raw serial even though the legacy field was named "identity".
// The caller MUST check the independent message type (3), not just version.
inline bool verifiedPose(const void* bytes,size_t size,Pose& out) {
 out={};
 if(!bytes||size<sizeof(VerifiedPoseHeader)||size>sizeof(VerifiedPose))return false;
 VerifiedPoseHeader h{};
 std::memcpy(&h,bytes,sizeof(h));
 if(h.version!=VerifiedPoseVersion||!h.view||
    (h.kind!=0&&h.kind!=2)||!validRefEHandle(h.refEHandle)||
    !h.checksum||!h.bones||h.bones>MaxBones||
    size!=sizeof(h)+h.bones*48u)return false;
 out.h.version=VerifiedPoseVersion;out.h.view=h.view;out.h.kind=h.kind;
 out.h.identity=h.refEHandle;out.h.checksum=h.checksum;out.h.lod=h.lod;
 out.h.body=h.body;out.h.skin=h.skin;out.h.bones=h.bones;out.h.flags=h.flags;
 std::memcpy(out.h.modelName,h.modelName,sizeof(h.modelName));
 std::memcpy(out.matrices,static_cast<const unsigned char*>(bytes)+sizeof(h),
             h.bones*48u);
 if(!finite(out.matrices,h.bones*12u)){out={};return false;}
 return true;
}
// Opaque diagnostic hash only; no cross-process address dereference or
// claim that this identifies an entity incarnation.
inline uint32_t identity(uint32_t entity,uint32_t instance,uint32_t checksum) {
 uint32_t h=2166136261u;
 for(uint32_t x : {entity,instance,checksum})for(unsigned i=0;i<4;++i){h^=(x>>(8*i))&255u;h*=16777619u;}
 return h?h:1;
}
}
