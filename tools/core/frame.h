// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
namespace ldgf::core {
// Private normalized identities. No guessed LDB layouts, no cross-process pointers.
// A source may be ready before a target has been acquired.
using U64=std::uint64_t;
struct Source {
 U64 generation{},epoch{},serial{};
 unsigned width{},height{};
 bool valid()const noexcept{return generation&&epoch&&serial&&width&&height;}
 bool follows(const Source& p)const noexcept{
  return valid()&&p.valid()&&generation==p.generation&&epoch==p.epoch&&
         width==p.width&&height==p.height&&serial>p.serial&&serial-p.serial==1;
 }
};
struct Target {
 U64 owner{},device{},swapchain{},generation{},frame{},acquire{};
 unsigned index=UINT32_MAX,width{},height{};
 bool valid()const noexcept{
  return owner&&device&&swapchain&&generation&&frame&&acquire&&
         index!=UINT32_MAX&&width&&height;
 }
 bool matches(const Target& b)const noexcept{
  return valid()&&owner==b.owner&&device==b.device&&swapchain==b.swapchain&&
         generation==b.generation&&frame==b.frame&&acquire==b.acquire&&
         index==b.index&&width==b.width&&height==b.height;
 }
};
enum class Path { Bypass, Legacy, Native };
enum Capability : unsigned { Device=1, Resources=2, Sync=4, OrderedPass=8,
                              Swapchain=16, ExactAcquire=32 };
constexpr unsigned required=Device|Resources|Sync|OrderedPass|Swapchain|ExactAcquire;
// No mid-session switching. A rejected native request never starts a second provider.
constexpr Path select(bool legacy,bool native,unsigned caps) noexcept {
 if(legacy==native)return Path::Bypass;
 if(native)return (caps&required)==required?Path::Native:Path::Bypass;
 return Path::Legacy;
}
struct Reader {unsigned family=UINT32_MAX,index=UINT32_MAX;bool advertised=false;};
struct Backend {
 Path path=Path::Bypass;
 void* context=nullptr;
 Reader (*privateReader)(void*,const Target&,unsigned) noexcept=nullptr;
 Reader reader(const Target& target,unsigned producer,unsigned consumer,bool shared)const noexcept{
  if(path==Path::Bypass||!context||!privateReader||!target.valid()||
     producer==UINT32_MAX||consumer==UINT32_MAX||producer==consumer||!shared)return {};
  auto r=privateReader(context,target,consumer);
  if(!r.advertised||r.family!=consumer||r.index==UINT32_MAX)return {};
  return r;
 }
};
// Exactly one presentation decision per Acquire. A failed queue operation after
// consumption is ambiguous and must never cause a second native Present.
class Window {
 Target active{},previous{};
 bool open=false,fault=false;
 public:
 bool begin(Target t)noexcept{
  if(open||fault||!t.valid())return false;
  if(previous.valid()&&(previous.owner!=t.owner||previous.device!=t.device||
     previous.swapchain!=t.swapchain||previous.generation!=t.generation||
     t.acquire<=previous.acquire))return false;
  active=t;open=true;return true;
 }
 bool claim(const Target& t)noexcept{
  if(!open||fault||!active.matches(t))return false;
  open=false;previous=active;return true;
 }
 void quarantine()noexcept{fault=true;}
};
}
