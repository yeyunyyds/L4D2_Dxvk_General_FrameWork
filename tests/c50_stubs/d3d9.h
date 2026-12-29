// SPDX-License-Identifier: MIT
// LDGF C10 holder fixture adapted to track three distinct pixels.
#pragma once
#include "windows.h"
#include <cassert>
using D3DFORMAT=unsigned;
constexpr int D3DRS_ALPHABLENDENABLE=1,D3DRS_ZENABLE=2,D3DZB_FALSE=0,
 D3DBACKBUFFER_TYPE_MONO=0,D3DMULTISAMPLE_NONE=0,D3DTEXF_NONE=0,
 D3DQUERYTYPE_EVENT=8,D3DISSUE_END=1;
struct D3DVIEWPORT9 {unsigned X=0,Y=0,Width=8,Height=8;float MinZ=0,MaxZ=1;};
struct D3DSURFACE_DESC {unsigned Width=8,Height=8,Format=21,MultiSampleType=0;};
struct IDirect3DSurface9 : IUnknown {
 int pixel=0;
 int GetDesc(D3DSURFACE_DESC* d){*d={};return S_OK;}
};
struct IDirect3DQuery9 : IUnknown {
 bool signaled=false,issued=false;
 int Issue(int){issued=true;return S_OK;}
 int GetData(BOOL* b,unsigned,unsigned flags){
  assert(issued && flags==0);*b=signaled;return signaled?S_OK:S_FALSE;
 }
};
struct IDirect3DDevice9 {
 IDirect3DSurface9 back,colors[8];
 IDirect3DQuery9 queries[4];
 unsigned surfaces=0,events=0;
 int GetViewport(D3DVIEWPORT9* v){*v={};return S_OK;}
 int GetRenderState(int state,DWORD* v){*v=(state==D3DRS_ALPHABLENDENABLE);return S_OK;}
 int GetRenderTarget(int,IDirect3DSurface9** s){back.AddRef();*s=&back;return S_OK;}
 int GetBackBuffer(int,int,int,IDirect3DSurface9** s){return GetRenderTarget(0,s);}
 int CreateRenderTarget(unsigned,unsigned,unsigned,int,int,int,IDirect3DSurface9** s,void*){
  assert(surfaces<8);*s=&colors[surfaces++];return S_OK;
 }
 int StretchRect(IDirect3DSurface9* a,void*,IDirect3DSurface9* b,void*,int){b->pixel=a->pixel;return S_OK;}
 int CreateQuery(int,IDirect3DQuery9** q){assert(events<4);*q=&queries[events++];return S_OK;}
};
