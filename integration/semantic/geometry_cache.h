#pragma once
// Immutable CPU-side geometry cache and GPU draw preparation; no device calls.
#include "pose_history.h"
#include <memory>
#include <map>
#include <tuple>
namespace ldgf::semantic::geometry {
using motion::Affine;
struct Revision {
 uint32_t checksum=0;std::array<uint8_t,96> hashes{};
 bool operator<(const Revision& b)const noexcept{return std::tie(checksum,hashes)<std::tie(b.checksum,b.hashes);}
 bool valid()const noexcept{for(auto x:hashes)if(x)return checksum!=0;return false;}
};
struct Vertex {float position[3];uint32_t joints[4];float weights[4];};
static_assert(sizeof(Vertex)==44);
struct Range {uint32_t part,model,base,models,first,count,special;};
static_assert(sizeof(Range)==28);
struct Mesh {Revision revision;std::vector<Affine> bind;std::vector<Vertex> vertices;std::vector<Range> ranges;std::vector<uint32_t> indices;};
inline std::shared_ptr<const Mesh> decode(const uint8_t* data,size_t size){
 if(!data||size<124||size>128u*1024*1024||std::memcmp(data,"LDG1",4))return {};
 uint32_t h[6];std::memcpy(h,data+4,24);
 const auto bones=h[2],nv=h[3],ni=h[4],nr=h[5];
 if(h[0]!=1||!h[1]||!bones||bones>256||!nv||nv>2000000||!ni||ni>12000000||!nr||nr>65536)return {};
 if(124ull+48ull*bones+44ull*nv+28ull*nr+4ull*ni!=size)return {};
 auto m=std::make_shared<Mesh>();m->revision.checksum=h[1];std::memcpy(m->revision.hashes.data(),data+28,96);
 if(!m->revision.valid())return {};
 size_t at=124;
 auto read=[&](auto& v,uint32_t n){v.resize(n);const auto bytes=n*sizeof(v[0]);std::memcpy(v.data(),data+at,bytes);at+=bytes;};
 read(m->bind,bones);read(m->vertices,nv);read(m->ranges,nr);read(m->indices,ni);
 for(const auto& a:m->bind)for(float v:a)if(!std::isfinite(v))return {};
 for(const auto& v:m->vertices){
  double sum=0;
  for(float p:v.position)if(!std::isfinite(p))return {};
  for(unsigned i=0;i<4;++i){const float w=v.weights[i];if(!std::isfinite(w)||w<0||w>1||(w>0&&v.joints[i]>=bones))return {};sum+=w;}
  if(std::abs(sum-1)>1e-4)return {};
 }
 for(auto i:m->indices)if(i>=nv)return {};
 uint32_t end=0,part=0,model=0,base=0,models=0;bool first=true;
 for(const auto& x:m->ranges){
  if(x.part>=1024||!x.base||!x.models||x.models>1024||x.model>=x.models||x.special>1||
     x.first!=end||x.count%3||x.count>ni-end)return {};
  if(first||x.part!=part){
   if((first&&x.part!=0)||(!first&&(x.part!=part+1||model+1!=models))||x.model!=0)return {};
   part=x.part;model=0;base=x.base;models=x.models;first=false;
  }else {if(x.model!=model+1||x.base!=base||x.models!=models)return {};model=x.model;}
  end+=x.count;
 }
 if(end!=ni||model+1!=models)return {};
 return m;
}
class Cache {
 std::map<Revision,std::shared_ptr<const Mesh>> entries_;
 size_t bytes_=0,limit_;
public:
 explicit Cache(size_t limit=256u*1024*1024):limit_(limit){}
 std::shared_ptr<const Mesh> find(const Revision& id)const{auto i=entries_.find(id);return i==entries_.end()?nullptr:i->second;}
 // Loading path only. Verify file SHA outside parser: revision fields alone
 // are labels, not authentication.
 std::shared_ptr<const Mesh> insert(const uint8_t* data,size_t bytes){
  auto m=decode(data,bytes);if(!m)return {};
  if(auto old=find(m->revision)){
   if(old->bind.size()!=m->bind.size()||old->vertices.size()!=m->vertices.size()||
      old->ranges.size()!=m->ranges.size()||old->indices.size()!=m->indices.size()||
      std::memcmp(old->bind.data(),m->bind.data(),m->bind.size()*48)||
      std::memcmp(old->vertices.data(),m->vertices.data(),m->vertices.size()*44)||
      std::memcmp(old->ranges.data(),m->ranges.data(),m->ranges.size()*28)||old->indices!=m->indices)return {};
   return old;
  }
  if(bytes>limit_-bytes_)return {};
  entries_.emplace(m->revision,m);bytes_+=bytes;return m;
 }
 size_t bytes()const noexcept{return bytes_;}
 void reset(){entries_.clear();bytes_=0;}
};
enum class Space {BoneToWorld,PoseToWorld};
inline bool normalize(const Mesh& m,Space space,const Affine* input,uint32_t count,Affine* output)noexcept{
 if(!input||!output||count!=m.bind.size()||!count||count>256)return false;
 for(uint32_t i=0;i<count;++i){
  const auto a=input[i];const auto& b=m.bind[i];Affine result=a;
  if(space==Space::BoneToWorld){
   for(unsigned row=0;row<3;++row)for(unsigned col=0;col<4;++col){
    double v=col==3?a[row*4+3]:0;
    for(unsigned k=0;k<3;++k)v+=double(a[row*4+k])*b[k*4+col];
    result[row*4+col]=float(v);
   }
  }
  for(float v:result)if(!std::isfinite(v))return false;
  output[i]=result;
 }
 return true;
}
struct Draw {uint32_t firstIndex,indexCount;};
enum class PlanStatus {Ready,NoHistory,UnsupportedLod,UnsupportedGeometry,UnverifiedCoverage,Capacity};
struct Plan {PlanStatus status=PlanStatus::NoHistory;uint32_t count=0;};
// Caller must externally verify material/pass/depth coverage. No allocation.
inline Plan plan(const Mesh& m,uint32_t lod,uint32_t body,const pose::Pair& pair,
                 bool coverageVerified,Draw* out,uint32_t capacity)noexcept{
 if(lod)return {PlanStatus::UnsupportedLod,0};
 if(!pair||pair.count!=m.bind.size())return {PlanStatus::NoHistory,0};
 if(!coverageVerified)return {PlanStatus::UnverifiedCoverage,0};
 uint32_t n=0;
 for(const auto& x:m.ranges)if(body/x.base%x.models==x.model&&x.count){
  if(x.special)return {PlanStatus::UnsupportedGeometry,0};
  if(!out||n>=capacity)return {PlanStatus::Capacity,0};
  out[n++]={x.first,x.count};
 }
 return n?Plan{PlanStatus::Ready,n}:Plan{PlanStatus::UnsupportedGeometry,0};
}
}
