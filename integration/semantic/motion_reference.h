#pragma once
// Portable CPU oracle for the future GPU motion pass, not a per-draw CPU runtime.
// Column vectors, row-major matrices, D3D clip Z [0,1], top-left pixel origin.
#include "semantic_camera.h"
#include <cstdint>
namespace ldgf::semantic::motion {
using Vec3=std::array<double,3>;
using Vec4=std::array<double,4>;
using Affine=std::array<float,12>;
struct Pixel { double x=0,y=0,z=0; };
struct Velocity { double x=0,y=0; bool valid=false; };
inline bool finite(const Vec3& p) noexcept {
  return std::isfinite(p[0])&&std::isfinite(p[1])&&std::isfinite(p[2]);
}
inline Vec3 transform(const Affine& a,const Vec3& p) noexcept {
  Vec3 out{};
  for(std::size_t i=0;i<3;++i)
    out[i]=double(a[i*4])*p[0]+double(a[i*4+1])*p[1]+double(a[i*4+2])*p[2]+a[i*4+3];
  return out;
}
inline bool project(const Matrix& vp,const Vec3& p,uint32_t width,uint32_t height,Pixel& out) noexcept {
  out={};
  if(!width||!height||!finite(p))return false;
  Vec4 v{p[0],p[1],p[2],1},clip{};
  for(std::size_t i=0;i<4;++i){
    for(std::size_t j=0;j<4;++j)clip[i]+=double(vp[i*4+j])*v[j];
    if(!std::isfinite(clip[i]))return false;
  }
  if(clip[3]<=1e-8)return false;
  const double x=clip[0]/clip[3],y=clip[1]/clip[3],z=clip[2]/clip[3];
  if(z<0||z>1||x< -1||x>1||y< -1||y>1)return false;
  out={(x+1)*0.5*width,(1-y)*0.5*height,z};return true;
}
inline Velocity velocity(const Matrix& now,const Matrix& previous,const Vec3& currentWorld,
                         const Vec3& previousWorld,uint32_t width,uint32_t height) noexcept {
  Pixel c{},p{};
  if(!project(now,currentWorld,width,height,c)||!project(previous,previousWorld,width,height,p))return {};
  return {p.x-c.x,p.y-c.y,true};
}
inline Velocity rigid(const Matrix& now,const Matrix& previous,const Affine& currentObject,
                      const Affine& previousObject,const Vec3& local,uint32_t width,uint32_t height) noexcept {
  return velocity(now,previous,transform(currentObject,local),transform(previousObject,local),width,height);
}
struct Vertex {
  Vec3 bindPosition{};
  std::array<uint16_t,4> bone{};
  std::array<float,4> weight{};
};
// Palettes must already map bind-pose positions into world space, including
// inverse-bind and model transforms. Raw bone-to-world is not a skinning palette.
inline bool skin(const Vertex& v,const Affine* palette,std::size_t count,Vec3& result) noexcept {
  result={};
  if(!palette||!count||!finite(v.bindPosition))return false;
  double total=0;
  for(std::size_t i=0;i<4;++i){
    const double w=v.weight[i];
    if(!std::isfinite(w)||w<0||w>1)return false;
    if(w==0)continue;
    if(v.bone[i]>=count)return false;
    const auto p=transform(palette[v.bone[i]],v.bindPosition);
    if(!finite(p))return false;
    for(std::size_t j=0;j<3;++j)result[j]+=w*p[j];
    total+=w;
  }
  if(!std::isfinite(total)||std::abs(total-1)>1e-4)return false;
  return finite(result);
}
inline Velocity skinned(const Matrix& now,const Matrix& previous,const Vertex& v,
                        const Affine* currentPalette,const Affine* previousPalette,
                        std::size_t count,uint32_t width,uint32_t height) noexcept {
  Vec3 c{},p{};
  if(!skin(v,currentPalette,count,c)||!skin(v,previousPalette,count,p))return {};
  return velocity(now,previous,c,p,width,height);
}
}
