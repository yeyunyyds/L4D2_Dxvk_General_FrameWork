#pragma once
// Local derived geometry only; exact runtime name + checksum + bones.
// Python prepares a manifest from a unique, hash-verified asset report.
// The Host rechecks the cache blob hash and source revision before decode.
#include "../../integration/semantic/geometry_cache.h"
#include "model_path.h"
#include <windows.h>
#include <bcrypt.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <map>
#include <string>
#include <vector>
#pragma comment(lib,"bcrypt.lib")
namespace ldgf_live {
namespace geo=ldgf::semantic::geometry;
inline int nibble(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;}
inline bool unhex(const std::string& s,uint8_t* out,size_t n){
 if(s.size()!=n*2)return false;
 for(size_t i=0;i<n;++i){int a=nibble(s[2*i]),b=nibble(s[2*i+1]);if(a<0||b<0)return false;out[i]=uint8_t(a*16+b);}
 return true;
}
inline bool sha256(const std::vector<uint8_t>& b,const std::string& expected){
 uint8_t want[32]{},got[32]{};if(!unhex(expected,want,32)||b.empty()||b.size()>32u*1024*1024)return false;
 BCRYPT_ALG_HANDLE alg=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;
 DWORD bytes=0,n=0;bool ok=false;
 if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0){
  if(BCryptGetProperty(alg,BCRYPT_OBJECT_LENGTH,reinterpret_cast<PUCHAR>(&bytes),sizeof(bytes),&n,0)>=0&&n==sizeof(bytes)&&bytes&&bytes<=65536){
   std::vector<uint8_t> object(bytes);
   if(BCryptCreateHash(alg,&hash,object.data(),bytes,nullptr,0,0)>=0){
    ok=BCryptHashData(hash,const_cast<PUCHAR>(b.data()),ULONG(b.size()),0)>=0&&BCryptFinishHash(hash,got,sizeof(got),0)>=0&&!std::memcmp(got,want,32);
    BCryptDestroyHash(hash);hash=nullptr;
   }
  }
  BCryptCloseAlgorithmProvider(alg,0);
 }
 return ok;
}
inline std::string modelName(const ldgf_bridge::Pose& p){
 const auto* s=reinterpret_cast<const char*>(p.h.modelName);
 size_t n=0;while(n<64&&s[n])++n;
 if(!n||n==64)return {};
 return canonicalModelName(s,n);
}
struct Entry {std::string digest;std::array<uint8_t,96> revision{};};
using Key=std::tuple<std::string,uint32_t,uint32_t>;
class Models {
 std::filesystem::path root;
 std::map<Key,Entry> entries;
 std::map<Key,bool> refused;
 geo::Cache cache{64u*1024*1024};
 bool attempted=false;
 std::filesystem::file_time_type indexTime{};
public:
 size_t loadIndex(HMODULE module){
  if(root.empty()){
   wchar_t path[32768]{};DWORD n=GetModuleFileNameW(module,path,32768);
   if(!n||n>=32768)return entries.size();
   root=std::filesystem::path(path).parent_path()/L"LDGFModels";
  }
  std::error_code ec;const auto stamp=std::filesystem::last_write_time(root/L"index.tsv",ec);
  if(ec||(attempted&&stamp==indexTime))return entries.size();
  std::ifstream f(root/L"index.tsv",std::ios::binary|std::ios::ate);
  auto size=f.tellg();if(size<=0||size>256*1024)return entries.size();
  f.seekg(0);std::string line;
  if(!std::getline(f,line)||line!="LDGF_MODELS_1")return entries.size();
  std::map<Key,Entry> next;std::map<Key,bool> ambiguous;
  while(std::getline(f,line)&&next.size()<256){
   std::istringstream row(line);std::string name,ck,bones,digest,revision,extra;
   if(!(row>>name>>ck>>bones>>digest>>revision)||(row>>extra))continue;
   uint8_t checksum[4]{},sha[32]{};Entry e{};
   if(!unhex(ck,checksum,4)||!unhex(digest,sha,32)||!unhex(revision,e.revision.data(),96))continue;
   uint32_t b=0;for(char c:bones){if(c<'0'||c>'9'||b>256){b=0;break;}b=b*10+uint32_t(c-'0');}
   uint32_t c=(uint32_t(checksum[0])<<24)|(uint32_t(checksum[1])<<16)|(uint32_t(checksum[2])<<8)|checksum[3];
   if(!c||!b||b>256)continue;e.digest=digest;
   name=canonicalModelName(name.data(),name.size());if(name.empty())continue;
   Key k{name,c,b};auto it=next.find(k);
   if(it!=next.end()){if(it->second.digest!=e.digest||it->second.revision!=e.revision)ambiguous[k]=true;}
   else next.emplace(k,e);
  }
  if(f.bad())return entries.size();
  // Published atomically by helper; never mix old and new manifests.
  entries.swap(next);refused.swap(ambiguous);cache.reset();indexTime=stamp;attempted=true;
  return entries.size();
 }
 std::shared_ptr<const geo::Mesh> find(const ldgf_bridge::Pose& p,const char*& reason){
  reason="unsupported_model_path";
  const auto name=modelName(p);if(name.empty())return {};
  Key key{name,p.h.checksum,p.h.bones};auto i=entries.find(key);
  reason="index_miss";if(i==entries.end())return {};
  reason="previously_refused_or_ambiguous";if(refused.count(key))return {};
  geo::Revision rev{p.h.checksum,i->second.revision};
  if(auto m=cache.find(rev)){if(m->bind.size()!=p.h.bones){reason="cache_bone_count";return {};}reason="ready";return m;}
  refused[key]=true; // bounded, no repeated disk failures
  std::ifstream f(root/(i->second.digest+".ldg"),std::ios::binary|std::ios::ate);
  reason="cache_file_size_or_missing";auto n=f.tellg();if(n<124||n>32*1024*1024)return {};
  std::vector<uint8_t> raw(static_cast<size_t>(n));f.seekg(0);f.read(reinterpret_cast<char*>(raw.data()),n);
  reason="cache_read_hash_or_revision";if(!f||!sha256(raw,i->second.digest)||std::memcmp(raw.data()+28,rev.hashes.data(),96))return {};
  reason="cache_decode_identity_or_capacity";auto m=cache.insert(raw.data(),raw.size());if(!m||m->revision.checksum!=p.h.checksum||m->bind.size()!=p.h.bones)return {};
  refused.erase(key);reason="ready";return m;
 }
};
struct DrawInput{
 std::shared_ptr<const geo::Mesh> mesh;
 std::vector<uint32_t> indices;
 std::vector<geo::Affine> current,previous;
};
inline bool prepare(const ldgf_bridge::Pose& a,const ldgf_bridge::Pose& b,
 const std::shared_ptr<const geo::Mesh>& mesh,DrawInput& out,const char*& reason){
 reason="geometry_identity_lod_or_capacity";
 if(!mesh||a.h.lod||a.h.bones<2||a.h.bones!=b.h.bones||mesh->bind.size()!=a.h.bones||
    mesh->vertices.size()>500000||mesh->indices.size()>3000000)return false;
 const auto n=a.h.bones;
 std::vector<geo::Affine> ar(n),br(n);
 std::memcpy(ar.data(),a.matrices,n*48u);std::memcpy(br.data(),b.matrices,n*48u);
 out.current.resize(n);out.previous.resize(n);
 auto space=a.h.kind==0?geo::Space::BoneToWorld:geo::Space::PoseToWorld;
 reason="palette_normalization";
 if(!geo::normalize(*mesh,space,ar.data(),n,out.current.data())||!geo::normalize(*mesh,space,br.data(),n,out.previous.data()))return false;
 for(const auto& r:mesh->ranges)if(a.h.body/r.base%r.models==r.model&&r.count){
  // Strict: do not claim coverage for a partially supported body.
  if(r.special){reason="special_selected_geometry";return false;}
  out.indices.insert(out.indices.end(),mesh->indices.begin()+r.first,mesh->indices.begin()+r.first+r.count);
 }
 reason="empty_selected_geometry";if(out.indices.empty())return false;out.mesh=mesh;reason="ready";return true;
}
}
