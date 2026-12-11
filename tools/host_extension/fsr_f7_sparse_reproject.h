// SPDX-License-Identifier: MIT
#pragma once
// Bounded CPU analysis of already-fenced, sparse D24 depth tiles.
// It tests ONE explicitly declared hypothesis: row-major world-to-clip
// matrices, column vectors, D3D depth Z in [0,1] and top-left screen Y.
// It never infers motion vectors or calls a Vulkan/D3D9 API.
#include "fsr_f7_depth_pixels.h"
#include "fsr_f7_camera_audit.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace ldgf_f7_sparse {
using Matrix=ldgf_f7_camera::Matrix;
using Words=std::array<uint32_t,ldgf_f7_pixels::Samples>;
struct Frame {
 Words words{};
 uint32_t width=0,height=0;
 bool valid=false;
};
struct Metrics {
 uint32_t nonClearCurrent=0,projectedInside=0,overlap=0,agree=0;
 uint32_t disagree=0,coveredTiles=0,invalidHomogeneous=0;
 bool invertible=false,comparable=false,coverageSufficient=false;
 double meanAbsoluteDepthError=0,maxAbsoluteDepthError=0;
 // Rigid-camera-only pixel displacement (current pixel -> prior pixel).
 // Only matched depth-agreeing sparse pixels contribute to these fields.
 uint32_t motionMatches=0;
 double meanMotionXPixels=0,meanMotionYPixels=0;
 double maxMotionPixels=0;
 bool rigidMotionCandidate=false;
};
constexpr double Tolerance=0.002; // Normalized D24 threshold, research only.
inline bool inverse(const Matrix& m,std::array<double,16>& out)noexcept {
 if(!ldgf_f7_camera::finite(m))return false;
 double a[4][8]{};
 for(int r=0;r<4;++r){
  for(int c=0;c<4;++c)a[r][c]=double(m[r*4+c]);
  a[r][r+4]=1;
 }
 for(int c=0;c<4;++c){
  int pivot=c;
  for(int r=c+1;r<4;++r)
   if(std::abs(a[r][c])>std::abs(a[pivot][c]))pivot=r;
  if(!std::isfinite(a[pivot][c])||std::abs(a[pivot][c])<1e-10)
   return false;
  if(pivot!=c)for(int k=0;k<8;++k)std::swap(a[c][k],a[pivot][k]);
  const double divisor=a[c][c];
  for(int k=0;k<8;++k)a[c][k]/=divisor;
  for(int r=0;r<4;++r)if(r!=c){
   const double mult=a[r][c];
   for(int k=0;k<8;++k)a[r][k]-=mult*a[c][k];
  }
 }
 for(int r=0;r<4;++r)for(int c=0;c<4;++c){
  out[r*4+c]=a[r][c+4];
  if(!std::isfinite(out[r*4+c])||std::abs(out[r*4+c])>1e10)return false;
 }
 return true;
}
inline std::array<double,4> transform(const Matrix& m,
                                      const std::array<double,4>& v)noexcept {
 std::array<double,4> out{};
 for(int r=0;r<4;++r)for(int c=0;c<4;++c)out[r]+=double(m[r*4+c])*v[c];
 return out;
}
inline std::array<double,4> transform(const std::array<double,16>& m,
                                      const std::array<double,4>& v)noexcept {
 std::array<double,4> out{};
 for(int r=0;r<4;++r)for(int c=0;c<4;++c)out[r]+=m[r*4+c]*v[c];
 return out;
}
// Return location within one of the 25 readback patches, or -1.
inline int patchIndex(uint32_t w,uint32_t h,int px,int py)noexcept {
 if(px<0||py<0||px>=int(w)||py>=int(h))return -1;
 for(uint32_t iy=0;iy<ldgf_f7_pixels::Grid;++iy){
  const auto sy=int(ldgf_f7_pixels::offset(h,iy));
  if(py<sy||py>=sy+int(ldgf_f7_pixels::Tile))continue;
  for(uint32_t ix=0;ix<ldgf_f7_pixels::Grid;++ix){
   const auto sx=int(ldgf_f7_pixels::offset(w,ix));
   if(px<sx||px>=sx+int(ldgf_f7_pixels::Tile))continue;
   const uint32_t cell=iy*ldgf_f7_pixels::Grid+ix;
   return int(cell*ldgf_f7_pixels::PixelsPerTile+
              uint32_t(py-sy)*ldgf_f7_pixels::Tile+uint32_t(px-sx));
  }
 }
 return -1;
}
inline Metrics assess(const Frame& previous,const Matrix& previousClip,
                      const Frame& current,const Matrix& currentClip)noexcept {
 Metrics s{};
 if(!previous.valid||!current.valid||previous.width!=current.width||
    previous.height!=current.height||current.width<64||
    current.height<64||current.width>2560||current.height>1440||
    !ldgf_f7_camera::finite(previousClip))return s;
 std::array<double,16> inverseCurrent{};
 if(!inverse(currentClip,inverseCurrent))return s;
 s.invertible=true;
 const auto w=double(current.width),h=double(current.height);
 uint32_t tileMask=0;
 double errors=0,dxTotal=0,dyTotal=0;
 for(uint32_t tile=0;tile<ldgf_f7_pixels::Tiles;++tile){
  const uint32_t iy=tile/ldgf_f7_pixels::Grid;
  const uint32_t ix=tile%ldgf_f7_pixels::Grid;
  const uint32_t sx=ldgf_f7_pixels::offset(current.width,ix);
  const uint32_t sy=ldgf_f7_pixels::offset(current.height,iy);
  for(uint32_t p=0;p<ldgf_f7_pixels::PixelsPerTile;++p){
   const uint32_t packed=current.words[tile*ldgf_f7_pixels::PixelsPerTile+p]&
                          ldgf_f7_pixels::Mask;
   if(packed==ldgf_f7_pixels::Mask||packed==0)continue;
   ++s.nonClearCurrent;
   const double x=double(sx+p%ldgf_f7_pixels::Tile)+0.5;
   const double y=double(sy+p/ldgf_f7_pixels::Tile)+0.5;
   const double depth=double(packed)/double(ldgf_f7_pixels::Mask);
   const std::array<double,4> clip={
    2.0*x/w-1.0,1.0-2.0*y/h,depth,1.0};
   const auto world=transform(inverseCurrent,clip);
   if(!std::isfinite(world[3])||std::abs(world[3])<1e-9){
    ++s.invalidHomogeneous;continue;
   }
   const std::array<double,4> homogeneousWorld={
    world[0]/world[3],world[1]/world[3],
    world[2]/world[3],1.0};
   const auto priorClip=transform(previousClip,homogeneousWorld);
   if(!std::isfinite(priorClip[3])||priorClip[3]<=1e-9){
    ++s.invalidHomogeneous;continue;
   }
   const double a=priorClip[0]/priorClip[3];
   const double b=priorClip[1]/priorClip[3];
   const double z=priorClip[2]/priorClip[3];
   if(!std::isfinite(a)||!std::isfinite(b)||!std::isfinite(z)||
      a<-1.0||a>1.0||b<-1.0||b>1.0||z<0.0||z>1.0)continue;
   ++s.projectedInside;
   const int px=int(std::lround((a+1.0)*w*0.5-0.5));
   const int py=int(std::lround((1.0-b)*h*0.5-0.5));
   const int idx=patchIndex(current.width,current.height,px,py);
   if(idx<0)continue;
   const auto old=previous.words[size_t(idx)]&ldgf_f7_pixels::Mask;
   if(old==0||old==ldgf_f7_pixels::Mask)continue;
   ++s.overlap;
   tileMask|=1u<<(uint32_t(idx)/ldgf_f7_pixels::PixelsPerTile);
   const double error=std::abs(z-double(old)/double(ldgf_f7_pixels::Mask));
   errors+=error;
   if(error>s.maxAbsoluteDepthError)s.maxAbsoluteDepthError=error;
   if(error<=Tolerance){
    ++s.agree;
    const double priorX=(a+1.0)*w*0.5;
    const double priorY=(1.0-b)*h*0.5;
    const double dx=priorX-x,dy=priorY-y;
    if(std::isfinite(dx)&&std::isfinite(dy)){
     ++s.motionMatches;dxTotal+=dx;dyTotal+=dy;
     const double length=std::hypot(dx,dy);
     if(length>s.maxMotionPixels)s.maxMotionPixels=length;
    }
   } else ++s.disagree;
  }
 }
 for(unsigned i=0;i<ldgf_f7_pixels::Tiles;++i)
  if(tileMask&(1u<<i))++s.coveredTiles;
 s.meanAbsoluteDepthError=s.overlap?errors/double(s.overlap):0.0;
 s.comparable=s.invertible&&s.nonClearCurrent>0;
 s.coverageSufficient=s.overlap>=16&&s.coveredTiles>=2;
 if(s.motionMatches){
  s.meanMotionXPixels=dxTotal/double(s.motionMatches);
  s.meanMotionYPixels=dyTotal/double(s.motionMatches);
 }
 // This is a sparse rigid-background candidate ONLY; it does not cover
 // animated entities, alpha layers, HUD or occlusion/disocclusion.
 s.rigidMotionCandidate=s.coverageSufficient&&s.agree>=16&&
     (s.agree*5u>=s.overlap*4u);
 return s;
}
} // namespace ldgf_f7_sparse
