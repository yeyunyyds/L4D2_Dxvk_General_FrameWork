// SPDX-License-Identifier: MIT
#pragma once
// Ten invalidating D3D9 device-level operations (including actual
// UpdateSurface/UpdateTexture and render-target/front-buffer readback),
// plus ordered texture, vertex/index, shader, shader-constant, sampler,
// texture-stage and render-state setters. Every original COM call is
// forwarded ONCE with its exact arguments and HRESULT, and serialized
// by the same Draw/Query gate. Only explicit own RT/viewport/Clear
// operations are exempted from the active triple.
// Public D3D9 vtable methods, NO game-private offsets.
#include "fsr_c03_host_shadow_draw.h"
#include <array>
namespace ldgf_c03_shadow_mutation {
using ClearFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,DWORD,
 const D3DRECT*,DWORD,D3DCOLOR,float,DWORD);
using StretchFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
 IDirect3DSurface9*,const RECT*,IDirect3DSurface9*,const RECT*,
 D3DTEXTUREFILTERTYPE);
using FillFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
 IDirect3DSurface9*,const RECT*,D3DCOLOR);
using SetTargetFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
 DWORD,IDirect3DSurface9*);
using SetViewFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
 const D3DVIEWPORT9*);
using SetDepthFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
 IDirect3DSurface9*);
using SetTextureFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
 DWORD,IDirect3DBaseTexture9*);
using StreamFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
 UINT,IDirect3DVertexBuffer9*,UINT,UINT);
using StreamFreqFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,UINT,UINT);
using IndicesFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
 IDirect3DIndexBuffer9*);
using VertexDeclFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
 IDirect3DVertexDeclaration9*);
using FvfFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,DWORD);
using VertexShaderFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
 IDirect3DVertexShader9*);
using PixelShaderFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
 IDirect3DPixelShader9*);
using RenderStateFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,D3DRENDERSTATETYPE,DWORD);
using TextureStageFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,DWORD,D3DTEXTURESTAGESTATETYPE,DWORD);
using SamplerFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,DWORD,D3DSAMPLERSTATETYPE,DWORD);
using ShaderFloatFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,UINT,const float*,UINT);
using ShaderIntFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,UINT,const int*,UINT);
using ShaderBoolFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,UINT,const BOOL*,UINT);
// These are *device* methods, not Resource9::Lock/Unlock. They expose
// in-place copy/feedback paths invisible to bound COM identity hashes.
using UpdateSurfaceFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
 IDirect3DSurface9*,const RECT*,IDirect3DSurface9*,const POINT*);
using UpdateTextureFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
 IDirect3DBaseTexture9*,IDirect3DBaseTexture9*);
using RenderTargetDataFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
 IDirect3DSurface9*,IDirect3DSurface9*);
using FrontBufferDataFn=HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*,
 UINT,IDirect3DSurface9*);
