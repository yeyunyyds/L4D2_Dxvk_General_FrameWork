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
 std::cout<<"Studio layout fixture passed\n";
}
