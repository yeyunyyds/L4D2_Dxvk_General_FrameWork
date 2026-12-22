// SPDX-License-Identifier: MIT
#include "c21_identity.h"
struct Obj: IUnknown {
 ULONG refs=1;
 HRESULT STDMETHODCALLTYPE QueryInterface(REFIID,void** out) override{*out=this;AddRef();return S_OK;}
 ULONG STDMETHODCALLTYPE AddRef() override{return ++refs;}
 ULONG STDMETHODCALLTYPE Release() override{return --refs;}
};
struct Surface {
 Obj* id;int mode=0;unsigned queries=0,owners=0;
 HRESULT QueryInterface(REFIID iid,void** out){
  ++queries;if(mode==2)return S_OK;
  id->QueryInterface(iid,out);
  return mode==1?E_NOINTERFACE:S_OK;
 }
 HRESULT GetContainer(REFIID,void**){++owners;return E_NOINTERFACE;}
};
struct Owned{
 Obj* id;
 HRESULT GetContainer(REFIID iid,void** out){return id?id->QueryInterface(iid,out):E_NOINTERFACE;}
};
int main(){
 Obj x,y;Surface a{&x},b{&y};
 Owned l{&x},r{&y};
 if(c21::owner<IUnknown>(&l,&r).relation!=c21::different)return 3;
 r.id=&x;if(c21::owner<IUnknown>(&l,&r).relation!=c21::equal)return 4;
 r.id=nullptr;if(c21::owner<IUnknown>(&l,&r).mask!=1||x.refs!=1||y.refs!=1)return 5;
 c21::Trace t{};
 for(unsigned k=0;k<6;k++){
  a.mode=k==0?1:k==1?2:0;b.mode=k==2?1:k==3?2:0;b.id=k==5?&x:&y;
  const auto n=b.queries;
  if(t.check(&a,&b,1,k+1,2)!=(k==5)||t.totals[k]!=1||x.refs!=1||y.refs!=1||b.queries!=n+unsigned(k>=2))return 1;
 }
 b.id=&y;
 for(unsigned i=0;i<10000;++i)t.check(&a,&b,1,128ull*(1+i/5),2);
 if(t.used!=16||a.owners!=24||b.owners!=24||x.refs!=1||y.refs!=1)return 2;
 t.report(stdout);t.report(stdout);
 return 0;
}
