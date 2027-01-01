// SPDX-License-Identifier: MIT
#pragma once
#include <fstream>
#include <vector>
namespace fixture52 {
// Only the offline driver uses CPU staging and readback. Never on a Host callback.
inline bool upload(IDirect3DDevice9* device,IDirect3DSurface9* rt,const char* path){
 constexpr UINT width=320,height=192,row=width*4;
 std::vector<unsigned char> pixels(row*height);
 std::ifstream file(path,std::ios::binary);
 if(!file.read(reinterpret_cast<char*>(pixels.data()),pixels.size())||file.peek()!=EOF)return false;
 for(size_t n=0;n<pixels.size();n+=4){
  if(pixels[n+3]!=255)return false;
  std::swap(pixels[n],pixels[n+2]);
 }
 struct Owned {
  IDirect3DSurface9* s=nullptr;
  ~Owned(){if(s)s->Release();}
 } staging;
 if(FAILED(device->CreateOffscreenPlainSurface(width,height,D3DFMT_A8R8G8B8,
    D3DPOOL_SYSTEMMEM,&staging.s,nullptr)))return false;
 D3DLOCKED_RECT lr{};
 if(FAILED(staging.s->LockRect(&lr,nullptr,0)))return false;
 for(UINT y=0;y<height;++y)
  std::memcpy(static_cast<unsigned char*>(lr.pBits)+y*lr.Pitch,pixels.data()+y*row,row);
 if(FAILED(staging.s->UnlockRect())||FAILED(device->UpdateSurface(staging.s,nullptr,rt,nullptr)))return false;
 Owned check;
 if(FAILED(device->CreateOffscreenPlainSurface(width,height,D3DFMT_A8R8G8B8,
   D3DPOOL_SYSTEMMEM,&check.s,nullptr))||FAILED(device->GetRenderTargetData(rt,check.s))||
   FAILED(check.s->LockRect(&lr,nullptr,D3DLOCK_READONLY)))return false;
 bool same=true;
 for(UINT y=0;y<height;++y)
  same&=std::memcmp(static_cast<unsigned char*>(lr.pBits)+y*lr.Pitch,pixels.data()+y*row,row)==0;
 return SUCCEEDED(check.s->UnlockRect())&&same;
}
}
