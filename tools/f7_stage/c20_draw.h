// SPDX-License-Identifier: MIT
#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
namespace ldgf_f7_draw {
enum class Verdict : std::size_t {not_ready, wrong_device, wrong_thread, no_stage, already_marked, state_query, blend_disabled, depth_enabled, viewport_shape, target_query, identity_not_confirmed, format_or_extent, candidate, budget_skip, count};
inline constexpr std::array names{"not_ready", "wrong_device", "wrong_thread", "no_stage", "already_marked", "state_query", "blend_disabled", "depth_enabled", "viewport_shape", "target_query", "identity_not_confirmed", "format_or_extent", "candidate","budget_skip"};
static_assert(names.size()==static_cast<std::size_t>(Verdict::count));
class Census {
 std::array<std::atomic<std::uint64_t>,names.size()> counts_{};
public:
 Verdict record(Verdict v,bool enabled) noexcept {
  if(enabled)counts_[static_cast<std::size_t>(v)].fetch_add(1,std::memory_order_relaxed);
  return v;
 }
 std::uint64_t read(std::size_t i) const noexcept {return counts_[i].load(std::memory_order_relaxed);}
};
}

namespace ldgf_f7_draw {
template<class Device,class Surface,class Identity,class Format>
Verdict classify(Device* d,Surface*& rt,Surface*& back,D3DVIEWPORT9& viewport,
 D3DSURFACE_DESC& rd,D3DSURFACE_DESC& bd,DWORD& blend,DWORD& depth,
 Identity sameIdentity,Format display, bool (*permit)()=nullptr){
 using DrawVerdict=Verdict;
   if(FAILED(d->GetViewport(&viewport))||
      FAILED(d->GetRenderState(D3DRS_ALPHABLENDENABLE,&blend))||
      FAILED(d->GetRenderState(D3DRS_ZENABLE,&depth)))return DrawVerdict::state_query;
   if(blend==FALSE)return DrawVerdict::blend_disabled;
   if(depth!=D3DZB_FALSE)return DrawVerdict::depth_enabled;
   if(viewport.X||viewport.Y||viewport.MinZ!=0.f||
      viewport.MaxZ!=1.f)return DrawVerdict::viewport_shape;
   if(permit&&!permit())return DrawVerdict::budget_skip;
   if(FAILED(d->GetRenderTarget(0,&rt))||!rt||
      FAILED(d->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back))||!back||
      FAILED(rt->GetDesc(&rd))||FAILED(back->GetDesc(&bd)))return DrawVerdict::target_query;
   if(!sameIdentity(rt,back))return DrawVerdict::identity_not_confirmed;
   if(!(rd.Format==bd.Format&&rd.Width==viewport.Width&&rd.Height==viewport.Height&&
      bd.Width==viewport.Width&&bd.Height==viewport.Height&&
      rd.MultiSampleType==D3DMULTISAMPLE_NONE&&bd.MultiSampleType==D3DMULTISAMPLE_NONE&&
      viewport.Width>=64&&viewport.Height>=64&&viewport.Width<=4096&&viewport.Height<=4096&&
      display(std::uint32_t(bd.Format))))return DrawVerdict::format_or_extent;
   return DrawVerdict::candidate;

}
struct Sample {
 std::atomic<unsigned> state{0};
 unsigned epoch,kind,blend,depth;
 unsigned long long serial;
 D3DVIEWPORT9 view;
 D3DSURFACE_DESC rt,back;
};
struct Trace {
 Census census;
 std::array<std::atomic<unsigned long long>,4> calls{};
 std::array<Sample,names.size()> samples{};
 void remember(Verdict v,unsigned epoch,unsigned long long serial,unsigned kind,
  DWORD blend,DWORD depth,const D3DVIEWPORT9& view,const D3DSURFACE_DESC& rt,const D3DSURFACE_DESC& back) noexcept {
  if(v==Verdict::state_query||v==Verdict::target_query)return;
  auto& s=samples[static_cast<size_t>(v)];
  unsigned empty=0;
  if(s.state.load(std::memory_order_relaxed)||!s.state.compare_exchange_strong(empty,1))return;
  s.epoch=epoch;s.serial=serial;s.kind=kind;s.blend=blend;s.depth=depth;
  s.view=view;s.rt=rt;s.back=back;s.state.store(2,std::memory_order_release);
 }
 void report(FILE* log){
  std::fprintf(log,"LDGF_C20_DRAW cumulative=1");
  for(unsigned i=0;i<4;++i)std::fprintf(log," method%u=%llu",i+1,calls[i].load());
  for(size_t i=0;i<names.size();++i)std::fprintf(log," %s=%llu",names[i],static_cast<unsigned long long>(census.read(i)));
  std::fputc('\n',log);
  for(size_t i=0;i<names.size();++i){
   auto& s=samples[i];if(s.state.load(std::memory_order_acquire)!=2)continue;
   std::fprintf(log,"LDGF_C20_EXAMPLE first=%s epoch=%u serial=%llu method=%u blend=%u depth=%u viewport=%lu,%lu,%lu,%lu,%g,%g targets_known=%u rt=%ux%u,%u,%u back=%ux%u,%u,%u hud_verified=0\n",
    names[i],s.epoch,s.serial,s.kind,s.blend,s.depth,s.view.X,s.view.Y,s.view.Width,s.view.Height,s.view.MinZ,s.view.MaxZ,
    unsigned(s.rt.Width&&s.back.Width),s.rt.Width,s.rt.Height,unsigned(s.rt.Format),unsigned(s.rt.MultiSampleType),
    s.back.Width,s.back.Height,unsigned(s.back.Format),unsigned(s.back.MultiSampleType));
   s.state.store(3,std::memory_order_release);
  }
 }
};
}