struct MutatorHooks {
 IDirect3DDevice9* device=nullptr;
 ldgf_c03_host_shadow::Capture* capture=nullptr;
 std::array<void*,27> targets{};
 ClearFn clear=nullptr;StretchFn stretch=nullptr;FillFn fill=nullptr;
 SetTargetFn target=nullptr;SetViewFn viewport=nullptr;
 SetDepthFn depth=nullptr;
 SetTextureFn setTexture=nullptr;
 StreamFn stream=nullptr;StreamFreqFn frequency=nullptr;
 IndicesFn indices=nullptr;VertexDeclFn declaration=nullptr;
 FvfFn fvf=nullptr;VertexShaderFn vertexShader=nullptr;
 PixelShaderFn pixelShader=nullptr;
 RenderStateFn renderState=nullptr;TextureStageFn textureStage=nullptr;SamplerFn sampler=nullptr;
 ShaderFloatFn vertexConstantF=nullptr,pixelConstantF=nullptr;
 ShaderIntFn vertexConstantI=nullptr,pixelConstantI=nullptr;
 ShaderBoolFn vertexConstantB=nullptr,pixelConstantB=nullptr;
 UpdateSurfaceFn updateSurface=nullptr;
 UpdateTextureFn updateTexture=nullptr;
 RenderTargetDataFn renderTargetData=nullptr;
 FrontBufferDataFn frontBufferData=nullptr;
 bool installed=false;
 static MutatorHooks& get()noexcept{
  static MutatorHooks hooks{};return hooks;
 }
 template<class Fn>
 HRESULT forward(IDirect3DDevice9* d,Reason reason,Fn&& original)noexcept{
  // Gate held through the actual native COM call, not merely while
  // inspecting the shadow candidate. Private nested callbacks share
  // the recursively acquired lock and cannot deadlock on themselves.
  auto gate=(installed&&capture&&device==d)?
      capture->originalGate():ldgf_c03_query::Tracker::Operation{};
  if(installed&&capture&&device==d){
   if(ldgf_c03_host_shadow::g_shadowReentrant){
    // The host itself must issue exactly ONE matching maintenance
    // operation in an explicit ownMutation scope. A nested driver /
    // application callback with a different setter (including ANY
    // Reason::None shader/constant/vertex/sampler setter), or a second
    // matching setter, is NOT a replay-internal operation.
    // Never release native private RTs from this reentrant trampoline:
    // Capture::perform rejects only AFTER original RT restoration.
    const bool own=reason!=Reason::None&&
      reason==ldgf_c03_host_shadow::g_shadowExpectedOwnMutation&&
      !ldgf_c03_host_shadow::g_shadowExpectedOwnConsumed;
    if(own)ldgf_c03_host_shadow::g_shadowExpectedOwnConsumed=true;
    else ldgf_c03_host_shadow::g_shadowUnexpectedNestedCall=true;
   }else{
    capture->originalMutation(reason);
   }
  }
  return original();
 }
 static HRESULT STDMETHODCALLTYPE onClear(IDirect3DDevice9* d,
   DWORD count,const D3DRECT* rect,DWORD flags,D3DCOLOR color,
   float z,DWORD stencil)noexcept{
  auto& self=get();
  return self.forward(d,Reason::Clear,[&]()noexcept{
   return self.clear?self.clear(d,count,rect,flags,color,z,stencil):
      D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onStretch(IDirect3DDevice9* d,
   IDirect3DSurface9* from,const RECT* a,IDirect3DSurface9* into,
   const RECT* b,D3DTEXTUREFILTERTYPE filter)noexcept{
  auto& self=get();
  return self.forward(d,Reason::StretchRect,[&]()noexcept{
   return self.stretch?self.stretch(d,from,a,into,b,filter):
      D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onFill(IDirect3DDevice9* d,
   IDirect3DSurface9* target,const RECT* rect,D3DCOLOR color)noexcept{
  auto& self=get();
  return self.forward(d,Reason::ColorFill,[&]()noexcept{
   return self.fill?self.fill(d,target,rect,color):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onTarget(IDirect3DDevice9* d,
   DWORD index,IDirect3DSurface9* rt)noexcept{
  auto& self=get();
  return self.forward(d,Reason::SetRenderTarget,[&]()noexcept{
   return self.target?self.target(d,index,rt):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onViewport(IDirect3DDevice9* d,
   const D3DVIEWPORT9* v)noexcept{
  auto& self=get();
  return self.forward(d,Reason::SetViewport,[&]()noexcept{
   return self.viewport?self.viewport(d,v):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onDepth(IDirect3DDevice9* d,
   IDirect3DSurface9* depth)noexcept{
  auto& self=get();
  return self.forward(d,Reason::SetDepthStencil,[&]()noexcept{
   return self.depth?self.depth(d,depth):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onSetTexture(IDirect3DDevice9* d,
   DWORD stage,IDirect3DBaseTexture9* texture)noexcept{
  auto& self=get();
  // Texture state updates BETWEEN UI draws are expected and allowed.
  // They still cannot interleave with our three-pass Draw, because
  // forward() acquires the exact same native COM operation gate.
  return self.forward(d,Reason::None,[&]()noexcept{
   return self.setTexture?self.setTexture(d,stage,texture):
      D3DERR_INVALIDCALL;
  });
 }
 // Changes BETWEEN ordinary UI Draws are legal; serializing their
 // original trampoline with the existing Draw/Query gate prevents
 // another thread from changing these bindings midway through a
 // black/white/original triple. This is NOT a shader-identity,
 // constant-buffer, GPU mutation or target-independent alpha proof.
 static HRESULT STDMETHODCALLTYPE onStream(IDirect3DDevice9* d,
    UINT index,IDirect3DVertexBuffer9* buffer,UINT offset,
    UINT stride)noexcept{
  auto& self=get();
  return self.forward(d,Reason::None,[&]()noexcept{
   return self.stream?self.stream(d,index,buffer,offset,stride):
     D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onStreamFreq(IDirect3DDevice9* d,
    UINT index,UINT setting)noexcept{
  auto& self=get();
  return self.forward(d,Reason::None,[&]()noexcept{
   return self.frequency?self.frequency(d,index,setting):
     D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onIndices(IDirect3DDevice9* d,
    IDirect3DIndexBuffer9* buffer)noexcept{
  auto& self=get();
  return self.forward(d,Reason::None,[&]()noexcept{
   return self.indices?self.indices(d,buffer):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onVertexDecl(IDirect3DDevice9* d,
    IDirect3DVertexDeclaration9* decl)noexcept{
  auto& self=get();
  return self.forward(d,Reason::None,[&]()noexcept{
   return self.declaration?self.declaration(d,decl):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onFvf(IDirect3DDevice9* d,
    DWORD flags)noexcept{
  auto& self=get();
  return self.forward(d,Reason::None,[&]()noexcept{
   return self.fvf?self.fvf(d,flags):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onVertexShader(IDirect3DDevice9* d,
    IDirect3DVertexShader9* shader)noexcept{
  auto& self=get();
  return self.forward(d,Reason::None,[&]()noexcept{
   return self.vertexShader?self.vertexShader(d,shader):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onPixelShader(IDirect3DDevice9* d,
    IDirect3DPixelShader9* shader)noexcept{
  auto& self=get();
  return self.forward(d,Reason::None,[&]()noexcept{
   return self.pixelShader?self.pixelShader(d,shader):D3DERR_INVALIDCALL;
  });
 }
 // The original D3D9 state and shader-constant setters take the exact
 // recursive Draw gate. They stay allowed BETWEEN Draws and do not
 // certify unchanged shader execution or original game UI provenance.
 static HRESULT STDMETHODCALLTYPE onRenderState(IDirect3DDevice9* d,D3DRENDERSTATETYPE kind,DWORD value)noexcept{
  auto& self=get();
  return self.forward(d,Reason::None,[&]()noexcept{
   return self.renderState?self.renderState(d,kind,value):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onTextureStage(IDirect3DDevice9* d,DWORD stage,D3DTEXTURESTAGESTATETYPE kind,DWORD value)noexcept{
  auto& self=get();
  return self.forward(d,Reason::None,[&]()noexcept{
   return self.textureStage?self.textureStage(d,stage,kind,value):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onSampler(IDirect3DDevice9* d,DWORD stage,D3DSAMPLERSTATETYPE kind,DWORD value)noexcept{
  auto& self=get();
  return self.forward(d,Reason::None,[&]()noexcept{
   return self.sampler?self.sampler(d,stage,kind,value):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onVertexConstantF(IDirect3DDevice9* d,UINT start,const float* values,UINT count)noexcept{
  auto& self=get();
  return self.forward(d,Reason::None,[&]()noexcept{
   return self.vertexConstantF?self.vertexConstantF(d,start,values,count):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onVertexConstantI(IDirect3DDevice9* d,UINT start,const int* values,UINT count)noexcept{
  auto& self=get();
  return self.forward(d,Reason::None,[&]()noexcept{
   return self.vertexConstantI?self.vertexConstantI(d,start,values,count):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onVertexConstantB(IDirect3DDevice9* d,UINT start,const BOOL* values,UINT count)noexcept{
  auto& self=get();
  return self.forward(d,Reason::None,[&]()noexcept{
   return self.vertexConstantB?self.vertexConstantB(d,start,values,count):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onPixelConstantF(IDirect3DDevice9* d,UINT start,const float* values,UINT count)noexcept{
  auto& self=get();
  return self.forward(d,Reason::None,[&]()noexcept{
   return self.pixelConstantF?self.pixelConstantF(d,start,values,count):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onPixelConstantI(IDirect3DDevice9* d,UINT start,const int* values,UINT count)noexcept{
  auto& self=get();
  return self.forward(d,Reason::None,[&]()noexcept{
   return self.pixelConstantI?self.pixelConstantI(d,start,values,count):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onPixelConstantB(IDirect3DDevice9* d,UINT start,const BOOL* values,UINT count)noexcept{
  auto& self=get();
  return self.forward(d,Reason::None,[&]()noexcept{
   return self.pixelConstantB?self.pixelConstantB(d,start,values,count):D3DERR_INVALIDCALL;
  });
 }
 // Original D3D9 resource content changes can occur without a
 // SetTexture/SetStreamSource event or any change to the COM identity
 // hash. Treat ANY original update/readback during an armed tail as
 // unverified feedback, even when the transfer is otherwise valid.
 // The same-thread path uses #49's deferred unsafe latch; it never
 // releases an in-flight black/white RT during the original Draw.
 static HRESULT STDMETHODCALLTYPE onUpdateSurface(IDirect3DDevice9* d,
    IDirect3DSurface9* src,const RECT* region,
    IDirect3DSurface9* dst,const POINT* point)noexcept{
  auto& self=get();
  return self.forward(d,Reason::UpdateSurface,[&]()noexcept{
   return self.updateSurface?
      self.updateSurface(d,src,region,dst,point):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onUpdateTexture(IDirect3DDevice9* d,
    IDirect3DBaseTexture9* src,
    IDirect3DBaseTexture9* dst)noexcept{
  auto& self=get();
  return self.forward(d,Reason::UpdateTexture,[&]()noexcept{
   return self.updateTexture?
      self.updateTexture(d,src,dst):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onRenderTargetData(IDirect3DDevice9* d,
    IDirect3DSurface9* src,IDirect3DSurface9* dst)noexcept{
  auto& self=get();
  return self.forward(d,Reason::ReadbackTarget,[&]()noexcept{
   return self.renderTargetData?
      self.renderTargetData(d,src,dst):D3DERR_INVALIDCALL;
  });
 }
 static HRESULT STDMETHODCALLTYPE onFrontBufferData(IDirect3DDevice9* d,
    UINT chain,IDirect3DSurface9* dst)noexcept{
  auto& self=get();
  return self.forward(d,Reason::ReadbackFront,[&]()noexcept{
   return self.frontBufferData?
      self.frontBufferData(d,chain,dst):D3DERR_INVALIDCALL;
  });
 }
 bool install(IDirect3DDevice9* d,
              ldgf_c03_host_shadow::Capture* owner)noexcept{
  if(!d||!owner||installed)return false;
  // Verify pointer by OS-controlled copy; a non-null invalid Device*
  // from Host load tests must NEVER be dereferenced directly.
  void** table=nullptr;SIZE_T read=0;
  if(!ReadProcessMemory(GetCurrentProcess(),d,&table,sizeof(table),
        &read)||!table||read!=sizeof(table))return false;
  // Slot indices from the public IDirect3DDevice9 vtable ABI.
  // The private original Draw gate covers each exact underlying method.
  constexpr unsigned methods[27]{
    43,34,35,37,47,39,65,100,102,104,87,89,92,107,
    57,67,69,94,96,98,109,111,113,
    30,31,32,33};
  void* detours[27]{
   reinterpret_cast<void*>(&onClear),
   reinterpret_cast<void*>(&onStretch),
   reinterpret_cast<void*>(&onFill),
   reinterpret_cast<void*>(&onTarget),
   reinterpret_cast<void*>(&onViewport),
   reinterpret_cast<void*>(&onDepth),
   reinterpret_cast<void*>(&onSetTexture),
   reinterpret_cast<void*>(&onStream),
   reinterpret_cast<void*>(&onStreamFreq),
   reinterpret_cast<void*>(&onIndices),
   reinterpret_cast<void*>(&onVertexDecl),
   reinterpret_cast<void*>(&onFvf),
   reinterpret_cast<void*>(&onVertexShader),
   reinterpret_cast<void*>(&onPixelShader),
   reinterpret_cast<void*>(&onRenderState),
   reinterpret_cast<void*>(&onTextureStage),
   reinterpret_cast<void*>(&onSampler),
   reinterpret_cast<void*>(&onVertexConstantF),
   reinterpret_cast<void*>(&onVertexConstantI),
   reinterpret_cast<void*>(&onVertexConstantB),
   reinterpret_cast<void*>(&onPixelConstantF),
   reinterpret_cast<void*>(&onPixelConstantI),
   reinterpret_cast<void*>(&onPixelConstantB),
   reinterpret_cast<void*>(&onUpdateSurface),
   reinterpret_cast<void*>(&onUpdateTexture),
   reinterpret_cast<void*>(&onRenderTargetData),
   reinterpret_cast<void*>(&onFrontBufferData)};
  for(unsigned i=0;i<27;++i){
   void* entry=nullptr;read=0;
   if(!ReadProcessMemory(GetCurrentProcess(),table+methods[i],&entry,
      sizeof(entry),&read)||read!=sizeof(entry)||!entry)return false;
   MEMORY_BASIC_INFORMATION mbi{};
   if(!VirtualQuery(entry,&mbi,sizeof(mbi))||
      mbi.State!=MEM_COMMIT||
      (mbi.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
   const auto p=mbi.Protect&0xffu;
   if(p!=PAGE_EXECUTE&&p!=PAGE_EXECUTE_READ&&
      p!=PAGE_EXECUTE_READWRITE&&p!=PAGE_EXECUTE_WRITECOPY)
    return false;
   for(unsigned j=0;j<i;++j)
    if(targets[j]==entry)return false;
   targets[i]=entry;
  }
  const auto init=MH_Initialize();
  if(init!=MH_OK&&init!=MH_ERROR_ALREADY_INITIALIZED)return false;
  void* trampolines[27]{};
  unsigned made=0,enabled=0;
  for(;made<27;++made)
   if(MH_CreateHook(targets[made],detours[made],
       &trampolines[made])!=MH_OK)break;
  if(made==27){
   clear=reinterpret_cast<ClearFn>(trampolines[0]);
   stretch=reinterpret_cast<StretchFn>(trampolines[1]);
   fill=reinterpret_cast<FillFn>(trampolines[2]);
   target=reinterpret_cast<SetTargetFn>(trampolines[3]);
   viewport=reinterpret_cast<SetViewFn>(trampolines[4]);
   depth=reinterpret_cast<SetDepthFn>(trampolines[5]);
   setTexture=reinterpret_cast<SetTextureFn>(trampolines[6]);
   stream=reinterpret_cast<StreamFn>(trampolines[7]);
   frequency=reinterpret_cast<StreamFreqFn>(trampolines[8]);
   indices=reinterpret_cast<IndicesFn>(trampolines[9]);
   declaration=reinterpret_cast<VertexDeclFn>(trampolines[10]);
   fvf=reinterpret_cast<FvfFn>(trampolines[11]);
   vertexShader=reinterpret_cast<VertexShaderFn>(trampolines[12]);
   pixelShader=reinterpret_cast<PixelShaderFn>(trampolines[13]);
   renderState=reinterpret_cast<RenderStateFn>(trampolines[14]);
   textureStage=reinterpret_cast<TextureStageFn>(trampolines[15]);
   sampler=reinterpret_cast<SamplerFn>(trampolines[16]);
   vertexConstantF=reinterpret_cast<ShaderFloatFn>(trampolines[17]);
   vertexConstantI=reinterpret_cast<ShaderIntFn>(trampolines[18]);
   vertexConstantB=reinterpret_cast<ShaderBoolFn>(trampolines[19]);
   pixelConstantF=reinterpret_cast<ShaderFloatFn>(trampolines[20]);
   pixelConstantI=reinterpret_cast<ShaderIntFn>(trampolines[21]);
   pixelConstantB=reinterpret_cast<ShaderBoolFn>(trampolines[22]);
   updateSurface=reinterpret_cast<UpdateSurfaceFn>(trampolines[23]);
   updateTexture=reinterpret_cast<UpdateTextureFn>(trampolines[24]);
   renderTargetData=reinterpret_cast<RenderTargetDataFn>(trampolines[25]);
   frontBufferData=reinterpret_cast<FrontBufferDataFn>(trampolines[26]);
   for(;enabled<27;++enabled)
    if(MH_EnableHook(targets[enabled])!=MH_OK)break;
   if(enabled==27){
    device=d;capture=owner;installed=true;return true;
   }
  }
  for(unsigned i=0;i<enabled;++i)MH_DisableHook(targets[i]);
  for(unsigned i=0;i<made;++i)MH_RemoveHook(targets[i]);
  targets={};
  clear=nullptr;stretch=nullptr;fill=nullptr;
  target=nullptr;viewport=nullptr;depth=nullptr;
  setTexture=nullptr;
  stream=nullptr;frequency=nullptr;indices=nullptr;
  declaration=nullptr;fvf=nullptr;
  vertexShader=nullptr;pixelShader=nullptr;
  renderState=nullptr;textureStage=nullptr;sampler=nullptr;
  vertexConstantF=nullptr;vertexConstantI=nullptr;vertexConstantB=nullptr;
  pixelConstantF=nullptr;pixelConstantI=nullptr;pixelConstantB=nullptr;
  updateSurface=nullptr;updateTexture=nullptr;
  renderTargetData=nullptr;frontBufferData=nullptr;
  return false;
 }
 void detach(IDirect3DDevice9* d)noexcept{
  if(!installed||d!=device)return;
  capture=nullptr;device=nullptr;installed=false;
  for(auto p:targets)if(p)MH_DisableHook(p);
  for(auto p:targets)if(p)MH_RemoveHook(p);
  targets={};
  clear=nullptr;stretch=nullptr;fill=nullptr;
  target=nullptr;viewport=nullptr;depth=nullptr;
  setTexture=nullptr;
  stream=nullptr;frequency=nullptr;indices=nullptr;
  declaration=nullptr;fvf=nullptr;
  vertexShader=nullptr;pixelShader=nullptr;
  renderState=nullptr;textureStage=nullptr;sampler=nullptr;
  vertexConstantF=nullptr;vertexConstantI=nullptr;vertexConstantB=nullptr;
  pixelConstantF=nullptr;pixelConstantI=nullptr;pixelConstantB=nullptr;
  updateSurface=nullptr;updateTexture=nullptr;
  renderTargetData=nullptr;frontBufferData=nullptr;
 }
};
} // namespace ldgf_c03_shadow_mutation
