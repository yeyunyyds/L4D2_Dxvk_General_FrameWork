#pragma once
// Single-owner bounded pose history. Capture owns palette copies; no game
// pointers retained. Pairs are borrowed only until finish/reset/next begin.
// GPU upload must copy/retain them before that point.
#include "frame_coordinator.h"
#include "motion_reference.h"
#include <vector>
#include <cstring>
#include <algorithm>

namespace ldgf::semantic::pose {
using motion::Affine;
struct Identity {
  uint64_t instance=0, incarnation=0, model=0, revision=0, topology=0, view=0;
  uint32_t lod=0, body=0, skin=0;
  bool valid() const noexcept {return instance&&incarnation&&model&&revision&&topology&&view;}
  bool operator==(const Identity& x) const noexcept {
    return instance==x.instance&&incarnation==x.incarnation&&model==x.model&&revision==x.revision
      &&topology==x.topology&&view==x.view&&lod==x.lod&&body==x.body&&skin==x.skin;
  }
};
enum class Result : uint8_t { Accepted, Duplicate, Conflict, Invalid, Full, WrongFrame };
struct Pair {
  const Affine* current=nullptr;
  const Affine* previous=nullptr;
  uint32_t count=0;
  explicit operator bool() const noexcept {return current&&previous&&count;}
};
struct Stats {uint64_t accepted=0,duplicates=0,conflicts=0,invalid=0,full=0,committed=0;};
class History {
  struct Entry {Identity id{}; uint32_t offset=0,count=0; bool occupied=false,conflict=false;};
  struct Arena {
    Key key{};
    std::vector<Entry> table;
    std::vector<Affine> palettes;
    uint32_t used=0, entries=0;
    bool complete=false;
    Arena(uint32_t slots,uint32_t bones):table(slots),palettes(bones){}
    void clear(Key k={}) noexcept {key=k;used=entries=0;complete=false;std::fill(table.begin(),table.end(),Entry{});}
  };
  Arena arenas_[2];
  unsigned write_=0;
  bool open_=false,sealed_=false,previous_=false,overflow_=false;
  Key last_{};
  Stats stats_{};
  static uint32_t slots(uint32_t n) noexcept {
    n=std::max(2u,std::min(n,8192u));
    uint32_t p=1;while(p<n*2)p*=2;return p;
  }
  static uint32_t bones(uint32_t n) noexcept {return std::max(1u,std::min(n,262144u));}
  static uint64_t hash(const Identity& id) noexcept {
    // Same instance/view maps to same probe chain even if its topology changes.
    uint64_t v=id.instance^(id.view*0x9e3779b97f4a7c15ull);
    v^=v>>30;v*=0xbf58476d1ce4e5b9ull;v^=v>>27;v*=0x94d049bb133111ebull;return v^(v>>31);
  }
  static const Entry* find(const Arena& a,const Identity& id) noexcept {
    const auto mask=a.table.size()-1;auto i=std::size_t(hash(id))&mask;
    for(std::size_t n=0;n<a.table.size();++n,i=(i+1)&mask){
      const auto& e=a.table[i];
      if(!e.occupied)return &e;
      if(e.id.instance==id.instance&&e.id.view==id.view)return &e;
    }
    return nullptr;
  }
  Arena& cur() noexcept{return arenas_[write_];}
  const Arena& cur() const noexcept{return arenas_[write_];}
  const Arena& prev() const noexcept{return arenas_[write_^1u];}
public:
  explicit History(uint32_t instances=4096,uint32_t matrices=65536)
    :arenas_{Arena(slots(instances),bones(matrices)),Arena(slots(instances),bones(matrices))}{}
  History(const History&)=delete;
  History& operator=(const History&)=delete;
  void reset() noexcept {
    open_=sealed_=previous_=overflow_=false;last_={};arenas_[0].clear();arenas_[1].clear();
  }
  bool begin(Key key) noexcept {
    if(open_||!key.valid())return false;
    if(last_.valid()&&(key.device!=last_.device||key.generation<last_.generation||
       (key.generation==last_.generation&&key.frame<=last_.frame)))return false;
    if(previous_&&(!(prev().key.device==key.device&&prev().key.generation==key.generation&&
       key.frame>prev().key.frame&&key.frame-prev().key.frame==1)))previous_=false;
    cur().clear(key);last_=key;open_=true;sealed_=overflow_=false;return true;
  }
  Result capture(Key key,const Identity& id,const Affine* palette,uint32_t count) noexcept {
    if(!open_||sealed_||!(key==cur().key))return Result::WrongFrame;
    if(!id.valid()){++stats_.invalid;overflow_=true;return Result::Invalid;}
    auto& a=cur();auto* e=const_cast<Entry*>(find(a,id));
    if(!e){++stats_.full;overflow_=true;return Result::Full;}
    if(!palette||!count||count>256){
      if(e->occupied)e->conflict=true;
      ++stats_.invalid;overflow_=true;return Result::Invalid;
    }
    for(uint32_t i=0;i<count;++i)for(float v:palette[i])if(!std::isfinite(v)){
      if(e->occupied)e->conflict=true;
      ++stats_.invalid;overflow_=true;return Result::Invalid;
    }
    if(e->occupied){
      if(!e->conflict&&e->id==id&&e->count==count&&
         std::memcmp(a.palettes.data()+e->offset,palette,std::size_t(count)*sizeof(Affine))==0){
        ++stats_.duplicates;return Result::Duplicate;
      }
      e->conflict=true;++stats_.conflicts;return Result::Conflict;
    }
    if(a.entries>=a.table.size()/2||count>a.palettes.size()-a.used){
      ++stats_.full;overflow_=true;return Result::Full;
    }
    *e={id,a.used,count,true,false};
    std::copy_n(palette,count,a.palettes.data()+a.used);a.used+=count;++a.entries;++stats_.accepted;
    return Result::Accepted;
  }
  bool seal(Key key) noexcept {
    if(!open_||sealed_||!(key==cur().key))return false;
    sealed_=true;cur().complete=!overflow_;return cur().complete;
  }
  Pair pair(Key key,const Identity& id) const noexcept {
    if(!open_||!sealed_||!cur().complete||!previous_||!(key==cur().key)||!id.valid())return {};
    const auto* c=find(cur(),id);const auto* p=find(prev(),id);
    if(!c||!p||!c->occupied||!p->occupied||c->conflict||p->conflict||
       !(c->id==id)||!(p->id==id)||c->count!=p->count)return {};
    return {cur().palettes.data()+c->offset,prev().palettes.data()+p->offset,c->count};
  }
  // Only commit after corresponding native frame/inputs were accepted.
  bool finish(Key key,bool accepted) noexcept {
    if(!open_)return false;
    const bool ok=sealed_&&cur().complete&&key==cur().key&&accepted;
    previous_=ok;
    if(ok){write_^=1u;++stats_.committed;}
    open_=sealed_=false;return ok;
  }
  Stats stats() const noexcept{return stats_;}
};
}
