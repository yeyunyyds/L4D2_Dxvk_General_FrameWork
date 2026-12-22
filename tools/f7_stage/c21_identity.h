// SPDX-License-Identifier: MIT
#pragma once
#include <atomic>
#include <cstdio>
#include <d3d9.h>
namespace c21 {
enum Result : unsigned {left_error,left_null,right_error,right_null,different,equal,count};
struct Pair {
 HRESULT a=E_PENDING,b=E_PENDING;
 Result result=left_error;
};
template<class T> struct Ref {
 T* p=nullptr;
 Ref()=default;
 Ref(const Ref&)=delete;
 Ref& operator=(const Ref&)=delete;
 ~Ref(){if(p)p->Release();}
 void** out(){return reinterpret_cast<void**>(&p);}
};
template<class S> Pair compare(S* a,S* b){
 Pair r;
 Ref<IUnknown> x,y;
 r.a=a->QueryInterface(__uuidof(IUnknown),x.out());
 if(FAILED(r.a))return r;
 if(!x.p){r.result=left_null;return r;}
 r.b=b->QueryInterface(__uuidof(IUnknown),y.out());
 r.result=FAILED(r.b)?right_error:!y.p?right_null:x.p==y.p?equal:different;
 return r;
}
struct Owner {
 HRESULT rt=E_PENDING,back=E_PENDING;
 unsigned mask=0,relation=count;
};
template<class T,class S> Owner owner(S* a,S* b){
 Ref<T> x,y;Owner o;
 o.rt=a->GetContainer(__uuidof(T),x.out());
 o.back=b->GetContainer(__uuidof(T),y.out());
 if(SUCCEEDED(o.rt)&&x.p)o.mask|=1;
 if(SUCCEEDED(o.back)&&y.p)o.mask|=2;
 if(o.mask==3)o.relation=compare(x.p,y.p).result;
 return o;
}
struct Example {
 std::atomic<unsigned> ready{0};
 unsigned epoch=0,kind=0,raw=0;
 unsigned long long serial=0;
 Pair pair;
 Owner tex,chain;
};
struct Trace {
 std::atomic<unsigned long long> totals[count]{},last{0};
 std::atomic<unsigned> used{0};
 Example rows[16]{};
 template<class S> bool check(S* a,S* b,unsigned epoch,unsigned long long serial,unsigned kind){
  const auto p=compare(a,b);
  totals[p.result].fetch_add(1,std::memory_order_relaxed);
  if(p.result==equal)return true;
  // Only sample the first failed comparison in selected source frames.
  if((serial>8&&serial%128)||used.load()>=16||last.exchange(serial)==serial)return false;
  auto i=used.fetch_add(1);if(i>=16)return false;
  auto& r=rows[i];r.epoch=epoch;r.serial=serial;r.kind=kind;r.raw=unsigned(a==b);r.pair=p;
  if(p.result==different){
   r.tex=owner<IDirect3DTexture9>(a,b);
   r.chain=owner<IDirect3DSwapChain9>(a,b);
  }
  r.ready.store(1,std::memory_order_release);
  return false;
 }
 void report(FILE* out){
  std::fprintf(out,"LDGF_C21_ID cumulative=1 rt_error=%llu rt_null=%llu back_error=%llu back_null=%llu distinct=%llu equal=%llu\n",
   totals[0].load(),totals[1].load(),totals[2].load(),totals[3].load(),totals[4].load(),totals[5].load());
  for(auto& r:rows){
   if(r.ready.load(std::memory_order_acquire)!=1)continue;
   std::fprintf(out,"LDGF_C21_OWNER epoch=%u serial=%llu method=%u raw_equal=%u result=%u rt_hr=%08lx back_hr=%08lx tex_mask=%u tex_rt=%08lx tex_back=%08lx tex_relation=%u chain_mask=%u chain_rt=%08lx chain_back=%08lx chain_relation=%u hud_verified=0 gpu_alias_verified=0\n",
    r.epoch,r.serial,r.kind,r.raw,unsigned(r.pair.result),ULONG(r.pair.a),ULONG(r.pair.b),
    r.tex.mask,ULONG(r.tex.rt),ULONG(r.tex.back),r.tex.relation,
    r.chain.mask,ULONG(r.chain.rt),ULONG(r.chain.back),r.chain.relation);
   r.ready.store(2,std::memory_order_release);
  }
 }
};
}
