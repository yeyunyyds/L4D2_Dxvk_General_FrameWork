// SPDX-License-Identifier: MIT
// Real Windows x64 MinHook detour exercise against a SYNTHETIC public
// D3D9-compatible vtable. No game, DXVK, or graphics device is needed.
// Verifies ten invalidating + 17 ordered setter native COM trampolines,
// including live MSVC MinHook shader constant pointers, same-gate threading,
// real same-thread nested Draw/Shader callback latching (never early RT release),
// exactly once forwarding, and clean detach.
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_c03_shadow_mutation_hooks.h"
#include <cassert>
#include <array>
#include <cstdint>
#include <atomic>
#include <thread>
using namespace ldgf_c03_shadow_mutation;
namespace {
volatile LONG calls[31]{};
volatile LONG resourceCopyRevision=0;
const RECT c03UploadRect{1,2,11,17};
const POINT c03UploadPoint{4,5};
const float c03FloatConstant[4]{0.25f,0.5f,0.75f,1.f};
const int c03IntConstant[4]{-1,2,3,4};
const BOOL c03BoolConstant[2]{TRUE,FALSE};
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubClear(
 IDirect3DDevice9* d,DWORD count,const D3DRECT* rect,DWORD flags,
 D3DCOLOR color,float z,DWORD stencil)noexcept{
 (void)d;(void)rect;(void)color;(void)z;(void)stencil;
 InterlockedIncrement(&calls[0]);
 return count==11u&&flags==D3DCLEAR_TARGET?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubStretch(
 IDirect3DDevice9* d,IDirect3DSurface9* a,const RECT* b,
 IDirect3DSurface9* c,const RECT* e,D3DTEXTUREFILTERTYPE filter)noexcept{
 (void)d;(void)a;(void)b;(void)c;(void)e;
 InterlockedIncrement(&calls[1]);
 return filter==D3DTEXF_NONE?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubFill(
 IDirect3DDevice9* d,IDirect3DSurface9* a,const RECT* b,
 D3DCOLOR color)noexcept{
 (void)d;(void)a;(void)b;
 InterlockedIncrement(&calls[2]);
 return color==0x11223344u?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubTarget(
 IDirect3DDevice9* d,DWORD index,IDirect3DSurface9* rt)noexcept{
 (void)d;(void)rt;
 InterlockedIncrement(&calls[3]);
 return index==2u?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubViewport(
 IDirect3DDevice9* d,const D3DVIEWPORT9* vp)noexcept{
 (void)d;
 InterlockedIncrement(&calls[4]);
 return vp&&vp->Width==128u?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubDepth(
 IDirect3DDevice9* d,IDirect3DSurface9* rt)noexcept{
 (void)d;
 InterlockedIncrement(&calls[5]);
 return rt?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubDraw(
 IDirect3DDevice9* d,D3DPRIMITIVETYPE type,UINT start,UINT count)noexcept{
 (void)d;
 InterlockedIncrement(&calls[6]);
 return type==D3DPT_TRIANGLELIST&&start==101&&count==42?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubIndexed(
 IDirect3DDevice9* d,D3DPRIMITIVETYPE type,INT base,
 UINT min,UINT count,UINT first,UINT primitive)noexcept{
 (void)d;(void)min;(void)count;(void)first;
 InterlockedIncrement(&calls[7]);
 return type==D3DPT_TRIANGLELIST&&base==-2&&primitive==13?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubUp(
 IDirect3DDevice9* d,D3DPRIMITIVETYPE type,UINT count,
 const void* ptr,UINT stride)noexcept{
 (void)d;(void)ptr;
 InterlockedIncrement(&calls[8]);
 return type==D3DPT_POINTLIST&&count==17&&stride==16?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubIndexedUp(
 IDirect3DDevice9* d,D3DPRIMITIVETYPE type,UINT min,UINT count,
 UINT primitives,const void* indices,D3DFORMAT format,
 const void* ptr,UINT stride)noexcept{
 (void)d;(void)min;(void)count;(void)indices;(void)ptr;
 InterlockedIncrement(&calls[9]);
 return type==D3DPT_TRIANGLELIST&&primitives==3&&
     format==D3DFMT_INDEX16&&stride==32?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubSetTexture(
 IDirect3DDevice9* d,DWORD stage,IDirect3DBaseTexture9* tex)noexcept{
 (void)d;(void)tex;
 InterlockedIncrement(&calls[10]);
 return stage==5u?S_OK:E_FAIL;
}
// All seven original setters are real executable synthetic D3D9
// trampoline targets. Pointer parameters are never dereferenced.
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubStream(
 IDirect3DDevice9*,UINT index,IDirect3DVertexBuffer9*,
 UINT offset,UINT stride)noexcept{
 InterlockedIncrement(&calls[11]);
 return index==2&&offset==32&&stride==48?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubFrequency(
 IDirect3DDevice9*,UINT index,UINT value)noexcept{
 InterlockedIncrement(&calls[12]);
 return index==1&&value==3?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubIndices(
 IDirect3DDevice9*,IDirect3DIndexBuffer9* buffer)noexcept{
 InterlockedIncrement(&calls[13]);
 return buffer==reinterpret_cast<IDirect3DIndexBuffer9*>(0x1234)?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubDeclaration(
 IDirect3DDevice9*,IDirect3DVertexDeclaration9* value)noexcept{
 InterlockedIncrement(&calls[14]);
 return value==reinterpret_cast<IDirect3DVertexDeclaration9*>(0x2345)?
   S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubFvf(
 IDirect3DDevice9*,DWORD value)noexcept{
 InterlockedIncrement(&calls[15]);
 return value==D3DFVF_XYZRHW?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubVertexShader(
 IDirect3DDevice9*,IDirect3DVertexShader9* value)noexcept{
 InterlockedIncrement(&calls[16]);
 return value==reinterpret_cast<IDirect3DVertexShader9*>(0x3456)?
   S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubPixelShader(
 IDirect3DDevice9*,IDirect3DPixelShader9* value)noexcept{
 InterlockedIncrement(&calls[17]);
 return value==reinterpret_cast<IDirect3DPixelShader9*>(0x4567)?
   S_OK:E_FAIL;
}
// Nine more real original Win64 MinHook targets: render/sampler/texture
// stage and VS/PS F/I/B constants. All buffer pointers are checked.
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubRenderState(
 IDirect3DDevice9*,D3DRENDERSTATETYPE state,DWORD value)noexcept{
 InterlockedIncrement(&calls[18]);
 return state==D3DRS_ALPHABLENDENABLE&&value==TRUE?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubTextureStage(
 IDirect3DDevice9*,DWORD stage,D3DTEXTURESTAGESTATETYPE state,DWORD value)noexcept{
 InterlockedIncrement(&calls[19]);
 return stage==3&&state==D3DTSS_COLOROP&&value==D3DTOP_MODULATE?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubSampler(
 IDirect3DDevice9*,DWORD stage,D3DSAMPLERSTATETYPE state,DWORD value)noexcept{
 InterlockedIncrement(&calls[20]);
 return stage==4&&state==D3DSAMP_MINFILTER&&value==D3DTEXF_LINEAR?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubVertexConstantF(
 IDirect3DDevice9*,UINT start,const float* values,UINT count)noexcept{
 InterlockedIncrement(&calls[21]);
 return start==2&&values==c03FloatConstant&&count==1&&values[0]==0.25f?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubVertexConstantI(
 IDirect3DDevice9*,UINT start,const int* values,UINT count)noexcept{
 InterlockedIncrement(&calls[22]);
 return start==3&&values==c03IntConstant&&count==1&&values[0]==-1?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubVertexConstantB(
 IDirect3DDevice9*,UINT start,const BOOL* values,UINT count)noexcept{
 InterlockedIncrement(&calls[23]);
 return start==4&&values==c03BoolConstant&&count==2&&values[0]==TRUE?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubPixelConstantF(
 IDirect3DDevice9*,UINT start,const float* values,UINT count)noexcept{
 InterlockedIncrement(&calls[24]);
 return start==5&&values==c03FloatConstant&&count==1&&values[0]==0.25f?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubPixelConstantI(
 IDirect3DDevice9*,UINT start,const int* values,UINT count)noexcept{
 InterlockedIncrement(&calls[25]);
 return start==6&&values==c03IntConstant&&count==1&&values[0]==-1?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubPixelConstantB(
 IDirect3DDevice9*,UINT start,const BOOL* values,UINT count)noexcept{
 InterlockedIncrement(&calls[26]);
 return start==7&&values==c03BoolConstant&&count==2&&values[0]==TRUE?S_OK:E_FAIL;
}
// Actual native Win64 MinHook texture-copy and GPU readback API paths.
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubUpdateSurface(IDirect3DDevice9*,IDirect3DSurface9* src,const RECT* rect,IDirect3DSurface9* dst,const POINT* point)noexcept{
 InterlockedIncrement(&calls[27]);
 const bool matching=src==reinterpret_cast<IDirect3DSurface9*>(0x123400)&&rect==&c03UploadRect&&dst==reinterpret_cast<IDirect3DSurface9*>(0x123500)&&point==&c03UploadPoint;
 if(matching)InterlockedIncrement(&resourceCopyRevision);
 return matching?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubUpdateTexture(IDirect3DDevice9*,IDirect3DBaseTexture9* src,IDirect3DBaseTexture9* dst)noexcept{
 InterlockedIncrement(&calls[28]);
 const bool matching=src==reinterpret_cast<IDirect3DBaseTexture9*>(0x223400)&&dst==reinterpret_cast<IDirect3DBaseTexture9*>(0x223500);
 if(matching)InterlockedIncrement(&resourceCopyRevision);
 return matching?S_FALSE:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubRenderTargetData(IDirect3DDevice9*,IDirect3DSurface9* src,IDirect3DSurface9* dst)noexcept{
 InterlockedIncrement(&calls[29]);
 const bool matching=src==reinterpret_cast<IDirect3DSurface9*>(0x323400)&&dst==reinterpret_cast<IDirect3DSurface9*>(0x323500);
 
 return matching?S_OK:E_FAIL;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE stubFrontBufferData(IDirect3DDevice9*,UINT chain,IDirect3DSurface9* dst)noexcept{
 InterlockedIncrement(&calls[30]);
 const bool matching=chain==2&&dst==reinterpret_cast<IDirect3DSurface9*>(0x423500);
 
 return matching?D3DERR_INVALIDCALL:E_FAIL;
}
struct Fake {
 void** vtable=nullptr;
 std::array<void*,119> methods{};
 Fake(){
  methods[43]=reinterpret_cast<void*>(&stubClear);
  methods[34]=reinterpret_cast<void*>(&stubStretch);
  methods[35]=reinterpret_cast<void*>(&stubFill);
  methods[37]=reinterpret_cast<void*>(&stubTarget);
  methods[47]=reinterpret_cast<void*>(&stubViewport);
  methods[39]=reinterpret_cast<void*>(&stubDepth);
  methods[65]=reinterpret_cast<void*>(&stubSetTexture);
  methods[100]=reinterpret_cast<void*>(&stubStream);
  methods[102]=reinterpret_cast<void*>(&stubFrequency);
  methods[104]=reinterpret_cast<void*>(&stubIndices);
  methods[87]=reinterpret_cast<void*>(&stubDeclaration);
  methods[89]=reinterpret_cast<void*>(&stubFvf);
  methods[92]=reinterpret_cast<void*>(&stubVertexShader);
  methods[107]=reinterpret_cast<void*>(&stubPixelShader);
  methods[57]=reinterpret_cast<void*>(&stubRenderState);
  methods[67]=reinterpret_cast<void*>(&stubTextureStage);
  methods[69]=reinterpret_cast<void*>(&stubSampler);
  methods[94]=reinterpret_cast<void*>(&stubVertexConstantF);
  methods[96]=reinterpret_cast<void*>(&stubVertexConstantI);
  methods[98]=reinterpret_cast<void*>(&stubVertexConstantB);
  methods[109]=reinterpret_cast<void*>(&stubPixelConstantF);
  methods[111]=reinterpret_cast<void*>(&stubPixelConstantI);
  methods[113]=reinterpret_cast<void*>(&stubPixelConstantB);
  methods[30]=reinterpret_cast<void*>(&stubUpdateSurface);
  methods[31]=reinterpret_cast<void*>(&stubUpdateTexture);
  methods[32]=reinterpret_cast<void*>(&stubRenderTargetData);
  methods[33]=reinterpret_cast<void*>(&stubFrontBufferData);
  methods[81]=reinterpret_cast<void*>(&stubDraw);
  methods[82]=reinterpret_cast<void*>(&stubIndexed);
  methods[83]=reinterpret_cast<void*>(&stubUp);
  methods[84]=reinterpret_cast<void*>(&stubIndexedUp);
  vtable=methods.data();
 }
 IDirect3DDevice9* device()noexcept{
  return reinterpret_cast<IDirect3DDevice9*>(this);
 }
};
HRESULT invoke(Fake& obj,unsigned index){
 auto* d=obj.device();
 switch(index){
 case 0:return reinterpret_cast<ClearFn>(obj.methods[43])(
      d,11,nullptr,D3DCLEAR_TARGET,0x11223344u,1.f,0);
 case 1:return reinterpret_cast<StretchFn>(obj.methods[34])(
      d,nullptr,nullptr,nullptr,nullptr,D3DTEXF_NONE);
 case 2:return reinterpret_cast<FillFn>(obj.methods[35])(
      d,nullptr,nullptr,0x11223344u);
 case 3:return reinterpret_cast<SetTargetFn>(obj.methods[37])(
      d,2,nullptr);
 case 4:{
  D3DVIEWPORT9 vp{0,0,128,96,0.f,1.f};
  return reinterpret_cast<SetViewFn>(obj.methods[47])(d,&vp);
 }
 case 5:return reinterpret_cast<SetDepthFn>(obj.methods[39])(
    d,reinterpret_cast<IDirect3DSurface9*>(1));
 case 6:return reinterpret_cast<SetTextureFn>(obj.methods[65])(
    d,5,nullptr);
 case 7:return reinterpret_cast<StreamFn>(obj.methods[100])(
    d,2,nullptr,32,48);
 case 8:return reinterpret_cast<StreamFreqFn>(obj.methods[102])(
    d,1,3);
 case 9:return reinterpret_cast<IndicesFn>(obj.methods[104])(
    d,reinterpret_cast<IDirect3DIndexBuffer9*>(0x1234));
 case 10:return reinterpret_cast<VertexDeclFn>(obj.methods[87])(
    d,reinterpret_cast<IDirect3DVertexDeclaration9*>(0x2345));
 case 11:return reinterpret_cast<FvfFn>(obj.methods[89])(
    d,D3DFVF_XYZRHW);
 case 12:return reinterpret_cast<VertexShaderFn>(obj.methods[92])(
    d,reinterpret_cast<IDirect3DVertexShader9*>(0x3456));
 case 13:return reinterpret_cast<PixelShaderFn>(obj.methods[107])(
    d,reinterpret_cast<IDirect3DPixelShader9*>(0x4567));
case 14:return reinterpret_cast<RenderStateFn>(obj.methods[57])(d,D3DRS_ALPHABLENDENABLE,TRUE);
case 15:return reinterpret_cast<TextureStageFn>(obj.methods[67])(d,3,D3DTSS_COLOROP,D3DTOP_MODULATE);
case 16:return reinterpret_cast<SamplerFn>(obj.methods[69])(d,4,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);
case 17:return reinterpret_cast<ShaderFloatFn>(obj.methods[94])(d,2,c03FloatConstant,1);
case 18:return reinterpret_cast<ShaderIntFn>(obj.methods[96])(d,3,c03IntConstant,1);
case 19:return reinterpret_cast<ShaderBoolFn>(obj.methods[98])(d,4,c03BoolConstant,2);
case 20:return reinterpret_cast<ShaderFloatFn>(obj.methods[109])(d,5,c03FloatConstant,1);
case 21:return reinterpret_cast<ShaderIntFn>(obj.methods[111])(d,6,c03IntConstant,1);
case 22:return reinterpret_cast<ShaderBoolFn>(obj.methods[113])(d,7,c03BoolConstant,2);
 case 23:return reinterpret_cast<UpdateSurfaceFn>(obj.methods[30])(
    d,reinterpret_cast<IDirect3DSurface9*>(0x123400),&c03UploadRect,
    reinterpret_cast<IDirect3DSurface9*>(0x123500),&c03UploadPoint);
 case 24:return reinterpret_cast<UpdateTextureFn>(obj.methods[31])(
    d,reinterpret_cast<IDirect3DBaseTexture9*>(0x223400),
    reinterpret_cast<IDirect3DBaseTexture9*>(0x223500));
 case 25:return reinterpret_cast<RenderTargetDataFn>(obj.methods[32])(
    d,reinterpret_cast<IDirect3DSurface9*>(0x323400),
    reinterpret_cast<IDirect3DSurface9*>(0x323500));
 case 26:return reinterpret_cast<FrontBufferDataFn>(obj.methods[33])(
    d,2,reinterpret_cast<IDirect3DSurface9*>(0x423500));
 default:return E_FAIL;
 }
}
}
int main(){
 Fake mock{};
 auto* d=mock.device();
 ldgf_c03_host_shadow::Capture source;
 ldgf_c03_query::Tracker query;
 query.enable();source.bindQueryTracker(&query);
 assert(ldgf_c03_host_shadow::Hook::get().install(d,&source));
 auto& mutations=MutatorHooks::get();
 assert(mutations.install(d,&source));
 ldgf_bridge::F7PreHudWitness w{};
 w.epoch=7;w.serial=100;w.width=128;w.height=96;
 w.thread=GetCurrentThreadId();w.format=ldgf_bridge::F7BGRA8;
 for(unsigned i=0;i<6;++i){
  ++w.serial;
  assert(source.arm(d,3,11,12,w));
  const LONG before=calls[i];
  assert(SUCCEEDED(invoke(mock,i)));
  assert(calls[i]==before+1); // exactly ONE actual original mutator
  assert(!source.armed()); // whole black/white replay rejected
  assert(source.mutationRefusals()==i+1);
  assert(source.mutationStatus().refused==1);
 }
 ++w.serial;
 assert(source.arm(d,3,11,12,w));
 // Actual real Win64 MinHook calls while the original Draw is already
 // in its BLACK/WHITE/ORIGINAL triple: only the Host's EXACT expected
 // single RT/viewport/Clear setter may be suppressed. All other
 // synchronous D3D9 callbacks latch a DEFERRED rejection without
 // releasing in-flight native RT surfaces from within this callback.
 using namespace ldgf_c03_host_shadow;
 g_shadowReentrant=true;
 g_shadowUnexpectedNestedCall=false;
 const LONG old=calls[4];
 {
  OwnMutation expected(Reason::SetViewport);
  assert(SUCCEEDED(invoke(mock,4)));
  assert(g_shadowExpectedOwnConsumed);
 }
 assert(calls[4]==old+1);
 assert(!g_shadowUnexpectedNestedCall&&source.armed());
 // A second SetViewport, even with the same method while inside the
 // first Host maintenance scope, is not a second authorized operation.
 {
  OwnMutation expected(Reason::SetViewport);
  const LONG before=calls[4];
  assert(SUCCEEDED(invoke(mock,4)));
  assert(SUCCEEDED(invoke(mock,4)));
  assert(calls[4]==before+2);
  assert(g_shadowUnexpectedNestedCall);
 }
 assert(source.armed()); // still held; reject AFTER RT restoration
 g_shadowUnexpectedNestedCall=false;
 // A native PixelShaderConstantF callback from an original Draw
 // must NEVER be mistaken for Host-owned SetViewport work.
 {
  OwnMutation expected(Reason::SetViewport);
  const LONG before=calls[24];
  assert(SUCCEEDED(invoke(mock,20)));
  assert(calls[24]==before+1);
 }
 assert(g_shadowUnexpectedNestedCall&&source.armed());
 g_shadowUnexpectedNestedCall=false;
 // Recursively entering a different setter while SetViewport is being
 // forwarded is another hazard, even when the expected scope is live.
 {
  OwnMutation expected(Reason::SetViewport);
  const LONG before=calls[0];
  assert(SUCCEEDED(invoke(mock,0)));
  assert(calls[0]==before+1);
 }
 assert(g_shadowUnexpectedNestedCall&&source.armed());
 g_shadowUnexpectedNestedCall=false;
 // Original D3D9 UpdateTexture can mutate bound SOURCE CONTENT
 // without a SetTexture event. During native nested Draw this must
 // latch deferred refusal and never release in-flight shadow RTs.
 {
  OwnMutation expected(Reason::SetViewport);
  const LONG before=calls[28],revision=resourceCopyRevision;
  assert(invoke(mock,24)==S_FALSE);
  assert(calls[28]==before+1&&resourceCopyRevision==revision+1);
  assert(g_shadowUnexpectedNestedCall&&source.armed());
 }
 g_shadowUnexpectedNestedCall=false;
 // Actual D3D9 hooked nested Draw is forwarded exactly once, and must
 // similarly invalidate the candidate AFTER the outer Draw returns.
 const auto drawBefore=calls[6];
 auto nestedDraw=reinterpret_cast<ldgf_c03_host_shadow::Draw>(
     mock.methods[81]);
 assert(SUCCEEDED(nestedDraw(d,D3DPT_TRIANGLELIST,101,42)));
 assert(calls[6]==drawBefore+1);
 assert(g_shadowUnexpectedNestedCall&&source.armed());
 g_shadowReentrant=false;
 g_shadowUnexpectedNestedCall=false;
 // No mutation refusal happened INSIDE a native callback: no premature
 // release of the current shadow render targets during outer Draw.
 assert(source.mutationRefusals()==6);
 // Changing a texture binding BETWEEN Draws is normal and must not
 // invalidate the source. The 7th native method is still serialized.
 const auto previousSetTexture=calls[10];
 assert(SUCCEEDED(invoke(mock,6)));
 assert(calls[10]==previousSetTexture+1&&source.armed());
 // Actual MinHook trampoline for each of the new seven D3D9 state
 // setters must preserve args/return value, not invalidate a normal
 // candidate, and never accidentally execute twice.
 for(unsigned i=7;i<=22;++i){
  const LONG before=calls[i+4];
  assert(SUCCEEDED(invoke(mock,i)));
  assert(calls[i+4]==before+1); // exact original trampoline once
  assert(source.armed()); // legitimate changes between Draws
  assert(source.mutationRefusals()==6);
 }
 assert(SUCCEEDED(invoke(mock,4)));
 assert(!source.armed());
 assert(source.mutationRefusals()==7);
 // A real foreign-thread ORIGINAL D3D9 Clear must not touch the
 // device while the private black/white GPU Draw triple owns the gate.
 ++w.serial;
 assert(source.arm(d,3,11,12,w));
 auto privateGate=query.tryShadowOperation();
 assert(privateGate.owns_lock());
 // The original SetStreamSource on another thread must share this
 // same gate, preventing a stream buffer swap within black/white/game
 // Draw triple. Unlike RT/viewport mutations it does NOT invalidate
 // the candidate after the gate is released between Draws.
 const LONG priorStream=calls[11];
 std::atomic<bool> streamEntered{false},streamDone{false};
 HRESULT streamResult=E_FAIL;
 std::thread crossThreadStream([&](){
  streamEntered.store(true,std::memory_order_release);
  streamResult=invoke(mock,7);
  streamDone.store(true,std::memory_order_release);
 });
 while(!streamEntered.load(std::memory_order_acquire))
  std::this_thread::yield();
 assert(!streamDone.load(std::memory_order_acquire));
 assert(calls[11]==priorStream&&source.armed());
 privateGate.unlock();
 crossThreadStream.join();
 assert(streamResult==S_OK&&calls[11]==priorStream+1);
 assert(source.armed()&&source.mutationRefusals()==7);
 // Real PixelShaderConstantF native hook must also hold the SAME
 // original gate for the entire typed COM trampoline. Other threads
 // cannot change constants midway through a 3-pass shadow draw.
 privateGate=query.tryShadowOperation();
 assert(privateGate.owns_lock());
 const LONG priorPixelConstants=calls[24];
 std::atomic<bool> constantEntered{false},constantDone{false};
 HRESULT constantResult=E_FAIL;
 std::thread crossThreadConstants([&](){
  constantEntered.store(true,std::memory_order_release);
  constantResult=invoke(mock,20);
  constantDone.store(true,std::memory_order_release);
 });
 while(!constantEntered.load(std::memory_order_acquire))
  std::this_thread::yield();
 assert(!constantDone.load(std::memory_order_acquire));
 assert(calls[24]==priorPixelConstants&&source.armed());
 privateGate.unlock();
 crossThreadConstants.join();
 assert(constantResult==S_OK&&calls[24]==priorPixelConstants+1);
 assert(source.armed()&&source.mutationRefusals()==7);
 privateGate=query.tryShadowOperation();
 assert(privateGate.owns_lock());
 const LONG prior=calls[0];
 std::atomic<bool> entered{false},completed{false};
 HRESULT result=E_FAIL;
 std::thread crossThreadClear([&](){
  entered.store(true,std::memory_order_release);
  result=invoke(mock,0); // the ACTUAL MinHook Clear trampoline
  completed.store(true,std::memory_order_release);
 });
 while(!entered.load(std::memory_order_acquire))
  std::this_thread::yield();
 assert(!completed.load(std::memory_order_acquire));
 assert(calls[0]==prior&&source.armed());
 privateGate.unlock();
 crossThreadClear.join();
 assert(completed.load(std::memory_order_acquire));
 assert(result==S_OK&&calls[0]==prior+1);
 assert(!source.armed()); // foreign-thread native mutation rejects serial
 assert(source.mutationRefusals()==8);
 // Public D3D9 UP draw methods consume mutable user-owned buffers and
 // reset stream 0 / indexed state. Real native MinHook detours MUST
 // forward these exactly once and invalidate BLACK/WHITE replay.
 // Earlier implementation silently called them THREE times and used
 // only their parameter hash, which cannot prove identical draw data.
 ++w.serial;
 assert(source.arm(d,3,11,12,w));
 const LONG upBefore=calls[8];
 auto* data=reinterpret_cast<const void*>(0x1000);
 const auto upCall=reinterpret_cast<ldgf_c03_host_shadow::DrawUp>(
    mock.methods[83]);
 assert(SUCCEEDED(upCall(d,D3DPT_POINTLIST,17,data,16)));
 assert(calls[8]==upBefore+1);
 assert(!source.armed());
 assert(source.mutationStatus().last==Reason::UnsupportedDraw);
 assert(source.mutationRefusals()==9);
 ++w.serial;
 assert(source.arm(d,3,11,12,w));
 const LONG indexedUpBefore=calls[9];
 const auto indexedUpCall=
     reinterpret_cast<ldgf_c03_host_shadow::DrawIndexedUp>(
         mock.methods[84]);
 assert(SUCCEEDED(indexedUpCall(
    d,D3DPT_TRIANGLELIST,0,3,3,
    reinterpret_cast<const void*>(0x2000),D3DFMT_INDEX16,data,32)));
 assert(calls[9]==indexedUpBefore+1);
 assert(!source.armed());
 assert(source.mutationStatus().last==Reason::UnsupportedDraw);
 assert(source.mutationRefusals()==10);
 // No candidate is active: ordinary UP Draw must still forward ONCE
 // without extra synthetic user-data checks or unnecessary invalidation.
 const LONG idleUpBefore=calls[8];
 assert(SUCCEEDED(upCall(d,D3DPT_POINTLIST,17,data,16)));
 assert(calls[8]==idleUpBefore+1);
 assert(source.mutationRefusals()==10);
 // Four original copy / render-feedback API calls were previously
 // invisible to SetTexture and stream binding identity checks. All
 // four must reject an armed source without modifying original args.
 for(unsigned i=23;i<=26;++i){
  ++w.serial;
  assert(source.arm(d,3,11,12,w));
  const LONG before=calls[i+4],revision=resourceCopyRevision;
  const HRESULT result=invoke(mock,i);
  assert(result==(i==24?S_FALSE:i==26?D3DERR_INVALIDCALL:S_OK));
  assert(calls[i+4]==before+1);
  assert(resourceCopyRevision==revision+LONG(i==23||i==24));
  assert(!source.armed()&&source.mutationRefusals()==i-12);
  assert(source.mutationStatus().refused==1);
  const auto expected=i==23?Reason::UpdateSurface:
      i==24?Reason::UpdateTexture:
      i==25?Reason::ReadbackTarget:Reason::ReadbackFront;
  assert(source.mutationStatus().last==expected);
 }
 // The actual native UpdateTexture trampoline cannot execute during a
 // different thread's black/white/original Draw triple. On unlock,
 // original HRESULT/arguments are unchanged and the source is refused.
 ++w.serial;
 assert(source.arm(d,3,11,12,w));
 auto copyGate=query.tryShadowOperation();
 assert(copyGate.owns_lock());
 const LONG before=calls[28];
 std::atomic<bool> enteredCopy{false},doneCopy{false};
 HRESULT copyResult=E_FAIL;
 std::thread copyThread([&](){
  enteredCopy.store(true,std::memory_order_release);
  copyResult=invoke(mock,24);
  doneCopy.store(true,std::memory_order_release);
 });
 while(!enteredCopy.load(std::memory_order_acquire))
  std::this_thread::yield();
 assert(!doneCopy.load(std::memory_order_acquire));
 assert(calls[28]==before&&source.armed());
 copyGate.unlock();
 copyThread.join();
 assert(doneCopy.load(std::memory_order_acquire));
 assert(copyResult==S_FALSE&&calls[28]==before+1);
 assert(!source.armed()&&source.mutationRefusals()==15);
 mutations.detach(d);
 ldgf_c03_host_shadow::Hook::get().detach(d);
 ++w.serial;
 assert(source.arm(d,3,11,12,w));
 const LONG pre=calls[0];
 assert(SUCCEEDED(invoke(mock,0)));
 assert(calls[0]==pre+1); // detours actually removed
 assert(source.armed()); // no callback after detach
 source.stop(true);
 assert(source.idle()&&source.disabled());
 return 0;
}
