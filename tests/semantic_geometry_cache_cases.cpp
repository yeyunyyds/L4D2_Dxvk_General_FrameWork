#include "geometry_cache.h"
#include <cstdlib>
#include <iostream>
using namespace ldgf::semantic;
using namespace ldgf::semantic::geometry;
static void check(bool ok){if(!ok)std::exit(1);}
template<class T> void append(std::vector<uint8_t>& v,const T& x){auto p=reinterpret_cast<const uint8_t*>(&x);v.insert(v.end(),p,p+sizeof(x));}
int main(){
 std::vector<uint8_t> bytes={'L','D','G','1'};
 for(uint32_t v:{1u,123u,1u,3u,3u,1u})append(bytes,v);
 bytes.resize(124,0x42);
 Affine bind={1,0,0,2,0,1,0,0,0,0,1,0};append(bytes,bind);
 Vertex v={{0,0,0},{0,0,0,0},{1,0,0,0}};
 for(unsigned i=0;i<3;++i){v.position[0]=float(i);append(bytes,v);}
 Range range{0,0,1,1,0,3,0};append(bytes,range);
 for(uint32_t i=0;i<3;++i)append(bytes,i);
 Cache cache;auto m=cache.insert(bytes.data(),bytes.size());check(bool(m));
 check(cache.insert(bytes.data(),bytes.size())==m);
 auto malformed=bytes;malformed.back()=1;check(!decode(malformed.data(),malformed.size()));
 check(!decode(bytes.data(),bytes.size()-1));
 auto altered=bytes;altered[124+48+3]=0x3f;check(!cache.insert(altered.data(),altered.size()));
 Affine current={0.0001f,0,0,1,0,0.0001f,0,2,0,0,0.0001f,3},p{};
 check(normalize(*m,Space::BoneToWorld,&current,1,&p));
 check(std::abs(p[3]-1.0002f)<1e-6&&p[0]==current[0]);
 check(normalize(*m,Space::PoseToWorld,&current,1,&p)&&p==current);
 pose::Pair pair{&p,&p,1};Draw draw[1];
 check(plan(*m,0,0,pair,false,draw,1).status==PlanStatus::UnverifiedCoverage);
 check(plan(*m,1,0,pair,true,draw,1).status==PlanStatus::UnsupportedLod);
 check(plan(*m,0,0,pair,true,draw,1).status==PlanStatus::Ready&&draw[0].indexCount==3);
 check(plan(*m,0,0,pair,true,nullptr,0).status==PlanStatus::Capacity);
 std::cout<<"geometry cache fixtures passed\n";
}
