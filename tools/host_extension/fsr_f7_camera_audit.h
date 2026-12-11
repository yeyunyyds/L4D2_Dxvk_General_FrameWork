// SPDX-License-Identifier: MIT
#pragma once
// Descriptive, fail-closed D3D9 fixed-function matrix audit at F7.
// Source-like engines often use shader constants; these transforms are
// CANDIDATES only. No projection agreement/world geometry certification.
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
namespace ldgf_f7_camera {
using Matrix = std::array<float,16>;
struct Observation {
 Matrix view{},projection{};
 bool viewRead=false,projectionRead=false;
};
struct Quality {
 bool viewFinite=false,projectionFinite=false;
 bool viewIdentity=false,projectionIdentity=false;
 bool viewAffineCandidate=false,projectionPerspectiveCandidate=false;
 bool fixedFunctionCandidate=false;
 uint32_t viewDigest=0,projectionDigest=0;
};
struct Delta {
 bool comparable=false,viewChanged=false,projectionChanged=false;
 float viewMaxAbsolute=0,projectionMaxAbsolute=0;
};
constexpr float Epsilon=0.001f;
constexpr float TemporalThreshold=0.0001f;
inline bool finite(const Matrix& m) noexcept {
 for(float f:m)if(!std::isfinite(f)||std::abs(f)>1e8f)return false;
 return true;
}
inline bool close(float a,float b,float tolerance=Epsilon) noexcept {
 return std::fabs(a-b)<=tolerance;
}
inline bool identity(const Matrix& m) noexcept {
 for(uint32_t r=0;r<4;++r)for(uint32_t c=0;c<4;++c)
  if(!close(m[r*4+c],r==c?1.0f:0.0f))return false;
 return true;
}
inline uint32_t hash(const Matrix& m) noexcept {
 uint32_t result=2166136261u;
 for(const auto v:m){
  uint32_t bits=0;std::memcpy(&bits,&v,sizeof(bits));
  for(unsigned i=0;i<4;++i){
   result^=(bits>>(i*8))&0xffu;
   result*=16777619u;
  }
 }
 return result;
}
inline Quality evaluate(const Observation& o) noexcept {
 Quality q{};
 q.viewFinite=o.viewRead&&finite(o.view);
 q.projectionFinite=o.projectionRead&&finite(o.projection);
 if(q.viewFinite){
  q.viewIdentity=identity(o.view);
  q.viewAffineCandidate=close(o.view[3],0.f)&&
    close(o.view[7],0.f)&&close(o.view[11],0.f)&&
    close(o.view[15],1.f);
  q.viewDigest=hash(o.view);
 }
 if(q.projectionFinite){
  q.projectionIdentity=identity(o.projection);
  q.projectionPerspectiveCandidate=
    std::abs(o.projection[11])>0.1f&&
    close(o.projection[15],0.f)&&
    std::abs(o.projection[0])>0.001f&&
    std::abs(o.projection[5])>0.001f;
  q.projectionDigest=hash(o.projection);
 }
 q.fixedFunctionCandidate=q.viewFinite&&q.projectionFinite&&
   q.viewAffineCandidate&&q.projectionPerspectiveCandidate&&
   !q.projectionIdentity;
 return q;
}
inline Delta compare(const Observation& a,const Observation& b)noexcept {
 Delta d{};
 const auto x=evaluate(a),y=evaluate(b);
 d.comparable=x.viewFinite&&x.projectionFinite&&
              y.viewFinite&&y.projectionFinite;
 if(!d.comparable)return d;
 for(unsigned i=0;i<16;++i){
  float v=std::abs(a.view[i]-b.view[i]);
  float p=std::abs(a.projection[i]-b.projection[i]);
  if(v>d.viewMaxAbsolute)d.viewMaxAbsolute=v;
  if(p>d.projectionMaxAbsolute)d.projectionMaxAbsolute=p;
 }
 d.viewChanged=d.viewMaxAbsolute>TemporalThreshold;
 d.projectionChanged=d.projectionMaxAbsolute>TemporalThreshold;
 return d;
}
} // namespace ldgf_f7_camera
