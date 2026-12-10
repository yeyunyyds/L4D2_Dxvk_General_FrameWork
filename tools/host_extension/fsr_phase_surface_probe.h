// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

// Read-only, transport-keyed identity comparisons of currently bound native
// D3D9/DXVK surfaces. Opaque borrowed image IDs are NEVER a GPU lease or a
// renderer-attested world/depth frame. Do not dereference retained identities.
namespace ldgf_phase_surface {
struct Image {
 uint64_t id=0;
 uint32_t format=0,layout=0,width=0,height=0;
 bool available=false;
};
struct Pair {
 Image color{},depth{};
 bool full()const noexcept{
  return color.available&&depth.available&&color.id&&depth.id&&
    color.id!=depth.id&&color.width==depth.width&&
    color.height==depth.height&&color.width>=64&&color.height>=64;
 }
};
struct Comparison {
 bool sampled=false,complete=false;
 bool sameColor=false,sameDepth=false,sameExtent=false;
 bool sameFormats=false,sameLayouts=false;
 bool ordered=false;
 // These can NEVER be inferred from GetRenderTarget/GetDepthStencilSurface.
 bool worldRenderVerified=false,preHudVerified=false,depthPixelsVerified=false;
 bool gpuLease=false,fsr3Dispatch=false;
};
class Gate {
 uint32_t hostGen_=0,view_=0,depthUid_=0,hudUid_=0;
 uint64_t frame_=0;
 Pair depth_{},hud_{};
 bool armed_=false,hudSeen_=false,hudComplete_=false;
 uint32_t samples_=0,complete_=0,invalid_=0;
 static bool extent(const Pair& a,const Pair& b)noexcept{
  return a.color.width==b.color.width&&a.color.height==b.color.height&&
    a.depth.width==b.depth.width&&a.depth.height==b.depth.height;
 }
 static Comparison compare(const Pair& a,const Pair& b)noexcept{
  Comparison r{};r.sampled=true;r.complete=a.full()&&b.full();
  if(!r.complete)return r;
  r.sameColor=a.color.id==b.color.id;
  r.sameDepth=a.depth.id==b.depth.id;
  r.sameExtent=extent(a,b);
  r.sameFormats=a.color.format==b.color.format&&
    a.depth.format==b.depth.format;
  r.sameLayouts=a.color.layout==b.color.layout&&
    a.depth.layout==b.depth.layout;
  return r;
 }
public:
 void clear()noexcept{
  hostGen_=view_=depthUid_=hudUid_=0;frame_=0;
  depth_={};hud_={};armed_=hudSeen_=hudComplete_=false;
 }
 void reset()noexcept{
  clear();samples_=complete_=invalid_=0;
 }
 bool depth(uint32_t hostGen,uint32_t view,uint64_t frame,
            uint32_t msgUid,const Pair& snapshot)noexcept{
  clear();++samples_;
  if(!hostGen||!view||!frame||!msgUid){
   ++invalid_;return false;
  }
  hostGen_=hostGen;view_=view;frame_=frame;depthUid_=msgUid;
  depth_=snapshot;armed_=true;
  if(!depth_.full())++invalid_;
  return depth_.full();
 }
 Comparison hud(uint32_t hostGen,uint32_t view,uint64_t frame,
                uint32_t msgUid,const Pair& snapshot)noexcept{
  ++samples_;Comparison r{};
  if(!armed_||hudSeen_||hostGen_!=hostGen||view_!=view||
     frame_!=frame||msgUid<=depthUid_){
   ++invalid_;clear();return r;
  }
  hud_=snapshot;hudUid_=msgUid;hudSeen_=true;
  r=compare(depth_,hud_);r.ordered=true;
  hudComplete_=r.complete;
  if(!r.complete)++invalid_;else ++complete_;
  return r;
 }
 Comparison present(uint32_t hostGen,uint32_t view,uint32_t presentUid,
                    const Pair& snapshot)noexcept{
  ++samples_;Comparison r{};
  if(!armed_||!hudSeen_||hostGen_!=hostGen||view_!=view||
      !presentUid||!depthUid_){
   ++invalid_;clear();return r;
  }
  if(hudComplete_)r=compare(hud_,snapshot);
  else r.sampled=true;
  r.ordered=true;
  if(!r.complete)++invalid_;
  clear();return r;
 }
 uint32_t samples()const noexcept{return samples_;}
 uint32_t complete()const noexcept{return complete_;}
 uint32_t invalid()const noexcept{return invalid_;}
};
} // namespace ldgf_phase_surface
