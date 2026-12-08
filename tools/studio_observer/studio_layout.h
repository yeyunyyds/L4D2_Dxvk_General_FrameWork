#pragma once
// x86 offsets independently checked against the pinned Studio PE. Only a
// bounded diagnostic prefix is copied, not assumed to be an entire palette.
#include <array>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <algorithm>
namespace studio_probe {
inline uint32_t word(const unsigned char* p) noexcept {
 uint32_t v=0;std::memcpy(&v,p,4);return v;
}
struct Group {uint32_t header=0,hardware=0,records=0,count=0;};
inline Group group(const std::array<unsigned char,16>& data) noexcept{
 return {word(data.data()),word(data.data()+4),word(data.data()+8),word(data.data()+12)};
}
inline bool pointer(uint32_t p,uint32_t bytes) noexcept {
 return bytes&&p>=0x10000u&&(p&3u)==0&&p<=0xffffffffu-bytes;
}
inline bool validGroup(const Group& g) noexcept {
 return pointer(g.header,160)&&pointer(g.hardware,4)&&g.count&&g.count<=4096&&pointer(g.records,96);
}
struct Header {uint32_t checksum=0,version=0,length=0,bones=0;};
inline bool header(const std::array<unsigned char,160>& data,Header& h) noexcept{
 h={word(data.data()+8),word(data.data()+4),word(data.data()+76),word(data.data()+156)};
 return word(data.data())==0x54534449u&&h.version>=44&&h.version<=49&&h.checksum&&
 h.length>=160&&h.length<=64u*1024*1024&&h.bones&&h.bones<=256;
}
inline bool indexedAddress(uint32_t base,uint32_t index,uint32_t stride,uint32_t bytes,uint32_t& out) noexcept{
 const uint64_t address=uint64_t(base)+uint64_t(index)*stride;
 if(address>0xffffffffu||!pointer(static_cast<uint32_t>(address),bytes))return false;
 out=static_cast<uint32_t>(address);return true;
}
inline bool finiteMatrices(const float* p,unsigned count) noexcept{
 if(!p||!count||count>256)return false;
 for(unsigned i=0;i<count*12;++i)if(!std::isfinite(p[i])||std::abs(p[i])>1e8f)return false;
 return true;
}

// This 96-byte source fastpath tail is not a CBaseHandle or identity.
// The queued StudioArrayInstanceData_t is only 72 bytes.
enum class TailStatus : uint32_t {
 NotArray2=0,Queued=1,UnknownCaller=2,WrongView=3,
 WrongFlags=4,Incomplete=5,BadPointers=6,DirectCandidate=7,
 SingleCandidate=8
};
struct TailCandidate {
 TailStatus status=TailStatus::NotArray2;
 uint32_t renderable=0,modelRenderable=0,modelInstance=0;
};
inline TailCandidate classifyArray2Tail(uint32_t kind,uint32_t stride,
 uint32_t flags,uint32_t callerRva,uint32_t viewDepth,
 const unsigned char* data,uint32_t bytes) noexcept {
 TailCandidate c{};
 if(kind!=2||stride!=96)return c;
 if(callerRva==0x681ceu){c.status=TailStatus::Queued;return c;}
 if(callerRva!=0x6a7a1u){c.status=TailStatus::UnknownCaller;return c;}
 if(viewDepth!=1u){c.status=TailStatus::WrongView;return c;}
 if(flags!=1u){c.status=TailStatus::WrongFlags;return c;}
 if(!data||bytes!=96u){c.status=TailStatus::Incomplete;return c;}
 c.renderable=word(data+72);c.modelRenderable=word(data+76);
 c.modelInstance=word(data+84);
 if(!pointer(c.renderable,4)||!pointer(c.modelRenderable,4)){
  c={};c.status=TailStatus::BadPointers;return c;
 }
 c.status=TailStatus::DirectCandidate;return c;
}
// Source ModelRenderInfo_t is origin[12],angles[12],pRenderable[4]:
// the read-only Studio single ModelRenderInfo prefix already includes
// its pRenderable at +24. Caller RVA is exact pinned studiorender.dll.
// A single-model draw is not proof of opaque world-depth coverage.
inline uint32_t classifySingleRenderable(uint32_t kind,uint32_t bytes,
 uint32_t callerRva,uint32_t viewDepth,const unsigned char* data) noexcept {
 if(kind!=0||bytes!=36||callerRva!=0x6a35du||viewDepth!=1u||!data)return 0;
 const uint32_t candidate=word(data+24);
 return pointer(candidate,4)?candidate:0;
}
// Exact uploaded client(6).dll .rdata span, checked only after full
// disk SHA-256 attestation. A vptr in this range does NOT prove class
// type, valid entity serial, palette ownership or depth visibility.
inline bool inVerifiedClientRdata(uint32_t vptr,uint32_t begin,uint32_t end) noexcept {
 return begin>=0x10000u&&end>begin&&vptr>=begin&&vptr<end&&(vptr&3u)==0;
}

// Pinned client(6).dll x86 RTTI, re-derived offline from the original
// file (SHA 4d01ed9f...35d52d): exact IClientRenderable (COL offset 4)
// and primary IClientUnknown (COL offset 0) vtables for *observed* classes.
// Actor types 8/9 independently verified against the exact binary;
// this is an observer gate, not permission for GF model motion.
// No CBaseHandle inference is authorized from a foreign or unknown vtable.
struct ClientClass {
 uint32_t id=0,renderableRva=0,modelRenderableRva=0,primaryRva=0;
};
constexpr std::array<ClientClass,9> verifiedClientClasses{{
 {1,0x559dd4u,0x559d80u,0x559e8cu}, // C_DynamicProp
 {2,0x5436dcu,0x543688u,0x543794u}, // C_BaseCombatCharacter
 {3,0x5b22a4u,0x5b2250u,0x5b235cu}, // C_WeaponSpawn
 {4,0x60bb7cu,0x60bb28u,0x60bc34u}, // C_Infected
 {5,0x580bacu,0x580b5cu,0x580c64u}, // C_ServerRagdoll
 {6,0x54197cu,0x541928u,0x541a34u}, // C_BaseAnimating
 {7,0x60c574u,0x60c520u,0x60c62cu}, // C_Witch
 {8,0x5d88ecu,0x5d889cu,0x5d89a4u}, // C_SurvivorBot
 {9,0x5b63e4u,0x5b6390u,0x5b649cu}, // C_TerrorPlayer
}};
inline const ClientClass* matchPinnedClientClass(uint32_t loadedBase,
 uint32_t renderableVptr,uint32_t modelRenderableVptr) noexcept {
 if(!loadedBase || (loadedBase&0xffffu) || loadedBase>0xff000000u)return nullptr;
 for(const auto& cls:verifiedClientClasses) {
  if(uint64_t(loadedBase)+cls.renderableRva==renderableVptr &&
     uint64_t(loadedBase)+cls.modelRenderableRva==modelRenderableVptr)
   return &cls;
 }
 return nullptr;
}
inline const ClientClass* matchPinnedRenderableClass(uint32_t loadedBase,
 uint32_t renderableVptr) noexcept {
 if(!loadedBase||(loadedBase&0xffffu)||loadedBase>0xff000000u)return nullptr;
 for(const auto& cls:verifiedClientClasses)
  if(uint64_t(loadedBase)+cls.renderableRva==renderableVptr)return &cls;
 return nullptr;
}
constexpr uint32_t clientRenderableThisOffset=4u;
constexpr uint32_t clientModelRenderableThisOffset=0x638u;
// Both vtable pointers must belong to the same complete C_BaseEntity,
// not to unrelated objects with matching class tables.
inline bool sameClientCompleteObject(uint32_t renderable,uint32_t modelRenderable) noexcept {
 return pointer(renderable,4)&&pointer(modelRenderable,4)&&
        uint64_t(renderable)+clientModelRenderableThisOffset-clientRenderableThisOffset==modelRenderable;
}
constexpr uint32_t clientRefEHandleFieldOffset=0x178u;
// Exact uploaded client's two virtual bodies:
// GetIClientUnknown (IClientRenderable vtable slot 0) RVA 0x194c0:
//   lea eax,[ecx-4]; ret
// GetRefEHandle (IClientUnknown vtable slot 2) RVA 0x42110:
//   lea eax,[ecx+0x178]; ret
// This contract is valid only while the in-memory code bytes and both
// method slots still match the SHA-pinned image. We never CALL them.
constexpr uint32_t clientGetUnknownRva=0x194c0u;
constexpr uint32_t clientGetHandleRva=0x42110u;
inline bool validClientRefHandle(uint32_t value) noexcept {
 return value!=0xffffffffu && (value&0xfffu)!=0u;
}
enum class ClientHandleStatus : uint32_t {
 NotObserved=0,WrongClass=1,BadObjectAddress=2,
 PrimaryVptrMismatch=3,MethodTableMismatch=4,
 BadHandle=5,FieldObserved=6,ObjectPointerMismatch=7
};
}
