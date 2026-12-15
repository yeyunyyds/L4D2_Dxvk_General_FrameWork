// SPDX-License-Identifier: MIT
// Actual Win64 MinHook on synthetic, executable D3D9 COM texture vtables.
// Native ABI test, NOT gameplay and NOT proof of preexisting CPU mappings.
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_c03_shadow_buffer_map_hooks.h"
#include <array>
#include <atomic>
#include <cassert>
#include <thread>
using namespace ldgf_c03_buffer_map;
namespace {
volatile LONG calls[6]{},subCalls[6]{},refs=0,unrefs=0;
unsigned char mapped2D[128]{},mappedCube[128]{},mappedVolume[128]{};
RECT rect{2,3,12,16};
D3DBOX box{1,2,3,9,10,11};
unsigned char subPixels[64]{},subVoxels[64]{};
HDC mockDc=reinterpret_cast<HDC>(0x12345000);
struct SubSurface{
 void** table=nullptr;std::array<void*,17> methods{};
 SubSurface(){table=methods.data();}
 IDirect3DSurface9* pointer()noexcept{
  return reinterpret_cast<IDirect3DSurface9*>(this);
 }
};
struct SubVolume{
 void** table=nullptr;std::array<void*,11> methods{};
 SubVolume(){table=methods.data();}
 IDirect3DVolume9* pointer()noexcept{
  return reinterpret_cast<IDirect3DVolume9*>(this);
 }
};
SubSurface surfaceLevel;
SubVolume volumeLevel;
std::uint32_t fakeLevels=1;
bool failSubresource=false;
struct TextureObject {
 void** table=nullptr;
 std::array<void*,23> methods{};
 D3DRESOURCETYPE type=D3DRTYPE_TEXTURE;
 explicit TextureObject(D3DRESOURCETYPE kind):type(kind){
  table=methods.data();
 }
 IDirect3DBaseTexture9* base()noexcept{
  return reinterpret_cast<IDirect3DBaseTexture9*>(this);
 }
};
__declspec(noinline) ULONG STDMETHODCALLTYPE addRef(void*)noexcept{
 InterlockedIncrement(&refs);return 3;
}
__declspec(noinline) ULONG STDMETHODCALLTYPE release(void*)noexcept{
 InterlockedIncrement(&unrefs);return 2;
}
__declspec(noinline) D3DRESOURCETYPE STDMETHODCALLTYPE getType(void* object)noexcept{
 return reinterpret_cast<TextureObject*>(object)->type;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE original2DLock(
 IDirect3DTexture9*,UINT level,D3DLOCKED_RECT* out,
 const RECT* requested,DWORD flags)noexcept{
 InterlockedIncrement(&calls[0]);
 if(level!=3||!out||requested!=&rect||flags!=D3DLOCK_READONLY)
  return D3DERR_INVALIDCALL;
 out->Pitch=64;out->pBits=mapped2D;
 return S_FALSE; // exact original HRESULT, not just SUCCEEDED
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE original2DUnlock(
 IDirect3DTexture9*,UINT level)noexcept{
 InterlockedIncrement(&calls[1]);
 return level==3?S_OK:E_INVALIDARG;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE originalCubeLock(
 IDirect3DCubeTexture9*,D3DCUBEMAP_FACES face,UINT level,
 D3DLOCKED_RECT* out,const RECT* requested,DWORD flags)noexcept{
 InterlockedIncrement(&calls[2]);
 if(face!=D3DCUBEMAP_FACE_NEGATIVE_Z||level!=5||!out||
    requested!=&rect||flags!=D3DLOCK_NOOVERWRITE)
  return E_INVALIDARG;
 out->Pitch=128;out->pBits=mappedCube;
 return S_OK;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE originalCubeUnlock(
 IDirect3DCubeTexture9*,D3DCUBEMAP_FACES face,UINT level)noexcept{
 InterlockedIncrement(&calls[3]);
 return face==D3DCUBEMAP_FACE_NEGATIVE_Z&&level==5?
      S_FALSE:E_INVALIDARG;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE originalVolumeLock(
 IDirect3DVolumeTexture9*,UINT level,D3DLOCKED_BOX* out,
 const D3DBOX* requested,DWORD flags)noexcept{
 InterlockedIncrement(&calls[4]);
 if(level!=7||!out||requested!=&box||flags!=D3DLOCK_DISCARD)
  return E_INVALIDARG;
 out->RowPitch=256;out->SlicePitch=1024;out->pBits=mappedVolume;
 return S_OK;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE originalVolumeUnlock(
 IDirect3DVolumeTexture9*,UINT level)noexcept{
 InterlockedIncrement(&calls[5]);
 return level==7?D3DERR_INVALIDCALL:E_INVALIDARG;
}
__declspec(noinline) UINT STDMETHODCALLTYPE getLevelCount(void*)noexcept{
 return fakeLevels;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE getSurfaceLevel(
 IDirect3DTexture9*,UINT level,IDirect3DSurface9** output)noexcept{
 if(level||!output||failSubresource)return D3DERR_INVALIDCALL;
 *output=surfaceLevel.pointer();addRef(*output);return S_OK;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE getCubeMapSurface(
 IDirect3DCubeTexture9*,D3DCUBEMAP_FACES face,UINT level,
 IDirect3DSurface9** output)noexcept{
 if(unsigned(face)>=6u||level||!output||failSubresource)
  return D3DERR_INVALIDCALL;
 *output=surfaceLevel.pointer();addRef(*output);return S_OK;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE getVolumeLevel(
 IDirect3DVolumeTexture9*,UINT level,IDirect3DVolume9** output)noexcept{
 if(level||!output||failSubresource)return D3DERR_INVALIDCALL;
 *output=volumeLevel.pointer();addRef(*output);return S_OK;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE subLock(
 IDirect3DSurface9*,D3DLOCKED_RECT* pixels,
 const RECT* area,DWORD flags)noexcept{
 InterlockedIncrement(&subCalls[0]);
 if(!pixels||area!=&rect||flags!=D3DLOCK_READONLY)return E_INVALIDARG;
 pixels->Pitch=32;pixels->pBits=subPixels;return S_FALSE;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE subUnlock(
 IDirect3DSurface9*)noexcept{
 InterlockedIncrement(&subCalls[1]);return S_OK;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE subGetDC(
 IDirect3DSurface9*,HDC* dc)noexcept{
 InterlockedIncrement(&subCalls[2]);
 if(!dc)return E_INVALIDARG;
 *dc=mockDc;return S_OK;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE subReleaseDC(
 IDirect3DSurface9*,HDC dc)noexcept{
 InterlockedIncrement(&subCalls[3]);
 return dc==mockDc?S_FALSE:E_INVALIDARG;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE subVolumeLock(
 IDirect3DVolume9*,D3DLOCKED_BOX* out,const D3DBOX* area,
 DWORD flags)noexcept{
 InterlockedIncrement(&subCalls[4]);
 if(!out||area!=&box||flags!=D3DLOCK_READONLY)return E_INVALIDARG;
 out->pBits=subVoxels;out->RowPitch=64;out->SlicePitch=256;
 return S_OK;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE subVolumeUnlock(
 IDirect3DVolume9*)noexcept{
 InterlockedIncrement(&subCalls[5]);return S_FALSE;
}
TextureObject t2d{D3DRTYPE_TEXTURE};
TextureObject cube{D3DRTYPE_CUBETEXTURE};
TextureObject volume{D3DRTYPE_VOLUMETEXTURE};
void initTexture(TextureObject& t,void* lock,void* unlock){
 t.methods[1]=reinterpret_cast<void*>(&addRef);
 t.methods[2]=reinterpret_cast<void*>(&release);
 t.methods[10]=reinterpret_cast<void*>(&getType);
 t.methods[13]=reinterpret_cast<void*>(&getLevelCount);
 t.methods[18]=t.type==D3DRTYPE_TEXTURE?
   reinterpret_cast<void*>(&getSurfaceLevel):
   t.type==D3DRTYPE_CUBETEXTURE?
   reinterpret_cast<void*>(&getCubeMapSurface):
   reinterpret_cast<void*>(&getVolumeLevel);
 t.methods[19]=lock;t.methods[20]=unlock;
}
IDirect3DBaseTexture9* bound[4]{};
__declspec(noinline) HRESULT STDMETHODCALLTYPE devCaps(
 IDirect3DDevice9*,D3DCAPS9* caps)noexcept{
 if(!caps)return E_INVALIDARG;
 *caps={};caps->MaxStreams=1;return S_OK;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE devStream(
 IDirect3DDevice9*,UINT stream,IDirect3DVertexBuffer9** buffer,
 UINT* offset,UINT* stride)noexcept{
 if(stream||!buffer||!offset||!stride)return E_INVALIDARG;
 *buffer=nullptr;*offset=*stride=0;return S_OK;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE devIndex(
 IDirect3DDevice9*,IDirect3DIndexBuffer9** buffer)noexcept{
 if(!buffer)return E_INVALIDARG;
 *buffer=nullptr;return S_OK;
}
__declspec(noinline) HRESULT STDMETHODCALLTYPE devTexture(
 IDirect3DDevice9*,DWORD stage,IDirect3DBaseTexture9** result)noexcept{
 if(!result)return E_INVALIDARG;
 unsigned id=stage<16u?stage:
   stage>=D3DVERTEXTEXTURESAMPLER0&&
   stage<D3DVERTEXTEXTURESAMPLER0+4u?
     unsigned(stage-D3DVERTEXTEXTURESAMPLER0+16u):UINT32_MAX;
 if(id==UINT32_MAX)return E_INVALIDARG;
 *result=id<4u?bound[id]:nullptr;
 if(*result)addRef(*result);
 return S_OK;
}
struct FakeDevice{
 void** vtable=nullptr;
 std::array<void*,119> methods{};
 FakeDevice(){
  methods[7]=reinterpret_cast<void*>(&devCaps);
  methods[64]=reinterpret_cast<void*>(&devTexture);
  methods[101]=reinterpret_cast<void*>(&devStream);
  methods[105]=reinterpret_cast<void*>(&devIndex);
  vtable=methods.data();
 }
 IDirect3DDevice9* pointer()noexcept{
  return reinterpret_cast<IDirect3DDevice9*>(this);
 }
};
HRESULT call2DLock(D3DLOCKED_RECT* out){
 return reinterpret_cast<Lock2D>(t2d.methods[19])(
  reinterpret_cast<IDirect3DTexture9*>(t2d.base()),
  3,out,&rect,D3DLOCK_READONLY);
}
HRESULT call2DUnlock(){
 return reinterpret_cast<Unlock2D>(t2d.methods[20])(
  reinterpret_cast<IDirect3DTexture9*>(t2d.base()),3);
}
HRESULT callCubeLock(D3DLOCKED_RECT* out){
 return reinterpret_cast<LockCube>(cube.methods[19])(
  reinterpret_cast<IDirect3DCubeTexture9*>(cube.base()),
  D3DCUBEMAP_FACE_NEGATIVE_Z,5,out,&rect,D3DLOCK_NOOVERWRITE);
}
HRESULT callCubeUnlock(){
 return reinterpret_cast<UnlockCube>(cube.methods[20])(
  reinterpret_cast<IDirect3DCubeTexture9*>(cube.base()),
  D3DCUBEMAP_FACE_NEGATIVE_Z,5);
}
HRESULT callVolumeLock(D3DLOCKED_BOX* out){
 return reinterpret_cast<LockVolume>(volume.methods[19])(
  reinterpret_cast<IDirect3DVolumeTexture9*>(volume.base()),
  7,out,&box,D3DLOCK_DISCARD);
}
HRESULT callVolumeUnlock(){
 return reinterpret_cast<UnlockVolume>(volume.methods[20])(
  reinterpret_cast<IDirect3DVolumeTexture9*>(volume.base()),7);
}
}
int main(){
 surfaceLevel.methods[1]=reinterpret_cast<void*>(&addRef);
 surfaceLevel.methods[2]=reinterpret_cast<void*>(&release);
 surfaceLevel.methods[13]=reinterpret_cast<void*>(&subLock);
 surfaceLevel.methods[14]=reinterpret_cast<void*>(&subUnlock);
 surfaceLevel.methods[15]=reinterpret_cast<void*>(&subGetDC);
 surfaceLevel.methods[16]=reinterpret_cast<void*>(&subReleaseDC);
 volumeLevel.methods[1]=reinterpret_cast<void*>(&addRef);
 volumeLevel.methods[2]=reinterpret_cast<void*>(&release);
 volumeLevel.methods[9]=reinterpret_cast<void*>(&subVolumeLock);
 volumeLevel.methods[10]=reinterpret_cast<void*>(&subVolumeUnlock);
 initTexture(t2d,reinterpret_cast<void*>(&original2DLock),
                reinterpret_cast<void*>(&original2DUnlock));
 initTexture(cube,reinterpret_cast<void*>(&originalCubeLock),
                 reinterpret_cast<void*>(&originalCubeUnlock));
 initTexture(volume,reinterpret_cast<void*>(&originalVolumeLock),
                   reinterpret_cast<void*>(&originalVolumeUnlock));
 bound[0]=t2d.base();
 bound[1]=cube.base();
 bound[2]=volume.base();
 bound[3]=t2d.base(); // repeated identical native implementation
 FakeDevice device{};
 auto* d=device.pointer();
 ldgf_c03_host_shadow::Capture source;
 ldgf_c03_query::Tracker query;query.enable();
 source.bindQueryTracker(&query);
 auto& hooks=Hooks::get();
 assert(hooks.attach(d,&source));
 const LONG refsBefore=refs,unrefsBefore=unrefs;
 assert(Hooks::probe(d,&source));
 assert(refs==refsBefore+13&&unrefs==unrefsBefore+13);
 assert(Hooks::probe(d,&source)); // no double hooking on same entry
 assert(refs==refsBefore+26&&unrefs==unrefsBefore+26);
 D3DLOCKED_RECT pixels{};
 assert(call2DLock(&pixels)==S_FALSE&&
   pixels.pBits==mapped2D&&pixels.Pitch==64);
 assert(call2DUnlock()==S_OK);
 assert(callCubeLock(&pixels)==S_OK&&
   pixels.pBits==mappedCube&&pixels.Pitch==128);
 assert(callCubeUnlock()==S_FALSE);
 D3DLOCKED_BOX voxels{};
 assert(callVolumeLock(&voxels)==S_OK&&
   voxels.pBits==mappedVolume&&
   voxels.RowPitch==256&&voxels.SlicePitch==1024);
 assert(callVolumeUnlock()==D3DERR_INVALIDCALL);
 for(auto n:calls)assert(n==1);
 ldgf_bridge::F7PreHudWitness w{};
 w.epoch=2;w.serial=51;w.width=128;w.height=96;
 w.format=ldgf_bridge::F7BGRA8;
 w.thread=GetCurrentThreadId();
 const ldgf_c03_shadow_mutation::Reason reasons[6]{
  ldgf_c03_shadow_mutation::Reason::Texture2DMap,
  ldgf_c03_shadow_mutation::Reason::Texture2DMap,
  ldgf_c03_shadow_mutation::Reason::CubeTextureMap,
  ldgf_c03_shadow_mutation::Reason::CubeTextureMap,
  ldgf_c03_shadow_mutation::Reason::VolumeTextureMap,
  ldgf_c03_shadow_mutation::Reason::VolumeTextureMap
 };
 for(int i=0;i<6;++i){
  ++w.serial;
  assert(source.arm(d,1,10,11,w));
  const LONG prior=calls[i];
  HRESULT hr=i==0?call2DLock(&pixels):
    i==1?call2DUnlock():
    i==2?callCubeLock(&pixels):
    i==3?callCubeUnlock():
    i==4?callVolumeLock(&voxels):callVolumeUnlock();
  const HRESULT expected=i==0||i==3?S_FALSE:
    i==5?D3DERR_INVALIDCALL:S_OK;
  assert(hr==expected&&calls[i]==prior+1);
  assert(!source.armed());
  assert(source.mutationStatus().last==reasons[i]);
 }
 // Real hooked independent Surface9 and Volume9 subresource COM
 // entrypoints: parent Texture9::LockRect is not called here.
 D3DLOCKED_RECT childPixels{};
 D3DLOCKED_BOX childVoxels{};
 HDC childDC=nullptr;
 const auto surface=surfaceLevel.pointer();
 const auto volumeChild=volumeLevel.pointer();
 const auto lockSurface=[&](){
  return reinterpret_cast<LockSurface>(surfaceLevel.methods[13])(
    surface,&childPixels,&rect,D3DLOCK_READONLY);
 };
 const auto unlockSurface=[&](){
  return reinterpret_cast<UnlockSurface>(surfaceLevel.methods[14])(surface);
 };
 const auto getSurfaceDC=[&](){
  return reinterpret_cast<SurfaceGetDC>(surfaceLevel.methods[15])(
    surface,&childDC);
 };
 const auto releaseSurfaceDC=[&](){
  return reinterpret_cast<SurfaceReleaseDC>(surfaceLevel.methods[16])(
    surface,childDC);
 };
 const auto lockVolume=[&](){
  return reinterpret_cast<LockVolumeLevel>(volumeLevel.methods[9])(
    volumeChild,&childVoxels,&box,D3DLOCK_READONLY);
 };
 const auto unlockVolume=[&](){
  return reinterpret_cast<UnlockVolumeLevel>(volumeLevel.methods[10])(
    volumeChild);
 };
 assert(lockSurface()==S_FALSE&&childPixels.pBits==subPixels&&
        childPixels.Pitch==32);
 assert(unlockSurface()==S_OK);
 assert(getSurfaceDC()==S_OK&&childDC==mockDc);
 assert(releaseSurfaceDC()==S_FALSE);
 assert(lockVolume()==S_OK&&childVoxels.pBits==subVoxels&&
        childVoxels.RowPitch==64&&childVoxels.SlicePitch==256);
 assert(unlockVolume()==S_FALSE);
 for(auto count:subCalls)assert(count==1);
 const ldgf_c03_shadow_mutation::Reason reasonsSub[]{
  ldgf_c03_shadow_mutation::Reason::SurfaceLevelMap,
  ldgf_c03_shadow_mutation::Reason::SurfaceLevelMap,
  ldgf_c03_shadow_mutation::Reason::SurfaceLevelGdi,
  ldgf_c03_shadow_mutation::Reason::SurfaceLevelGdi,
  ldgf_c03_shadow_mutation::Reason::VolumeLevelMap,
  ldgf_c03_shadow_mutation::Reason::VolumeLevelMap
 };
 for(unsigned k=0;k<6;++k){
  ++w.serial;
  assert(source.arm(d,1,10,11,w));
  const LONG prior=subCalls[k];
  const HRESULT hr=k==0?lockSurface():k==1?unlockSurface():
    k==2?getSurfaceDC():k==3?releaseSurfaceDC():
    k==4?lockVolume():unlockVolume();
  assert(hr==(k==0||k==3||k==5?S_FALSE:S_OK));
  assert(subCalls[k]==prior+1&&!source.armed());
  assert(source.mutationStatus().last==reasonsSub[k]);
 }
 // A wholly different surface/volume subresource implementation and
 // a failed GetSurfaceLevel must both refuse private replay.
 fakeLevels=17;
 assert(!Hooks::probe(d,&source));
 fakeLevels=1;
 failSubresource=true;
 assert(!Hooks::probe(d,&source));
 failSubresource=false;
 assert(Hooks::probe(d,&source));
 // Same-thread native callback inside the original Draw: latch only,
 // retain in-flight RTs; the outer Draw rejects once restoration ends.
 ++w.serial;assert(source.arm(d,1,10,11,w));
 ldgf_c03_host_shadow::g_shadowReentrant=true;
 ldgf_c03_host_shadow::g_shadowUnexpectedNestedCall=false;
 assert(callCubeLock(&pixels)==S_OK);
 assert(ldgf_c03_host_shadow::g_shadowUnexpectedNestedCall);
 assert(source.armed());
 ldgf_c03_host_shadow::g_shadowReentrant=false;
 ldgf_c03_host_shadow::g_shadowUnexpectedNestedCall=false;
 assert(source.originalMutation(
  ldgf_c03_shadow_mutation::Reason::CubeTextureMap));
 // Real concurrent native LockRect blocked under same Draw gate.
 ++w.serial;assert(source.arm(d,1,10,11,w));
 auto gate=query.tryShadowOperation();assert(gate.owns_lock());
 std::atomic<bool> entered{false},done{false};
 const LONG prior=calls[0];
 HRESULT concurrent=E_FAIL;void* resultPtr=nullptr;
 std::thread other([&]{
  D3DLOCKED_RECT out{};
  entered.store(true,std::memory_order_release);
  concurrent=call2DLock(&out);
  resultPtr=out.pBits;
  done.store(true,std::memory_order_release);
 });
 while(!entered.load(std::memory_order_acquire))
  std::this_thread::yield();
 assert(!done.load(std::memory_order_acquire));
 assert(calls[0]==prior&&source.armed());
 gate.unlock();other.join();
 assert(done.load(std::memory_order_acquire)&&concurrent==S_FALSE);
 assert(calls[0]==prior+1&&resultPtr==mapped2D);
 assert(!source.armed());
 // Unknown texture class must fail-closed, not run any private replay.
 t2d.type=D3DRTYPE_FORCE_DWORD;
 assert(!Hooks::probe(d,&source));
 t2d.type=D3DRTYPE_TEXTURE;
 assert(Hooks::probe(d,&source));
 hooks.detach(d);
 ++w.serial;assert(source.arm(d,1,10,11,w));
 const LONG before=calls[1];
 assert(call2DUnlock()==S_OK&&calls[1]==before+1);
 assert(source.armed()); // detoured original implementation removed
 source.stop(true);
 return 0;
}
