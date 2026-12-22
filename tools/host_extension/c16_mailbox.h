// SPDX-License-Identifier: MIT
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdio>
namespace ldgf_c16 {
// One immutable source group per session. No COM objects or GPU handles cross
// this pagefile-backed mapping. Ready flags publish immutable CPU bytes last.
struct Row {
 LONG ready;
 uint32_t width,height,format,completeUid,vx,vy,vw,vh,viewportKnown;
 unsigned char bytes[512];
};
struct Page {
 LONG present;
 uint32_t device,generation,epoch,stageUid,presentUid;
 uint64_t serial;
 Row rows[2];
};
static_assert(sizeof(Row)==552 && sizeof(Page)==1136);
// Single-shot process-local companion. Preserve the original mapping layout.
inline Row preRow{};
inline uint32_t preUid=0;
inline Page* page=nullptr;
inline bool enabled=false;
inline unsigned presents=0;
inline uint32_t armedDevice=0,armedGeneration=0,armedEpoch=0;
inline uint64_t warmupSerial=0;
inline constexpr unsigned kPresentAdmissionLimit=8;
inline LONG claimed=0;
inline uint32_t finalViewportUid=0;
inline void viewport(Row& row,IDirect3DDevice9* d){
 D3DVIEWPORT9 v{};
 if(d&&SUCCEEDED(d->GetViewport(&v))&&v.Width&&v.Height){
  row.vx=v.X;row.vy=v.Y;row.vw=v.Width;row.vh=v.Height;row.viewportKnown=1;
 }
}
inline void open(bool requested){
 if(!requested||page)return;
 wchar_t name[64]{};
 swprintf_s(name,L"Local\\LDGF-C16-%lu",GetCurrentProcessId());
 HANDLE h=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Page),name);
 if(!h)return;
 if(GetLastError()!=ERROR_ALREADY_EXISTS)
  page=static_cast<Page*>(MapViewOfFile(h,FILE_MAP_WRITE,0,0,sizeof(Page)));
 CloseHandle(h);
 enabled=page!=nullptr;
}
// The window bounds admission only. The one claimed group can still
// reach its exact Present and publish asynchronously completed CPU bytes.
inline bool armFromWarmup(uint32_t device,uint32_t gen,uint32_t epoch,uint64_t serial,
                          bool exactPresent,bool finalCopyQueued){
 // Use an existing F7/pre-HUD receipt; do not assert scene or HUD semantics.
 if(!enabled||armedDevice||claimed||!device||!gen||!epoch||!serial||
    !exactPresent||!finalCopyQueued)return false;
 armedDevice=device;armedGeneration=gen;armedEpoch=epoch;warmupSerial=serial;
 return true;
}
inline void observePrimaryBeforePresent(uint32_t device,uint32_t gen){
 if(enabled&&armedDevice&&armedDevice==device&&armedGeneration==gen&&
    presents<kPresentAdmissionLimit)++presents;
}
inline bool wantsFinalViewport(uint32_t device,uint32_t gen){
 return enabled&&page->serial&&!page->present&&page->device==device&&page->generation==gen;
}
inline bool reserve(uint32_t device,uint32_t gen,uint32_t epoch,uint64_t serial,uint32_t stage){
 if(!enabled||!armedDevice||presents>=kPresentAdmissionLimit||page->serial||
    armedDevice!=device||armedGeneration!=gen||armedEpoch!=epoch||
    serial<=warmupSerial||!stage)return false;
 if(InterlockedCompareExchange(&claimed,1,0)!=0)return false;
 page->device=device;page->generation=gen;page->epoch=epoch;
 page->stageUid=stage;page->serial=serial;
 return true;
}
inline bool matches(uint32_t device,uint32_t gen,uint32_t epoch,uint64_t serial,uint32_t stage){
 return enabled&&page->serial&&page->device==device&&page->generation==gen&&
        page->epoch==epoch&&page->serial==serial&&page->stageUid==stage;
}
}
