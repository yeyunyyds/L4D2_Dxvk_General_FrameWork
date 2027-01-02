// Independent x86 Studio consumer observer. Local offline diagnostic only.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <initguid.h>
#include <d3d9.h>
#include <tlhelp32.h>
#include "../../integration/native_dxvk/native_api.h"
#if defined(LDGF_HEV2_CLIENT)
#include <host_extension_client_api.h>
static_assert(ldb_extension::Version==2 && ldb_extension::MaxPayload==16384,"HEV2 client ABI");
#else
#include "../../integration/host_extension/host_extension_client_api.h"
#endif
#include "../../integration/host_extension/diagnostic_wire.h"
#include "../../integration/host_extension/c48_stamp.h"
#include "../../integration/host_extension/frame_envelope.h"
#include "../../integration/host_extension/studio_window.h"
#include <bcrypt.h>
#include <MinHook.h>
#include <intrin.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <array>
#include <iterator>
#include <cwchar>
#include <atomic>
#include "studio_layout.h"

static_assert(sizeof(void*)==4,"Requires x86 game");
namespace {
constexpr char expectedHash[]="a7efe8304d0e0bb5cfa87193d234670ea59ead1323d43a10da60b2fbd6f65d14";
constexpr DWORD preferredBase=0x10000000;
constexpr DWORD imageSize=0x453000;
DWORD studioBase=0;
std::atomic<DWORD> clientRdataBegin{0},clientRdataEnd{0};
std::atomic<DWORD> trustedClientBase{0}; // exact SHA plus in-memory method bytes
struct Entry {DWORD rva; const char* hex; std::array<int,2> reloc;};
constexpr Entry entries[]={
 {0x63080,"558bec51a1ec200b1083783000568bf10f851a0200008b4d",{5,-1}},
 {0x647a0,"558bec83ec40a170cf081033c58945fca1f4e007105333db",{7,17}},
 {0x64a60,"558bec83ec14a170cf081033c58945fc8b450c5356578bf9",{7,-1}},
};
struct Bucket {std::atomic<DWORD> id{0}; std::atomic<DWORD> calls{0};};
struct Counters {
 std::atomic<DWORD> calls{0}, instances{0}, suspicious{0}, empty{0}, badCount{0}, badStride{0}, direct{0}, knownQueued{0}, other{0};
 std::atomic<DWORD> strideMin{0xffffffffu}, strideMax{0}, countMax{0}, flagsOr{0}, overflow{0};
 std::array<Bucket,16> threads{}, callers{};
};
Counters stats[3];
std::atomic<bool> observing{false};
// Only a same-thread RenderView scope. Not a native Present/frame identifier.
std::atomic<DWORD> nextView{0}, completedViews{0}, nestedViews{0}, viewOwner{0};
std::atomic<DWORD> inView[3]{}, outsideView[3]{};
thread_local DWORD viewSerial=0,viewDepth=0;
thread_local DWORD viewArg=0,viewHudArg=0,viewClearArg=0,viewDrawArg=0;
using View=void(__thiscall*)(void*,DWORD,DWORD,DWORD,DWORD);
View originalView=nullptr;
void __fastcall renderView(void* self,void*,DWORD a,DWORD b,DWORD c,DWORD d){
 const bool active=observing.load(std::memory_order_relaxed);
 if(!active){originalView(self,a,b,c,d);return;}
 if(viewDepth++==0){
  viewSerial=nextView.fetch_add(1,std::memory_order_relaxed)+1;
  viewArg=a;viewHudArg=b;viewClearArg=c;viewDrawArg=d;
  DWORD expected=0;viewOwner.compare_exchange_strong(expected,GetCurrentThreadId(),std::memory_order_relaxed);
 }else nestedViews.fetch_add(1,std::memory_order_relaxed);
 originalView(self,a,b,c,d);
 if(--viewDepth==0){completedViews.fetch_add(1,std::memory_order_relaxed);viewSerial=0;viewArg=viewHudArg=0;}
}

// Small immutable samples; never retain a game pointer for deferred reading.
// Array2 outer descriptors are 16 bytes; 96 is the inner instance stride.
struct RecordSample {
 std::atomic<bool> ready{false};
 DWORD kind=0,count=0,stride=0,flags=0,caller=0;
 DWORD info=0,context=0,record=0,bytes=0;
 DWORD outer=0,groupCount=0,header=0,hardware=0,pose=0,entity=0;
 DWORD lod=0,body=0,skin=0,checksum=0,version=0,bones=0,matrixCount=0,status=0;
 DWORD tick=0,groupIndex=0,instanceIndex=0,modelRenderable=0,instanceWord=0,invalidMatrices=0,view=0,depth=0;
 DWORD tailStatus=0,renderableVptr=0,modelRenderableVptr=0,clientVptrPair=0;
 DWORD handleStatus=0,clientClass=0,primaryVptr=0,observedRefHandle=0,
       observedRefEntry=0,observedRefSerial=0;
 std::array<unsigned char,96> data{};
 std::array<unsigned char,240> resourceHeader{};
 std::array<unsigned char,64> modelName{};
 std::array<unsigned char,16> hardwarePrefix{},bodypartPrefix{};
 std::array<unsigned char,216> bonePrefix{};
 DWORD resourceBytes=0,hardwareBytes=0,bodypartBytes=0,boneBytes=0;
 std::array<float,256*12> matrices{};
};
constexpr unsigned sampleLimit=96;
RecordSample samples[3][sampleLimit];
std::atomic<DWORD> sampleNext[3]{};
std::atomic<DWORD> sampleRejected[3]{};
std::atomic<DWORD> lastSampleTick[3]{};
std::atomic<bool> firstHit{false};
bool readBounded(DWORD address,void* out,DWORD size) noexcept{
 if(!studio_probe::pointer(address,size))return false;
 SIZE_T got=0;
 return ReadProcessMemory(GetCurrentProcess(),reinterpret_cast<const void*>(address),out,size,&got)&&got==size;
}
void captureSample(RecordSample& s,DWORD argA,DWORD argC,DWORD argD,unsigned index,bool resource=false,DWORD explicitGroup=0xffffffffu,DWORD explicitInstance=0xffffffffu) noexcept{
 // Status 4 = first matrix finite, 5 = bounded full header-sized range read and finite.
 // This diagnoses readable ranges, not allocator ownership or all-bone correctness.
 if(s.kind==0){
  if(!readBounded(argA,s.data.data(),36))return;
  s.bytes=36;s.status=2;s.header=studio_probe::word(s.data.data());
  s.hardware=studio_probe::word(s.data.data()+4);
  s.skin=studio_probe::word(s.data.data()+12);s.body=studio_probe::word(s.data.data()+16);
  s.entity=studio_probe::word(s.data.data()+24);s.lod=studio_probe::word(s.data.data()+28);
  s.pose=argC;
 }else if(s.kind==1){
  std::array<unsigned char,16> info{};
  if(!readBounded(argA,info.data(),16))return;
  s.header=studio_probe::word(info.data()+8);s.hardware=studio_probe::word(info.data()+12);
  s.groupCount=s.count;s.record=argD;s.status=1;
 }else{
  // Select one group within the observed outer count; no full traversal.
  std::array<unsigned char,16> outer{};s.groupIndex=explicitGroup==0xffffffffu?index%s.count:explicitGroup;
  if(s.groupIndex>=s.count)return;
  uint32_t selected=0;
  if(!studio_probe::indexedAddress(argD,s.groupIndex,16,16,selected))return;
  s.outer=selected;
  if(!readBounded(s.outer,outer.data(),16))return;
  const auto g=studio_probe::group(outer);
  s.header=g.header;s.hardware=g.hardware;s.record=g.records;s.groupCount=g.count;s.status=1;
  if(!studio_probe::validGroup(g))return;
 }
 if(s.kind){
  if(!s.groupCount||s.groupCount>4096)return;
  s.instanceIndex=explicitInstance==0xffffffffu?index%s.groupCount:explicitInstance;
  if(s.instanceIndex>=s.groupCount)return;
  uint32_t selected=0;
  if(!studio_probe::indexedAddress(s.record,s.instanceIndex,s.stride,s.stride,selected))return;
  s.record=selected;
  if(!readBounded(s.record,s.data.data(),s.stride))return;
  s.bytes=s.stride;s.status=2;
  s.lod=studio_probe::word(s.data.data());s.body=studio_probe::word(s.data.data()+4);
  s.skin=studio_probe::word(s.data.data()+8);s.pose=studio_probe::word(s.data.data()+12);
  if(s.kind==2){s.entity=studio_probe::word(s.data.data()+72);s.modelRenderable=studio_probe::word(s.data.data()+76);s.instanceWord=studio_probe::word(s.data.data()+84);}
 }
 if(s.lod>32||s.body>0x7fffffffu||s.skin>65535||!studio_probe::pointer(s.hardware,4))return;
 std::array<unsigned char,160> raw{};studio_probe::Header h{};
 if(!readBounded(s.header,raw.data(),160)||!studio_probe::header(raw,h))return;
 s.checksum=h.checksum;s.version=h.version;s.bones=h.bones;s.status=3;
 std::memcpy(s.modelName.data(),raw.data()+12,64);
 if(resource){
  // Copy only bounded candidate descriptors. Header-relative offsets must fit
  // the validated declared MDL length, and no embedded pointer is followed.
  if(h.length>=s.resourceHeader.size()&&readBounded(s.header,s.resourceHeader.data(),DWORD(s.resourceHeader.size()))){
   s.resourceBytes=DWORD(s.resourceHeader.size());
   auto relative=[&](DWORD offset,void* out,DWORD bytes)->bool{
    if(offset<160||offset>h.length||bytes>h.length-offset)return false;
    uint32_t at=0;return studio_probe::indexedAddress(s.header,1,offset,bytes,at)&&readBounded(at,out,bytes);
   };
   const DWORD boneOffset=studio_probe::word(s.resourceHeader.data()+160);
   if(relative(boneOffset,s.bonePrefix.data(),DWORD(s.bonePrefix.size())))s.boneBytes=DWORD(s.bonePrefix.size());
   const DWORD bodyCount=studio_probe::word(s.resourceHeader.data()+232);
   const DWORD bodyOffset=studio_probe::word(s.resourceHeader.data()+236);
   if(bodyCount&&bodyCount<=1024&&relative(bodyOffset,s.bodypartPrefix.data(),16))s.bodypartBytes=16;
  }
  if(readBounded(s.hardware,s.hardwarePrefix.data(),16))s.hardwareBytes=16;
 }
 // Source producer allocates header-sized matrices; runtime check is limited
 // to readability/finite values. Bone-to-world (single) is not pose-to-world.
 if(!readBounded(s.pose,s.matrices.data(),48)||!studio_probe::finiteMatrices(s.matrices.data(),1))return;
 s.matrixCount=1;s.status=4;
 if(!readBounded(s.pose,s.matrices.data(),s.bones*48u))return;
 s.matrixCount=s.bones;
 for(DWORD i=0;i<s.bones;++i)if(!studio_probe::finiteMatrices(s.matrices.data()+i*12,1))++s.invalidMatrices;
 if(!s.invalidMatrices)s.status=5;
}

// Bounded same-call client handle witness, reused by sparse samples and
// adjacent-view cohorts. It never invokes game interfaces.
void inspectClientTail(RecordSample& s,void* caller) noexcept {
 const DWORD at=reinterpret_cast<DWORD>(caller);
 const DWORD callsite=at>=studioBase&&at-studioBase<imageSize?
                       at-studioBase:0xffffffffu;
 DWORD renderable=0,modelRenderable=0;
 bool paired=false;
 if(s.kind==2){
  const auto c=studio_probe::classifyArray2Tail(
      s.kind,s.stride,s.flags,callsite,s.depth,s.data.data(),s.bytes);
  s.tailStatus=static_cast<DWORD>(c.status);
  if(c.status!=studio_probe::TailStatus::DirectCandidate)return;
  renderable=c.renderable;modelRenderable=c.modelRenderable;paired=true;
  if(!studio_probe::sameClientCompleteObject(renderable,modelRenderable)){
   s.handleStatus=static_cast<DWORD>(
       studio_probe::ClientHandleStatus::ObjectPointerMismatch);
   return;
  }
 }else if(s.kind==0){
  renderable=studio_probe::classifySingleRenderable(
      s.kind,s.bytes,callsite,s.depth,s.data.data());
  if(!renderable)return;
  s.tailStatus=static_cast<DWORD>(studio_probe::TailStatus::SingleCandidate);
 }else return;

 const DWORD base=trustedClientBase.load(std::memory_order_acquire);
 const DWORD begin=clientRdataBegin.load(std::memory_order_acquire);
 const DWORD end=clientRdataEnd.load(std::memory_order_acquire);
 if(!base||!begin||!end||
    !readBounded(renderable,&s.renderableVptr,4)||
    !studio_probe::inVerifiedClientRdata(s.renderableVptr,begin,end))
  return;
 if(paired){
  if(!readBounded(modelRenderable,&s.modelRenderableVptr,4)||
     !studio_probe::inVerifiedClientRdata(s.modelRenderableVptr,begin,end))
   return;
  s.clientVptrPair=1;
 }
 // Both paths converge on the same *exact* pinned primary vtable and
 // byte-for-byte GetIClientUnknown/GetRefEHandle implementations.
 const auto* cls=paired?
     studio_probe::matchPinnedClientClass(
         base,s.renderableVptr,s.modelRenderableVptr):
     studio_probe::matchPinnedRenderableClass(base,s.renderableVptr);
 s.handleStatus=static_cast<DWORD>(studio_probe::ClientHandleStatus::WrongClass);
 if(!cls)return;
 s.clientClass=cls->id;
 const uint64_t object=uint64_t(renderable)-
                       studio_probe::clientRenderableThisOffset;
 const uint64_t field=object+studio_probe::clientRefEHandleFieldOffset;
 s.handleStatus=static_cast<DWORD>(
     studio_probe::ClientHandleStatus::BadObjectAddress);
 if(object<0x10000u||field>0xfffffffbu||
    !studio_probe::pointer(DWORD(object),4)||
    !studio_probe::pointer(DWORD(field),4)||
    !readBounded(DWORD(object),&s.primaryVptr,4))
  return;
 s.handleStatus=static_cast<DWORD>(
     studio_probe::ClientHandleStatus::PrimaryVptrMismatch);
 if(uint64_t(base)+cls->primaryRva!=s.primaryVptr)return;
 DWORD getUnknown=0,getHandle=0;
 s.handleStatus=static_cast<DWORD>(
     studio_probe::ClientHandleStatus::MethodTableMismatch);
 if(!studio_probe::pointer(s.primaryVptr+8u,4)||
    !readBounded(s.renderableVptr,&getUnknown,4)||
    !readBounded(s.primaryVptr+8u,&getHandle,4)||
    uint64_t(base)+studio_probe::clientGetUnknownRva!=getUnknown||
    uint64_t(base)+studio_probe::clientGetHandleRva!=getHandle)
  return;
 DWORD raw=0xffffffffu;
 s.handleStatus=static_cast<DWORD>(studio_probe::ClientHandleStatus::BadHandle);
 if(!readBounded(DWORD(field),&raw,4)||
    !studio_probe::validClientRefHandle(raw))return;
 s.observedRefHandle=raw;
 s.observedRefEntry=raw&0xfffu;
 s.observedRefSerial=raw>>12;
 s.handleStatus=static_cast<DWORD>(
     studio_probe::ClientHandleStatus::FieldObserved);
}
void sample(unsigned kind,DWORD info,DWORD context,DWORD count,DWORD record,DWORD stride,DWORD flags,void* caller,DWORD singlePose=0) noexcept{
#ifdef LDGF_C32_STREAM_ONLY
 return; // No independent raw sample collection in the stream-only plugin.
#endif
 if(!observing.load(std::memory_order_relaxed)||kind>2)return;
 if(sampleNext[kind].load(std::memory_order_relaxed)>=sampleLimit)return;
 if(!count||count>4096||(kind&&stride!=(kind==1?72u:96u)))return;
 // Spread diagnostic samples across time; never allocate on the render thread.
 DWORD now=GetTickCount(),old=lastSampleTick[kind].load(std::memory_order_relaxed);
 if(old&&DWORD(now-old)<750u)return;
 if(!lastSampleTick[kind].compare_exchange_strong(old,now,std::memory_order_relaxed))return;
 DWORD index=sampleNext[kind].fetch_add(1,std::memory_order_relaxed);if(index>=sampleLimit)return;
 auto& s=samples[kind][index];s.kind=kind;s.count=count;s.stride=stride;s.flags=flags;
 s.caller=reinterpret_cast<DWORD>(caller);s.info=info;s.context=context;s.record=record;
 s.tick=now;s.view=viewSerial;s.depth=viewDepth;captureSample(s,info,singlePose,record,index,true);
 inspectClientTail(s,caller);
 if(s.status!=5)sampleRejected[kind].fetch_add(1,std::memory_order_relaxed);
 s.ready.store(true,std::memory_order_release);
}
void dumpSamples(FILE* f){
#ifdef LDGF_C32_STREAM_ONLY
 return;
#endif
 static bool emitted[3][sampleLimit]{};
 for(unsigned k=0;k<=2;++k){
  for(unsigned i=0;i<sampleLimit;++i){
   auto& s=samples[k][i];if(emitted[k][i]||!s.ready.load(std::memory_order_acquire))continue;
   emitted[k][i]=true;
   std::fprintf(f,"SAMPLE kind=%lu index=%u status=%lu count=%lu group_count=%lu stride=%lu flags=%08lx header=%08lx hardware=%08lx outer=%08lx record=%08lx pose=%08lx entity=%08lx lod=%lu body=%lu skin=%lu checksum=%08lx version=%lu bones=%lu bytes=%lu data=",s.kind,i,s.status,s.count,s.groupCount,s.stride,s.flags,s.header,s.hardware,s.outer,s.record,s.pose,s.entity,s.lod,s.body,s.skin,s.checksum,s.version,s.bones,s.bytes);
   for(DWORD j=0;j<s.bytes;++j)std::fprintf(f,"%02x",unsigned(s.data[j]));
   std::fprintf(f," view=%lu view_depth=%lu tick=%lu group_index=%lu instance_index=%lu model_renderable=%08lx instance_word=%08lx invalid_matrices=%lu matrix_space=%s matrix_count=%lu tail_status=%lu client_vptr_pair=%lu renderable_vptr=%08lx model_renderable_vptr=%08lx identity_verified=0 handle_status=%lu client_class=%lu primary_vptr=%08lx ref_handle=%08lx ref_entry=%lu ref_serial=%lu matrix=",s.view,s.depth,s.tick,s.groupIndex,s.instanceIndex,s.modelRenderable,s.instanceWord,s.invalidMatrices,s.kind?"pose_to_world_candidate":"bone_to_world_candidate",s.matrixCount,s.tailStatus,s.clientVptrPair,s.renderableVptr,s.modelRenderableVptr,s.handleStatus,s.clientClass,s.primaryVptr,s.observedRefHandle,s.observedRefEntry,s.observedRefSerial);
   for(DWORD j=0;j<s.matrixCount*12;++j)std::fprintf(f,"%.7g,",double(s.matrices[j]));
   std::fprintf(f,"\n");
   std::fprintf(f,"RESOURCE kind=%u index=%u checksum=%08lx header_bytes=%lu header=",k,i,s.checksum,s.resourceBytes);
   for(DWORD j=0;j<s.resourceBytes;++j)std::fprintf(f,"%02x",unsigned(s.resourceHeader[j]));
   std::fprintf(f," hardware_bytes=%lu hardware=",s.hardwareBytes);
   for(DWORD j=0;j<s.hardwareBytes;++j)std::fprintf(f,"%02x",unsigned(s.hardwarePrefix[j]));
   std::fprintf(f," bone_bytes=%lu bone=",s.boneBytes);
   for(DWORD j=0;j<s.boneBytes;++j)std::fprintf(f,"%02x",unsigned(s.bonePrefix[j]));
   std::fprintf(f," bodypart_bytes=%lu bodypart=",s.bodypartBytes);
   for(DWORD j=0;j<s.bodypartBytes;++j)std::fprintf(f,"%02x",unsigned(s.bodypartPrefix[j]));
   std::fprintf(f,"\n");
  }
  std::fprintf(f,"SAMPLE_SUMMARY kind=%u attempted=%lu incomplete=%lu\n",k,sampleNext[k].load(),sampleRejected[k].load());
 }
 std::fflush(f);
}

// Three short bursts of consecutive OUTER RenderView scopes. Every record is
// immutable after publication; only the view's owning thread writes its slot.
// No game addresses retained for later dereference. Compact hash is a change
// detector, not proof of equality or a stable identity.
#include "native_scene.inc"
constexpr unsigned burstViews=8,cohortViews=48,cohortCap=32,cohortMatrixCap=4096;
struct CohortRecord {
 std::atomic<bool> ready{false};
 DWORD entity=0,handleWord=0,header=0,hardware=0,checksum=0,lod=0,skin=0,body=0;
 DWORD status=0,bones=0,flags=0,group=0,instance=0,invalid=0,pose=0;
 DWORD handleStatus=0,clientClass=0,refHandle=0,refEntry=0,refSerial=0;
 uint32_t paletteHash=0;
 DWORD matrixOffset=0,matrixCount=0;
 std::array<unsigned char,64> modelName{};
 float root[12]{};
};
struct CohortView {
 std::atomic<bool> ready{false};
 DWORD serial=0,tid=0,tick=0,clearArg=0,drawArg=0,viewBytes=0,hudBytes=0;
 std::array<unsigned char,112> viewRaw{},hudRaw{};
 DWORD calls[3]{},used[3]{};
 NativeScene native[3][2];
 CohortRecord records[3][cohortCap];
 DWORD matrixUsed=0;
 DWORD bridgePoses[3]{};
 std::array<float,cohortMatrixCap*12> matrices{};
};
CohortView cohorts[cohortViews];
std::atomic<DWORD> cohortBase{0};
int cohortSlot(DWORD serial,DWORD base) noexcept {
 if(!base||serial<base)return -1;
 DWORD delta=serial-base;
 constexpr DWORD offsets[]={0,120,600,1800,3600,7200};
 for(unsigned i=0;i<6;++i)if(delta>=offsets[i]&&delta-offsets[i]<burstViews)
  return int(i*burstViews+delta-offsets[i]);
 return -1;
}
void cohort(unsigned kind,DWORD a,DWORD c,DWORD d,DWORD stride,DWORD flags,DWORD singlePose=0,void* caller=nullptr,ldgf_bridge::StudioDraw* bracket=nullptr) noexcept{
 if(!observing.load(std::memory_order_relaxed)||viewDepth!=1||!viewSerial||kind>2||!c||c>4096)return;
 if(kind&&stride!=(kind==1?72u:96u))return;
 DWORD base=cohortBase.load(std::memory_order_relaxed);
 if(!base){DWORD zero=0;cohortBase.compare_exchange_strong(zero,viewSerial,std::memory_order_relaxed);base=cohortBase.load(std::memory_order_relaxed);}
 int slot=cohortSlot(viewSerial,base);if(slot<0)return;
 auto& v=cohorts[slot];
#ifdef LDGF_C32_STREAM_ONLY
 // One camera per sampled outer view. A second camera would reset the
 // Host envelope and make the trajectory ambiguous (cameraSince != 1).
 if(kind==1||GetCurrentThreadId()!=viewOwner.load()||
    nativeDeviceThread.load()!=GetCurrentThreadId())return;
 if(!v.ready.load()){
  v.serial=viewSerial;v.tid=GetCurrentThreadId();
  captureNative(v.native[0][0],viewSerial,kind,1,flags);
  v.ready.store(true);
 }
 if(v.serial!=viewSerial||v.tid!=GetCurrentThreadId()||
    v.native[0][0].deviceStatus!=4||v.native[0][0].epoch!=nativeDeviceEpoch.load()||
    v.native[0][0].device!=nativeDevice.load()||bridgeMode.load()!=1)return;
#endif
 if(!v.ready.load(std::memory_order_relaxed)){
  v.serial=viewSerial;v.tid=GetCurrentThreadId();v.tick=GetTickCount();
  v.clearArg=viewClearArg;v.drawArg=viewDrawArg;
  if(readBounded(viewArg,v.viewRaw.data(),112))v.viewBytes=112;
  if(readBounded(viewHudArg,v.hudRaw.data(),112))v.hudBytes=112;
  v.ready.store(true,std::memory_order_release);
 }
 // At most 24 single calls, 8 first-array calls (2 instances per call),
 // and 4 second-array calls (up to 8 groups, first instance per group).
 constexpr DWORD callCap[]={24,8,4};
 if(v.calls[kind]>=callCap[kind]||v.used[kind]>=cohortCap)return;
 ++v.calls[kind];
#ifndef LDGF_C32_STREAM_ONLY
 if(v.calls[kind]==1||v.calls[kind]==callCap[kind])captureNative(v.native[kind][v.calls[kind]==1?0:1],viewSerial,kind,v.calls[kind],flags);
#endif
 DWORD groups=kind==2?(std::min)(c,8ul):1;
 DWORD instances=kind==1?(std::min)(c,2ul):1;
 for(DWORD g=0;g<groups;++g)for(DWORD i=0;i<instances;++i){
  if(v.used[kind]>=cohortCap)return;
  auto& out=v.records[kind][v.used[kind]++];
  RecordSample tmp;tmp.kind=kind;tmp.count=c;tmp.stride=stride;tmp.flags=flags;
  tmp.caller=reinterpret_cast<DWORD>(caller);
  // COHORT runs inside the same-thread outer RenderView. The shared
  // fail-closed tail gate requires this scope; default zero rejects all.
  tmp.depth=viewDepth;tmp.view=viewSerial;
  captureSample(tmp,a,singlePose,d,0,false,g,i);
  if(kind==0||kind==2)inspectClientTail(tmp,caller);
#ifdef LDGF_C32_STREAM_ONLY
  if(v.bridgePoses[kind]<4&&tmp.handleStatus==static_cast<DWORD>(studio_probe::ClientHandleStatus::FieldObserved)
      &&ldgf_bridge::validRefEHandle(tmp.observedRefHandle)&&bridgePose(tmp,viewSerial,bracket))
    ++v.bridgePoses[kind];
  if(v.bridgePoses[kind]>=4)return;
  continue;
#endif
  out.handleStatus=tmp.handleStatus;out.clientClass=tmp.clientClass;
  out.refHandle=tmp.observedRefHandle;out.refEntry=tmp.observedRefEntry;
  out.refSerial=tmp.observedRefSerial;
  out.entity=tmp.entity;out.handleWord=tmp.instanceWord;out.header=tmp.header;out.hardware=tmp.hardware;out.checksum=tmp.checksum;
  out.lod=tmp.lod;out.skin=tmp.skin;out.body=tmp.body;out.status=tmp.status;out.bones=tmp.bones;
  out.flags=flags;out.group=g;out.instance=i;out.invalid=tmp.invalidMatrices;out.pose=tmp.pose;
  if(tmp.status>=4){std::memcpy(out.root,tmp.matrices.data(),sizeof(out.root));}
  if(tmp.status==5){
   const unsigned char* p=reinterpret_cast<const unsigned char*>(tmp.matrices.data());
   uint32_t h=2166136261u;
   for(DWORD j=0;j<tmp.bones*48u;++j){h^=p[j];h*=16777619u;}
   out.paletteHash=h;
   out.modelName=tmp.modelName;
   // Publish immutable arena slices together with the record.
   if(kind!=1&&tmp.entity&&tmp.bones<=cohortMatrixCap-v.matrixUsed){
    out.matrixOffset=v.matrixUsed;out.matrixCount=tmp.bones;
    std::memcpy(v.matrices.data()+v.matrixUsed*12,tmp.matrices.data(),tmp.bones*48u);
    v.matrixUsed+=tmp.bones;
    // At most four published poses per supported path per cohort view.
    if(v.bridgePoses[kind]<4&&bridgePose(tmp,viewSerial))++v.bridgePoses[kind];
   }
  }
  out.ready.store(true,std::memory_order_release);
 }
}
void dumpCohorts(FILE* f){
#ifdef LDGF_C32_STREAM_ONLY
 return;
#endif
 static bool viewsEmitted[cohortViews]{},recordsEmitted[cohortViews][3][cohortCap]{};
 for(unsigned s=0;s<cohortViews;++s){
  auto& v=cohorts[s];if(!v.ready.load(std::memory_order_acquire))continue;
  if(!viewsEmitted[s]){
   viewsEmitted[s]=true;
   std::fprintf(f,"COHORT_VIEW slot=%u view=%lu thread=%lu tick=%lu clear_arg=%08lx draw_arg=%08lx view_bytes=%lu view_raw=",s,v.serial,v.tid,v.tick,v.clearArg,v.drawArg,v.viewBytes);
   for(DWORD j=0;j<v.viewBytes;++j)std::fprintf(f,"%02x",unsigned(v.viewRaw[j]));
   std::fprintf(f," hud_bytes=%lu hud_raw=",v.hudBytes);
   for(DWORD j=0;j<v.hudBytes;++j)std::fprintf(f,"%02x",unsigned(v.hudRaw[j]));
   std::fprintf(f,"\n");
  }
  for(unsigned k=0;k<3;++k)for(unsigned i=0;i<2;++i)dumpNative(f,v.native[k][i]);
  for(unsigned k=0;k<3;++k)for(unsigned i=0;i<cohortCap;++i){
   auto& x=v.records[k][i];if(recordsEmitted[s][k][i]||!x.ready.load(std::memory_order_acquire))continue;
   recordsEmitted[s][k][i]=true;
   std::fprintf(f,"COHORT view=%lu kind=%u index=%u status=%lu entity=%08lx handle_word=%08lx header=%08lx hardware=%08lx checksum=%08lx lod=%lu body=%lu skin=%lu bones=%lu flags=%08lx group=%lu instance=%lu pose=%08lx invalid=%lu hash=%08x handle_status=%lu client_class=%lu ref_handle=%08lx ref_entry=%lu ref_serial=%lu root=",v.serial,k,i,x.status,x.entity,x.handleWord,x.header,x.hardware,x.checksum,x.lod,x.body,x.skin,x.bones,x.flags,x.group,x.instance,x.pose,x.invalid,unsigned(x.paletteHash),x.handleStatus,x.clientClass,x.refHandle,x.refEntry,x.refSerial);
   if(x.status>=4)for(float z:x.root)std::fprintf(f,"%.7g,",double(z));
   std::fprintf(f," tick=%lu matrix_count=%lu name_hex=",v.tick,x.matrixCount);
   for(auto z:x.modelName)std::fprintf(f,"%02x",unsigned(z));
   std::fprintf(f," matrix=");
   for(DWORD j=0;j<x.matrixCount*12;++j)std::fprintf(f,"%.9g,",double(v.matrices[x.matrixOffset*12+j]));
   std::fprintf(f,"\n");
  }
 }
 std::fflush(f);
}

HMODULE self=nullptr;
std::atomic<bool> started{false};
using Single=void(__thiscall*)(void*,DWORD,DWORD,DWORD,DWORD,DWORD);
using Array=void(__thiscall*)(void*,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD);
Single originalSingle=nullptr;
Array originalArray=nullptr, originalArray2=nullptr;
void maxValue(std::atomic<DWORD>& a,DWORD v) noexcept {
 DWORD old=a.load(std::memory_order_relaxed);
 while(old<v&&!a.compare_exchange_weak(old,v,std::memory_order_relaxed)){}
}
void minValue(std::atomic<DWORD>& a,DWORD v) noexcept {
 DWORD old=a.load(std::memory_order_relaxed);
 while(old>v&&!a.compare_exchange_weak(old,v,std::memory_order_relaxed)){}
}
void addBucket(std::array<Bucket,16>& buckets,DWORD id,Counters& c) noexcept {
 if(!id)id=0xffffffffu;
 for(auto& b:buckets){
  DWORD old=b.id.load(std::memory_order_relaxed);
  if(old==id||(old==0&&b.id.compare_exchange_strong(old,id,std::memory_order_relaxed))||old==id){
   b.calls.fetch_add(1,std::memory_order_relaxed);return;
  }
 }
 c.overflow.fetch_add(1,std::memory_order_relaxed);
}
void observe(unsigned kind,DWORD count,DWORD stride,DWORD flags,void* caller) noexcept {
 if(!observing.load(std::memory_order_relaxed))return;
 if(!firstHit.load(std::memory_order_relaxed))firstHit.store(true,std::memory_order_release);
 auto& c=stats[kind];
 (viewSerial?inView[kind]:outsideView[kind]).fetch_add(1,std::memory_order_relaxed);
 c.calls.fetch_add(1,std::memory_order_relaxed);
 if(count>0&&count<=65536){c.instances.fetch_add(count,std::memory_order_relaxed);maxValue(c.countMax,count);}
 else if(!count)c.empty.fetch_add(1,std::memory_order_relaxed);
 else {c.badCount.fetch_add(1,std::memory_order_relaxed);c.suspicious.fetch_add(1,std::memory_order_relaxed);}
 if(kind){
  if(stride>0&&stride<=65536){minValue(c.strideMin,stride);maxValue(c.strideMax,stride);}
  else {c.badStride.fetch_add(1,std::memory_order_relaxed);c.suspicious.fetch_add(1,std::memory_order_relaxed);}
 }
 c.flagsOr.fetch_or(flags,std::memory_order_relaxed);
 DWORD addr=reinterpret_cast<DWORD>(caller);
 DWORD rva=addr>=studioBase&&addr-studioBase<imageSize?addr-studioBase:0xffffffffu;
 constexpr DWORD direct[]={0x6a35d,0x6a5d1,0x6a7a1};
 if(rva==direct[kind])c.direct.fetch_add(1,std::memory_order_relaxed);
 else if(kind==2&&rva==0x681ce)c.knownQueued.fetch_add(1,std::memory_order_relaxed);
 else c.other.fetch_add(1,std::memory_order_relaxed);
 addBucket(c.threads,GetCurrentThreadId(),c);
 addBucket(c.callers,rva,c);
}
void __fastcall single(void* s,void*,DWORD a,DWORD b,DWORD c,DWORD d,DWORD e){
 sample(0,a,b,1,0,0,e,_ReturnAddress(),c);
#ifdef LDGF_C32_STREAM_ONLY
 ldgf_bridge::StudioDraw mark{};
 cohort(0,a,1,0,0,e,c,_ReturnAddress(),&mark);
 observe(0,1,0,e,_ReturnAddress());
 static ldgf_bridge::StudioViewBudget budget124;
 const auto epoch=nativeDeviceEpoch.load();
 auto send=[&](uint32_t type){
  BridgeLease lease;
  return nativeDeviceEpoch.load()==epoch&&lease.open(nativeDevice.load(),GetCurrentThreadId())&&
         lease.send(type,&mark,sizeof(mark));
 };
 bool began=budget124.take(mark.view)&&send(ldgf_bridge::StudioBegin120);
 originalSingle(s,a,b,c,d,e);
 if(began)send(ldgf_bridge::StudioEnd120);
#else
 cohort(0,a,1,0,0,e,c,_ReturnAddress());observe(0,1,0,e,_ReturnAddress());originalSingle(s,a,b,c,d,e);
#endif
}
void __fastcall array1(void* s,void*,DWORD a,DWORD b,DWORD c,DWORD d,DWORD e,DWORD f){
 sample(1,a,b,c,d,e,f,_ReturnAddress());cohort(1,a,c,d,e,f);observe(1,c,e,f,_ReturnAddress());originalArray(s,a,b,c,d,e,f);
}
void __fastcall array2(void* s,void*,DWORD a,DWORD b,DWORD c,DWORD d,DWORD e,DWORD f){
 sample(2,a,b,c,d,e,f,_ReturnAddress());cohort(2,a,c,d,e,f,0,_ReturnAddress());observe(2,c,e,f,_ReturnAddress());originalArray2(s,a,b,c,d,e,f);
}
int digit(char c){return c>='0'&&c<='9'?c-'0':c-'a'+10;}
bool checkFile(HMODULE mod,const char* hashText=expectedHash){
 wchar_t path[32768]{};
 DWORD len=GetModuleFileNameW(mod,path,static_cast<DWORD>(std::size(path)));
 if(!len||len>=std::size(path))return false;
 HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(file==INVALID_HANDLE_VALUE)return false;
 BCRYPT_ALG_HANDLE alg=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;
 std::array<unsigned char,32> digest{};
 bool ok=BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)==0;
 if(ok)ok=BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0)==0;
 unsigned char buf[16384];DWORD n=0;
 if(ok)for(;;){
  if(!ReadFile(file,buf,sizeof(buf),&n,nullptr)){ok=false;break;}
  if(!n)break;
  if(BCryptHashData(hash,buf,n,0)!=0){ok=false;break;}
 }
 if(ok)ok=BCryptFinishHash(hash,digest.data(),static_cast<ULONG>(digest.size()),0)==0;
 if(hash)BCryptDestroyHash(hash);if(alg)BCryptCloseAlgorithmProvider(alg,0);CloseHandle(file);
 if(!ok)return false;
 for(size_t i=0;i<digest.size();++i)if(digest[i]!=(digit(hashText[2*i])*16+digit(hashText[2*i+1])))return false;
 return true;
}
bool checkEntry(const Entry& e,DWORD base=0){
 if(!base)base=studioBase;
 constexpr size_t n=24;
 // 24-byte exact comparison, including HIGHLOW relocated words.
 unsigned char expected[n]{},actual[n]{};
 if(std::strlen(e.hex)!=2*n)return false;
 for(size_t i=0;i<n;++i)expected[i]=static_cast<unsigned char>(digit(e.hex[2*i])*16+digit(e.hex[2*i+1]));
 for(int at:e.reloc)if(at>=0){
  DWORD v;std::memcpy(&v,expected+at,4);v+=base-preferredBase;std::memcpy(expected+at,&v,4);
 }
 SIZE_T got=0;
 void* addr=reinterpret_cast<void*>(base+e.rva);
 MEMORY_BASIC_INFORMATION info{};
 if(!VirtualQuery(addr,&info,sizeof(info))||info.State!=MEM_COMMIT||
    info.AllocationBase!=reinterpret_cast<void*>(base)||info.Protect&PAGE_GUARD)return false;
 DWORD access=info.Protect&0xff;
 if(access!=PAGE_EXECUTE_READ&&access!=PAGE_EXECUTE_READWRITE&&access!=PAGE_EXECUTE_WRITECOPY)return false;
 return ReadProcessMemory(GetCurrentProcess(),addr,actual,n,&got)&&got==n&&std::memcmp(expected,actual,n)==0;
}
void report(FILE* f,unsigned second){
#ifdef LDGF_C32_STREAM_ONLY
 std::fprintf(f,"LDGF_C48_STUDIO run=%016llx packet=%016llx\n",c48_stamp::process(),
  static_cast<unsigned long long>(c48_stamp::first.load()));
 std::fprintf(f,"LDGF_C32_STUDIO stream_only=1 max_views=48 camera_limit=1\n");
#endif
 std::fprintf(f,"BRIDGE t=%u mode=%lu sent=%lu failed=%lu\n",second,bridgeMode.load(),bridgeSent.load(),bridgeFailed.load());
 std::fprintf(f,"VIEW t=%u started=%lu completed=%lu nested=%lu owner=%lu inside=%lu,%lu,%lu outside=%lu,%lu,%lu\n",second,nextView.load(),completedViews.load(),nestedViews.load(),viewOwner.load(),inView[0].load(),inView[1].load(),inView[2].load(),outsideView[0].load(),outsideView[1].load(),outsideView[2].load());
 for(unsigned i=0;i<3;++i){
  auto& c=stats[i];
  std::fprintf(f,"t=%u kind=%u calls=%lu items=%lu invalid=%lu empty=%lu bad_count=%lu bad_stride=%lu direct=%lu queued_known=%lu other=%lu stride_min=%lu stride_max=%lu count_max=%lu flags_or=%08lx overflow=%lu threads=",second,i,c.calls.load(),c.instances.load(),c.suspicious.load(),c.empty.load(),c.badCount.load(),c.badStride.load(),c.direct.load(),c.knownQueued.load(),c.other.load(),c.strideMin.load(),c.strideMax.load(),c.countMax.load(),c.flagsOr.load(),c.overflow.load());
  for(auto& v:c.threads)if(auto id=v.id.load())std::fprintf(f,"%lu:%lu,",id,v.calls.load());
  std::fprintf(f," callers=");
  for(auto& v:c.callers)if(auto id=v.id.load())std::fprintf(f,"%08lx:%lu,",id,v.calls.load());
  std::fprintf(f,"\n");
 }
 std::fflush(f);
}
DWORD WINAPI worker(void*){
 // Pin the observer for the process lifetime; no mid-game unload or detour removal.
 HMODULE pinned=nullptr;
 if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
                        reinterpret_cast<LPCWSTR>(&worker),&pinned))return 0;
 wchar_t path[32768]{};
 DWORD len=GetModuleFileNameW(self,path,static_cast<DWORD>(std::size(path)));
 if(!len||len>=std::size(path))return 0;
 wchar_t* tail=wcsrchr(path,L'\\');if(!tail)return 0;
 const size_t remaining=std::size(path)-static_cast<size_t>(tail+1-path);
 if(wcscpy_s(tail+1,remaining,L"LDGF-Studio-Observer.log"))return 0;
 FILE* f=nullptr;if(_wfopen_s(&f,path,L"w")||!f)return 0;
 std::fprintf(f,"LDGF_STUDIO_OBSERVER schema=15 x86 observer_only=1 loader=l4n\n");std::fflush(f);
 HMODULE studio=nullptr;
 for(unsigned n=0;n<120&&!studio;++n){studio=GetModuleHandleW(L"studiorender.dll");if(!studio)Sleep(500);}
 if(!studio||!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN,L"studiorender.dll",&studio)||!checkFile(studio)){
  std::fprintf(f,"REFUSED module_missing_or_sha_mismatch\n");std::fclose(f);return 0;
 }
 studioBase=reinterpret_cast<DWORD>(studio);
 for(const auto& e:entries)if(!checkEntry(e)){
  std::fprintf(f,"REFUSED entry_mismatch rva=%08lx\n",e.rva);std::fclose(f);return 0;
 }
 auto mh=MH_Initialize();
 if(mh!=MH_OK){std::fprintf(f,"REFUSED init=%d\n",int(mh));std::fclose(f);return 0;}
 void* hooks[]={reinterpret_cast<void*>(&single),reinterpret_cast<void*>(&array1),reinterpret_cast<void*>(&array2)};
 void** originals[]={reinterpret_cast<void**>(&originalSingle),reinterpret_cast<void**>(&originalArray),reinterpret_cast<void**>(&originalArray2)};
 unsigned created=0;
 for(unsigned i=0;i<3;++i){
  mh=MH_CreateHook(reinterpret_cast<void*>(studioBase+entries[i].rva),hooks[i],originals[i]);
  if(mh!=MH_OK)break;
  ++created;
 }
 if(created==3)for(const auto& e:entries)if((mh=MH_QueueEnableHook(reinterpret_cast<void*>(studioBase+e.rva)))!=MH_OK)break;
 // Recheck immediately before applying, to avoid chaining an already patched entry.
 bool unchanged=true;for(const auto& e:entries)unchanged&=checkEntry(e);
 if(created!=3||mh!=MH_OK||!unchanged){
  std::fprintf(f,"REFUSED prepare=%d created=%u unchanged=%d\n",int(mh),created,int(unchanged));
  MH_Uninitialize();std::fclose(f);return 0;
 }
 mh=MH_ApplyQueued();
 if(mh!=MH_OK){
  // ApplyQueued can partially succeed; leave pinned trampolines valid, observation off.
  std::fprintf(f,"REFUSED enable=%d observation_off=1 restart_required=1\n",int(mh));std::fclose(f);return 0;
 }
 // Optional view hook: pinned client disk fingerprint and exact first 24
 // bytes (no relocations within this prefix). A conflict does not block Studio.
 constexpr Entry viewEntry{0x1d6e00,"558bec81ec380200005356578bd933f6568d8bac020000e8",{-1,-1}};
 HMODULE client=nullptr;
 for(unsigned n=0;n<60&&!client;++n){client=GetModuleHandleW(L"client.dll");if(!client)Sleep(500);}
 bool viewReady=false;
 const bool clientShaMatched=client&&
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN,L"client.dll",&client)&&
    checkFile(client,"4d01ed9fb856d57ce549b8587c386f361083ee581b001295fac0eff4c835d52d");
 if(clientShaMatched){
  // SHA-locked client PE32 .rdata RVA/virtual length; no virtual calls.
  const uint64_t b=static_cast<uint32_t>(reinterpret_cast<DWORD>(client));
  if(b+0x529000ull+0x192beeull<=0xffffffffull){
   clientRdataEnd.store(DWORD(b+0x529000ull+0x192beeull),std::memory_order_release);
   clientRdataBegin.store(DWORD(b+0x529000ull),std::memory_order_release);
   // Pin exact in-memory code of the two methods before ever reading
   // CBaseHandle layout from a sampled object. A detour fails closed.
   constexpr unsigned char unknownCode[]={0x8d,0x41,0xfc,0xc3};
   constexpr unsigned char handleCode[]={0x8d,0x81,0x78,0x01,0,0,0xc3};
   unsigned char actualUnknown[sizeof(unknownCode)]{};
   unsigned char actualHandle[sizeof(handleCode)]{};
   if(readBounded(DWORD(b+studio_probe::clientGetUnknownRva),
                  actualUnknown,DWORD(sizeof(actualUnknown)))&&
      readBounded(DWORD(b+studio_probe::clientGetHandleRva),
                  actualHandle,DWORD(sizeof(actualHandle)))&&
      !std::memcmp(actualUnknown,unknownCode,sizeof(unknownCode))&&
      !std::memcmp(actualHandle,handleCode,sizeof(handleCode)))
     trustedClientBase.store(DWORD(b),std::memory_order_release);
  }
 }
 if(clientShaMatched&&checkEntry(viewEntry,reinterpret_cast<DWORD>(client))){
  void* target=reinterpret_cast<void*>(reinterpret_cast<DWORD>(client)+viewEntry.rva);
  auto vs=MH_CreateHook(target,reinterpret_cast<void*>(&renderView),reinterpret_cast<void**>(&originalView));
  if(vs==MH_OK&&checkEntry(viewEntry,reinterpret_cast<DWORD>(client)))vs=MH_EnableHook(target);
  else if(vs==MH_OK)vs=MH_ERROR_UNSUPPORTED_FUNCTION;
  viewReady=vs==MH_OK;
  std::fprintf(f,"VIEW_BIND status=%d enabled=%d client_handle_code_match=%d\n",int(vs),int(viewReady),trustedClientBase.load()!=0);
 }else std::fprintf(f,"VIEW_BIND refused=1 client_handle_code_match=%d\n",trustedClientBase.load()!=0);
 HMODULE engine=GetModuleHandleW(L"engine.dll");
 if(engine&&GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN,L"engine.dll",&engine)&&checkFile(engine,"d451800729322f25bfc65d58a408edb4f4243a8ea8c26fabccbba4bc7ecc1db3"))nativeEngine.store(reinterpret_cast<DWORD>(engine),std::memory_order_release);
 std::fprintf(f,"NATIVE_BIND engine_sha_match=%d\n",nativeEngine.load()!=0);
 std::fprintf(f,"READY all_three_consumers=1 wait_first_hit_seconds=900 observe_seconds=180\nITEM_UNITS kind0=single kind1=instance kind2=group\n");std::fflush(f);
 observing.store(true,std::memory_order_release);
 unsigned waited=0;
 while(!firstHit.load(std::memory_order_acquire)&&waited<900){Sleep(1000);++waited;if(waited%30==0){std::fprintf(f,"WAIT_FIRST_HIT seconds=%u\n",waited);std::fflush(f);}}
 if(!firstHit.load(std::memory_order_acquire)){
  observing.store(false,std::memory_order_release);std::fprintf(f,"DONE no_model_calls=1 restart_to_remove=1\n");std::fclose(f);return 0;
 }
 std::fprintf(f,"FIRST_HIT startup_wait_seconds=%u\n",waited);std::fflush(f);
 for(unsigned i=1;i<=180;++i){Sleep(1000);if(i%5==0||i==1)report(f,i);if(i==1||i%5==0){dumpSamples(f);dumpCohorts(f);}}
 observing.store(false,std::memory_order_release);
 report(f,180);dumpSamples(f);dumpCohorts(f);std::fprintf(f,"DONE restart_to_remove=1\n");std::fclose(f);return 0;
}
}
namespace {
// MSVC x86 L4N interface v2: matches Visual's nine-slot layout.
class PluginV1 {
public:
 virtual ~PluginV1()=default;
 virtual unsigned int GetInterfaceVersion(){return 2;}
 virtual const char* GetName(){return "LDGFStudioObserver";}
 virtual const char* GetVersion(){return "0.2.5";}
 virtual void OnModuleLoaded(const char*,std::uintptr_t){}
 virtual void OnGameLaunch(){}
 virtual void OnD3DCreated(void*){}
 virtual void OnD3DDeviceCreated(void*,bool){}
};
class Plugin final:public PluginV1 {
public:
 virtual const char* RequestHudMenu(bool){return nullptr;}
 void OnGameLaunch() override { start(); }
 void OnD3DDeviceCreated(void* d,bool dxvk) override { noteNativeDevice(d,dxvk); }
 void OnModuleLoaded(const char* name,std::uintptr_t) override {
  if(name&&(!_stricmp(name,"studiorender")||!_stricmp(name,"studiorender.dll")))start();
 }
 static void start() noexcept {
  if(started.exchange(true))return;
  // Pin before returning to host, then do all initialization on worker.
  HMODULE pinned=nullptr;
  if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
     reinterpret_cast<LPCWSTR>(&worker),&pinned)){started.store(false);return;}
  self=pinned;
  if(HANDLE t=CreateThread(nullptr,0,worker,nullptr,0,nullptr))CloseHandle(t);
  else started.store(false);
 }
};
}
extern "C" __declspec(dllexport) PluginV1* GetL4NPluginInstance(){
 static Plugin plugin;
 // L4N may discover the plugin after modules are already loaded.
 Plugin::start();
 return &plugin;
}
BOOL WINAPI DllMain(HINSTANCE instance,DWORD reason,LPVOID){
 if(reason==DLL_PROCESS_ATTACH)DisableThreadLibraryCalls(instance);
 return TRUE;
}
