// SPDX-License-Identifier: MIT
// Real Win64 calls of published D3D9 GetTexture/SetTexture and
// IDirect3DTexture9::GetSurfaceLevel via synthetic COM vtables.
// Validates target alias, independent sources, changing bindings,
// actual restoration and fail-closed texture query errors.
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_c03_texture_feedback.h"
#include <array>
#include <cassert>
#include <cstdint>
using namespace ldgf_c03_texture_feedback;
namespace {
HRESULT STDMETHODCALLTYPE qi(IUnknown* obj,REFIID id,void** out)noexcept{
 (void)id;
 if(!out)return E_POINTER;
 *out=obj;return S_OK; // canonical COM identity of this synthetic object
}
ULONG STDMETHODCALLTYPE add(IUnknown* obj)noexcept{
 (void)obj;return 2;
}
ULONG STDMETHODCALLTYPE release(IUnknown* obj)noexcept{
 (void)obj;return 1;
}
struct Surface{
 void** vtable=nullptr;
 std::array<void*,17> methods{};
 Surface(){
  methods[0]=reinterpret_cast<void*>(&qi);
  methods[1]=reinterpret_cast<void*>(&add);
  methods[2]=reinterpret_cast<void*>(&release);
  vtable=methods.data();
 }
 IDirect3DSurface9* ptr()noexcept{
  return reinterpret_cast<IDirect3DSurface9*>(this);
 }
};
struct Texture;
D3DRESOURCETYPE STDMETHODCALLTYPE getType(IDirect3DBaseTexture9* t)noexcept;
DWORD STDMETHODCALLTYPE levels(IDirect3DBaseTexture9* t)noexcept;
HRESULT STDMETHODCALLTYPE getSurface(IDirect3DTexture9* t,
 UINT level,IDirect3DSurface9** out)noexcept;
HRESULT STDMETHODCALLTYPE getCube(IDirect3DCubeTexture9* t,
 D3DCUBEMAP_FACES face,UINT level,IDirect3DSurface9** out)noexcept;
struct Texture{
 void** vtable=nullptr;
 std::array<void*,22> methods{};
 Surface* surface=nullptr;
 Surface* aliasOnCubeFace=nullptr;
 DWORD count=1;
 D3DRESOURCETYPE type=D3DRTYPE_TEXTURE;
 Texture(Surface* a):surface(a){
  methods[0]=reinterpret_cast<void*>(&qi);
  methods[1]=reinterpret_cast<void*>(&add);
  methods[2]=reinterpret_cast<void*>(&release);
  methods[10]=reinterpret_cast<void*>(&getType);
  methods[13]=reinterpret_cast<void*>(&levels);
  methods[18]=reinterpret_cast<void*>(&getSurface);
  vtable=methods.data();
 }
 IDirect3DBaseTexture9* ptr()noexcept{
  return reinterpret_cast<IDirect3DBaseTexture9*>(this);
 }
};
D3DRESOURCETYPE STDMETHODCALLTYPE getType(IDirect3DBaseTexture9* t)noexcept{
 return reinterpret_cast<Texture*>(t)->type;
}
DWORD STDMETHODCALLTYPE levels(IDirect3DBaseTexture9* t)noexcept{
 return reinterpret_cast<Texture*>(t)->count;
}
HRESULT STDMETHODCALLTYPE getSurface(IDirect3DTexture9* t,
 UINT level,IDirect3DSurface9** out)noexcept{
 auto* obj=reinterpret_cast<Texture*>(t);
 if(!out||!obj->surface||level>=obj->count)return E_FAIL;
 *out=obj->surface->ptr();
 add(reinterpret_cast<IUnknown*>(*out));
 return S_OK;
}
HRESULT STDMETHODCALLTYPE getCube(IDirect3DCubeTexture9* t,
 D3DCUBEMAP_FACES face,UINT level,IDirect3DSurface9** out)noexcept{
 auto* obj=reinterpret_cast<Texture*>(t);
 if(!out||level>=obj->count||!obj->surface)return E_FAIL;
 Surface* surface=(std::uint32_t(face)==5u&&obj->aliasOnCubeFace)?
    obj->aliasOnCubeFace:obj->surface;
 *out=surface->ptr();add(reinterpret_cast<IUnknown*>(*out));
 return S_OK;
}
struct Device;
HRESULT STDMETHODCALLTYPE getTexture(IDirect3DDevice9* d,
 DWORD stage,IDirect3DBaseTexture9** output)noexcept;
HRESULT STDMETHODCALLTYPE setTexture(IDirect3DDevice9* d,
 DWORD stage,IDirect3DBaseTexture9* value)noexcept;
struct Device{
 void** vtable=nullptr;
 std::array<void*,119> methods{};
 IDirect3DBaseTexture9* bound=nullptr;
 IDirect3DBaseTexture9* vertexBound=nullptr;
 bool readFailure=false;
 std::uint32_t writes=0;
 Device(){
  methods[64]=reinterpret_cast<void*>(&getTexture);
  methods[65]=reinterpret_cast<void*>(&setTexture);
  vtable=methods.data();
 }
 IDirect3DDevice9* ptr()noexcept{
  return reinterpret_cast<IDirect3DDevice9*>(this);
 }
};
HRESULT STDMETHODCALLTYPE getTexture(IDirect3DDevice9* d,
 DWORD stage,IDirect3DBaseTexture9** output)noexcept{
 auto* self=reinterpret_cast<Device*>(d);
 if(!output)return E_POINTER;
 *output=nullptr;
 if(self->readFailure&&stage==3)return E_FAIL;
 if(stage==0)*output=self->bound;
 if(stage==D3DVERTEXTEXTURESAMPLER3)*output=self->vertexBound;
 if(*output)add(reinterpret_cast<IUnknown*>(*output));
 return S_OK;
}
HRESULT STDMETHODCALLTYPE setTexture(IDirect3DDevice9* d,
 DWORD stage,IDirect3DBaseTexture9* value)noexcept{
 auto* self=reinterpret_cast<Device*>(d);
 if(stage!=0)return E_INVALIDARG;
 self->bound=value;++self->writes;
 return S_OK;
}
}
int main(){
 Surface target,independent;
 Texture a(&independent),b(&independent),aliased(&target);
 Texture cube(&independent);
 cube.type=D3DRTYPE_CUBETEXTURE;
 cube.methods[18]=reinterpret_cast<void*>(&getCube);
 Device d{};
 Bindings empty;
 assert(!empty.capture(nullptr,target.ptr()));
 assert(empty.result().failure==Failure::InvalidDevice);
 assert(empty.capture(d.ptr(),target.ptr()));
 assert(empty.result().safe()&&empty.result().boundTextures==0);
 assert(empty.matches(d.ptr()));
 d.bound=a.ptr();
 Bindings clean;
 assert(clean.capture(d.ptr(),target.ptr()));
 const auto okay=clean.result();
 assert(okay.boundTextures==1&&okay.surfacesProbed==1);
 assert(okay.identityHash!=empty.result().identityHash);
 assert(clean.matches(d.ptr()));
 d.bound=b.ptr();
 assert(!clean.matches(d.ptr()));
 assert(clean.restore(d.ptr()));
 assert(d.writes==1&&d.bound==a.ptr()&&clean.matches(d.ptr()));
 d.bound=nullptr;
 assert(!clean.matches(d.ptr())&&clean.restore(d.ptr()));
 assert(d.writes==2&&clean.matches(d.ptr()));
 d.bound=aliased.ptr();
 Bindings blocked;
 assert(!blocked.capture(d.ptr(),target.ptr()));
 assert(blocked.result().failure==Failure::TargetAlias);
 // A cube map alias hidden in face 5 must also be rejected.
 cube.aliasOnCubeFace=&target;d.bound=cube.ptr();
 Bindings cubeAlias;
 assert(!cubeAlias.capture(d.ptr(),target.ptr()));
 assert(cubeAlias.result().failure==Failure::TargetAlias);
 assert(cubeAlias.result().surfacesProbed==6);
 cube.aliasOnCubeFace=nullptr;
 assert(cubeAlias.capture(d.ptr(),target.ptr()));
 assert(cubeAlias.result().surfacesProbed==6);
 // Vertex texture stage 3 is just as important as pixel samplers.
 d.bound=nullptr;d.vertexBound=aliased.ptr();
 Bindings vertexAlias;
 assert(!vertexAlias.capture(d.ptr(),target.ptr()));
 assert(vertexAlias.result().failure==Failure::TargetAlias);
 d.vertexBound=nullptr;
 d.bound=a.ptr();d.readFailure=true;
 Bindings fail;
 assert(!fail.capture(d.ptr(),target.ptr()));
 assert(fail.result().failure==Failure::ReadFailure);
 d.readFailure=false;
 a.count=MaxMipLevels+1;
 Bindings excess;
 assert(!excess.capture(d.ptr(),target.ptr()));
 assert(excess.result().failure==Failure::TooManyMipSurfaces);
 a.count=1;
 a.type=D3DRTYPE_VERTEXBUFFER;
 Bindings strange;
 assert(!strange.capture(d.ptr(),target.ptr()));
 assert(strange.result().failure==Failure::UnknownResource);
 assert(stage(0)==0&&stage(15)==15);
 assert(stage(16)==D3DVERTEXTEXTURESAMPLER0);
 assert(stage(19)==D3DVERTEXTEXTURESAMPLER3);
 return 0;
}
