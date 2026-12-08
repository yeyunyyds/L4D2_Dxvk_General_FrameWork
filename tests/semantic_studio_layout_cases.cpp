#include "studio_layout.h"
#include <cstdlib>
#include <limits>
#include <iostream>
using namespace studio_probe;
static void put(unsigned char* p,uint32_t v){std::memcpy(p,&v,4);}
static void check(bool c){if(!c)std::exit(1);}
int main(){
 std::array<unsigned char,16> d{};put(d.data(),0x10000);put(d.data()+4,0x20000);put(d.data()+8,0x30000);put(d.data()+12,62);
 auto g=group(d);check(validGroup(g)&&g.count==62&&g.records==0x30000);g.count=0;check(!validGroup(g));
 check(!pointer(0xfffffff0,96)&&!pointer(0x10001,4));
 uint32_t addr=0;check(indexedAddress(0x10000,2,96,96,addr)&&addr==0x100c0);check(!indexedAddress(0xfffffff0,4,96,96,addr));
 std::array<unsigned char,160> h{};put(h.data(),0x54534449);put(h.data()+4,48);put(h.data()+8,123);put(h.data()+76,1000);put(h.data()+156,128);
 Header v;check(header(h,v)&&v.bones==128);put(h.data()+156,257);check(!header(h,v));put(h.data()+156,1);put(h.data(),0);check(!header(h,v));
 float m[12]={1,0,0,1,0,1,0,2,0,0,1,3};check(finiteMatrices(m,1));m[1]=std::numeric_limits<float>::quiet_NaN();check(!finiteMatrices(m,1));check(!finiteMatrices(m,0));std::array<float,256*12> all{};check(finiteMatrices(all.data(),256));check(!finiteMatrices(all.data(),257));

 std::array<unsigned char,96> t{};
 put(t.data()+72,0x09e3190c);put(t.data()+76,0x09e31914);put(t.data()+84,7);
 auto tail=classifyArray2Tail(2,96,1,0x6a7a1,1,t.data(),96);
 check(tail.status==TailStatus::DirectCandidate&&tail.renderable==0x09e3190c&&tail.modelRenderable==0x09e31914&&tail.modelInstance==7);
 check(classifyArray2Tail(2,96,1,0x681ce,1,t.data(),96).status==TailStatus::Queued);
 check(classifyArray2Tail(2,96,1,0x12345,1,t.data(),96).status==TailStatus::UnknownCaller);
 check(classifyArray2Tail(2,96,1,0x6a7a1,0,t.data(),96).status==TailStatus::WrongView);
 check(classifyArray2Tail(2,96,1,0x6a7a1,2,t.data(),96).status==TailStatus::WrongView);
 check(classifyArray2Tail(2,96,3,0x6a7a1,1,t.data(),96).status==TailStatus::WrongFlags);
 check(classifyArray2Tail(2,96,1,0x6a7a1,1,t.data(),72).status==TailStatus::Incomplete);
 check(classifyArray2Tail(2,72,1,0x6a7a1,1,t.data(),72).status==TailStatus::NotArray2);
 check(classifyArray2Tail(1,96,1,0x6a7a1,1,t.data(),96).status==TailStatus::NotArray2);
 check(classifyArray2Tail(2,96,1,0x6a7a1,1,nullptr,96).status==TailStatus::Incomplete);
 put(t.data()+72,0);
 check(classifyArray2Tail(2,96,1,0x6a7a1,1,t.data(),96).status==TailStatus::BadPointers);
 put(t.data()+72,0x09e3190c);put(t.data()+76,0x09e31915);
 check(classifyArray2Tail(2,96,1,0x6a7a1,1,t.data(),96).status==TailStatus::BadPointers);
 check(inVerifiedClientRdata(0x10529000,0x10529000,0x106bbbee));
 check(!inVerifiedClientRdata(0x10528ffc,0x10529000,0x106bbbee));
 check(!inVerifiedClientRdata(0x106bbbf0,0x10529000,0x106bbbee));
 check(!inVerifiedClientRdata(0,0,0));

 const uint32_t base=0x27320000u;
 for(const auto& cls:verifiedClientClasses){
  check(matchPinnedClientClass(base,base+cls.renderableRva,
        base+cls.modelRenderableRva)==&cls);
  check(!matchPinnedClientClass(base,base+cls.renderableRva,
        base+cls.modelRenderableRva+4));
  check(!matchPinnedClientClass(base,base+cls.renderableRva+4,
        base+cls.modelRenderableRva));
  check(cls.primaryRva!=cls.renderableRva);
 }
 check(!matchPinnedClientClass(0x27330000u,0x27879dd4u,0x27879d80u));
 check(!matchPinnedClientClass(0,0x27879dd4u,0x27879d80u));
 check(!matchPinnedClientClass(base,0x0e806d2cu,0x0e806cd0u));
 check(validClientRefHandle((7u<<12)|42u));
 check(validClientRefHandle(42u)); // zero serial is legal
 check(!validClientRefHandle(0xffffffffu));
 check(!validClientRefHandle((1u<<12)|0u)); // reject world slot
 check(clientRefEHandleFieldOffset==0x178u&&clientRenderableThisOffset==4u);
 std::array<unsigned char,36> single{};
 put(single.data()+24,0x32384d14);
 check(classifySingleRenderable(0,36,0x6a35d,1,single.data())==0x32384d14);
 check(!classifySingleRenderable(0,36,0x6a7a1,1,single.data()));
 check(!classifySingleRenderable(0,36,0x6a35d,2,single.data()));
 check(!classifySingleRenderable(0,35,0x6a35d,1,single.data()));
 check(!classifySingleRenderable(1,36,0x6a35d,1,single.data()));
 check(!classifySingleRenderable(0,36,0x6a35d,1,nullptr));
 put(single.data()+24,0);
 check(!classifySingleRenderable(0,36,0x6a35d,1,single.data()));
 put(single.data()+24,0x32384d14);
 for(const auto& cls:verifiedClientClasses){
  check(matchPinnedRenderableClass(base,base+cls.renderableRva)==&cls);
  check(!matchPinnedRenderableClass(base,base+cls.renderableRva+1));
 }
 check(!matchPinnedRenderableClass(base,0x0e806d2cu));
 // SHA-pinned client RTTI: both actors have renderable +4,
 // modelRenderable +0x638 and primary IClientUnknown +0.
 // Primary vtable slot2 -> RVA 0x42110, GetRefEHandle +0x178.
 const auto* survivor=matchPinnedRenderableClass(base,base+0x5d88ecu);
 check(survivor&&survivor->id==8&&survivor->modelRenderableRva==0x5d889cu
       &&survivor->primaryRva==0x5d89a4u);
 const auto* terror=matchPinnedRenderableClass(base,base+0x5b63e4u);
 check(terror&&terror->id==9&&terror->modelRenderableRva==0x5b6390u
       &&terror->primaryRva==0x5b649cu);
 check(!matchPinnedRenderableClass(base,base+0x54b81cu)); // weapon clone
 check(!matchPinnedRenderableClass(base,base+0x5c0a94u)); // viewmodel attachment


 check(clientModelRenderableThisOffset==0x638u);
 check(sameClientCompleteObject(0x41ed7e04u,0x41ed8438u));
 check(!sameClientCompleteObject(0x41ed7e04u,0x41ed843cu));
 check(!sameClientCompleteObject(0x41ed7e04u,0x41ed7e0cu));
 check(!sameClientCompleteObject(0xfffffffcu,0x00000630u));
 const ClientClass* rag=matchPinnedClientClass(0x26230000u,0x267b0bacu,0x267b0b5cu);
 check(rag&&rag->id==5&&rag->primaryRva==0x580c64u);
 check(!matchPinnedClientClass(0x26230000u,0x267b0bacu,0x267b0b58u));
 std::cout<<"Studio layout fixture passed\n";
}
