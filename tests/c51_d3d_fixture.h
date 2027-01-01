// SPDX-License-Identifier: MIT
// Real pinned HEV2 submitRead service and real Vulkan commands/fences.
// Only the D3D9-to-device and surface ownership side is a test double.
#pragma once
#include "../tools/semantic_vulkan_fixture.h"
#include <hev2_gpu.h>
#include "../tools/hev2/read.h"
#include <cassert>
#include <chrono>
#include <thread>
using namespace ldgf::hev2;
using namespace ldb_gpu;
static Driver* driver;
static Image* src;
static uint32_t sourceFormat=VK_FORMAT_R8G8B8A8_UNORM;
static uint32_t sourceLayout=VK_IMAGE_LAYOUT_GENERAL;
static bool locked=false;
static unsigned flushes=0,locks=0;
struct Bridge : ReadDevice {
 void lockDevice()override{assert(false);}
 void unlockDevice()override{assert(false);}
 bool waitResource(IDirect3DResource9*,uint32_t)override{assert(false);return false;}
 HRESULT createImage(const void*,IDirect3DResource9**)override{return E_NOINTERFACE;}
 void prepareRead()override{flush();}
 void handles(void** i,void** p,void** d)override{
  *i=driver->instance;*p=driver->physical;*d=driver->device;
 }
 void queue(void** q,uint32_t* i,uint32_t* f)override{*q=driver->queue;*i=0;*f=driver->family;}
 void transition(void*,const void*,uint32_t,uint32_t)override{assert(false);}
 void flush()override{assert(!locked);++flushes;}
 void lockQueue()override{assert(!locked);locked=true;++locks;}
 void unlockQueue()override{assert(locked);locked=false;}
} bridge;
struct Dev : IDirect3DDevice9 {
 HRESULT QueryInterface(const GUID& id,void** out)override{
  if(id.a!=deviceId.a&&id.a!=readId.a){*out=nullptr;return E_NOINTERFACE;}*out=&bridge;bridge.AddRef();return S_OK;
 }
} dev;
struct T : Texture {
 HRESULT image(uint64_t* h,uint32_t* layout,ImageInfo* info)override{
  *h=(uint64_t)src->image;*layout=sourceLayout;
  info->width=W;info->height=H;info->format=sourceFormat;
  info->samples=info->mips=info->depth=info->layers=1;
  info->usage=VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
  return S_OK;
 }
} tex;
struct S : IDirect3DSurface9 {
 HRESULT GetDevice(IDirect3DDevice9** p)override{*p=&dev;dev.AddRef();return S_OK;}
 uint32_t GetType()override{return D3DRTYPE_SURFACE;}
 HRESULT GetDesc(D3DSURFACE_DESC* d)override{*d={W,H,0,21};return S_OK;}
 HRESULT QueryInterface(const GUID& id,void** out)override{
  if(id.a!=textureId.a){*out=nullptr;return E_NOINTERFACE;}*out=&tex;tex.AddRef();return S_OK;
 }
} surface;
FARPROC GetProcAddress(HMODULE,const char* name){
 assert(!std::strcmp(name,"vkGetInstanceProcAddr"));
 return reinterpret_cast<FARPROC>(vkGetInstanceProcAddr);
}
