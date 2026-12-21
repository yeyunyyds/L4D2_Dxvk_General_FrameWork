// SPDX-License-Identifier: MIT
#include <cstdio>
#include <d3d9.h>
#include "c20_draw.h"
using namespace ldgf_f7_draw;
struct Surface{
 HRESULT GetDesc(D3DSURFACE_DESC* r){r->Width=800;r->Height=600;r->Format=D3DFMT_A8R8G8B8;return S_OK;}
};
struct Device{
 unsigned mask,queries=0;Surface surface;
 HRESULT GetViewport(D3DVIEWPORT9* p){*p={0,0,800,600,0.f,1.f};if(mask&8)p->X=1;return mask&1?E_FAIL:S_OK;}
 HRESULT GetRenderState(D3DRENDERSTATETYPE t,DWORD* p){*p=t==D3DRS_ZENABLE?!!(mask&4):!(mask&2);return S_OK;}
 HRESULT GetRenderTarget(int,Surface** p){++queries;*p=&surface;return mask&16?E_FAIL:S_OK;}
 HRESULT GetBackBuffer(int,int,D3DBACKBUFFER_TYPE,Surface** p){*p=&surface;return S_OK;}
};
int main(){
 Trace t{};
 for(unsigned m=0;m<128;++m){
  Device d{m};Surface *a=nullptr,*b=nullptr;D3DVIEWPORT9 v{};D3DSURFACE_DESC x{},y{};DWORD blend=0,z=1;
  auto r=classify(&d,a,b,v,x,y,blend,z,[m](auto,auto){return !(m&32);},[m](auto){return !(m&64);});
  auto want=m&1?Verdict::state_query:m&2?Verdict::blend_disabled:m&4?Verdict::depth_enabled:
   m&8?Verdict::viewport_shape:m&16?Verdict::target_query:m&32?Verdict::identity_not_confirmed:m&64?Verdict::format_or_extent:Verdict::candidate;
  if(r!=want||d.queries!=unsigned(!(m&15)))return 1;
  t.census.record(r,false);t.census.record(r,true);t.remember(r,1,m+1,1,blend,z,v,x,y);
 }
 t.report(stdout);t.report(stdout);
 if(t.census.read(static_cast<size_t>(Verdict::candidate))!=1)return 2;
 return 0;
}
