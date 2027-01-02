// SPDX-License-Identifier: MIT
#pragma once
#include <ldb_render.h>
#include <atomic>
namespace ldgf::hev2 {
// Only synchronous, single-operation brackets qualify. Never retain a
// borrowed pointer or call D3D from a render callback.
struct FrontendReceipt {
 uint64_t generation{},render{},serial{},operation{}; unsigned device{};
 unsigned attempts{},matched{},rejected{},unavailable{},busy{};
};
class FieldWindow {
 LdbReleaseRenderFn release{};
 HMODULE hold{};
 uint64_t generation{},frame{},serial{},operation{};
 unsigned deviceId{},kind{},thread{};
 bool closed{},invalid{},indexed{};
 std::atomic<bool> foreign{};
 static void receive(void* user,const LdbRenderEvent* e)noexcept{
  auto& w=*static_cast<FieldWindow*>(user);
  if(GetCurrentThreadId()!=w.thread){w.foreign=true;return;}
  if(!e||e->size<offsetof(LdbRenderEvent,targets)+sizeof(void*)||
     e->generation!=w.generation||!e->operation||!e->targets[0]||
     e->kind!=w.kind||e->after>1||w.closed){w.invalid=true;return;}
  if(w.indexed&&(e->size<sizeof(LdbRenderEvent)||!e->indices||!e->streams[0].buffer||
        !e->streams[0].stride||!e->depth)){w.invalid=true;return;}
  if(!e->after){
   if(w.operation)w.invalid=true;
   else w.operation=e->operation;
  }else if(w.operation!=e->operation||e->result!=S_OK)w.invalid=true;
  else w.closed=true;
 }
public:
 FrontendReceipt receipt{};
 bool active()const noexcept{return hold!=nullptr;}
 void open(const LDBMessageV2& m,uint64_t source,unsigned drawKind,bool mesh=false)noexcept{
  if(hold||receipt.attempts>=8||drawKind<1||drawKind>4||(!mesh&&!c50::sample(source)))return;
  indexed=mesh;
  ++receipt.attempts;
  auto backend=GetModuleHandleW(L"d3d9vk_x64.dll");
  auto attach=backend?reinterpret_cast<LdbRegisterRenderFn>(GetProcAddress(backend,"LdbHev2RegisterRenderV2")):nullptr;
  release=backend?reinterpret_cast<LdbReleaseRenderFn>(GetProcAddress(backend,"LdbHev2ReleaseRenderV2")):nullptr;
  if(!attach||!release||!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
       reinterpret_cast<LPCWSTR>(this),&hold)){++receipt.unavailable;return;}
  generation=m.deviceGeneration;frame=m.renderFrameId;serial=source;deviceId=m.deviceId;
  kind=LDB_R_DRAW+drawKind-1;thread=GetCurrentThreadId();operation=0;closed=invalid=false;foreign=false;
  LdbRenderSink sink{sizeof(sink),2,LDB_RENDER_BIT(LDB_R_DRAW)|LDB_RENDER_BIT(LDB_R_INDEXED)|
    LDB_RENDER_BIT(LDB_R_UP)|LDB_RENDER_BIT(LDB_R_INDEXED_UP),0,generation,this,receive};
  if(attach(owner,m.device,&sink)!=1){
   ++receipt.unavailable;FreeLibrary(hold);hold=nullptr;
  }
 }
 void close(IDirect3DDevice9* d,unsigned id,uint64_t gen,uint64_t render,uint64_t source=0)noexcept{
  if(!hold||id!=deviceId||!d||generation!=gen)return;
  // Retry on the next lifecycle boundary. Never wait or unload a live sink.
  if(release(owner,d)!=1){++receipt.busy;invalid=true;return;}
  if(source&&source==serial&&render==frame&&operation&&closed&&!invalid&&!foreign.load()){
   receipt.device=deviceId;receipt.generation=generation;receipt.render=frame;receipt.serial=serial;receipt.operation=operation;++receipt.matched;
  }else ++receipt.rejected;
  FreeLibrary(hold);hold=nullptr;
 }
};
}
