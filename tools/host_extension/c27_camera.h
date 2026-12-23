// SPDX-License-Identifier: MIT
#pragma once
#include "fsr_f7_camera_push_contract.h"
#include "fsr_asteria_v2_ticket.h"
#include <chrono>

namespace c27_camera {
using Clock=std::chrono::steady_clock;
enum class Result:unsigned { Candidate,Missing,WrongPair,Timing,View,Projection,Changed,Extent };
struct Sample:ldgf_f7_camera_push::Frame {
 unsigned width=0,height=0,thread=0,uid=0;
 Clock::time_point time{};
};
template<class R> inline Sample sample(const R& r)noexcept{
 Sample s{};
 s.generation=r.generation;s.epoch=r.sourceEpoch;s.serial=r.serial;
 s.presented=r.presentConfirmed;s.cameraCandidate=r.cameraCandidate;
 s.worldToView=r.worldToView;s.worldToScreen=r.worldToScreen;
 s.width=r.width;s.height=r.height;s.uid=r.stageUid;
 s.thread=r.cameraThread;s.time=r.cameraTime;
 return s;
}
struct Lens {double nearZ=0,farZ=0,fov=0,sign=0;};
// Row-major rigid world-to-view, symmetric perspective, D3D depth [0,1].
// Reject reverse/infinite depth, shear, oblique or off-centre projections.
// The candidate does not prove that game shaders used these matrices.
inline Result extract(const Sample& s,Lens& lens)noexcept{
 const auto& v=s.worldToView;
 for(auto x:v)if(!std::isfinite(x))return Result::View;
 for(int i=0;i<4;++i)if(std::abs(v[12+i]-(i==3?1.:0.))>1e-5)return Result::View;
 for(int i=0;i<3;++i)for(int j=i;j<3;++j){
  double dot=0;
  for(int k=0;k<3;++k)dot+=double(v[4*i+k])*v[4*j+k];
  if(std::abs(dot-(i==j?1.:0.))>=.001)return Result::View;
 }
 float p[16]{};
 if(!ldgf_depth::transform(v.data(),s.worldToScreen.data(),p))return Result::Projection;
 const double w=std::abs(double(p[14]));
 if(w<1e-6||p[0]<=0||p[5]<=0)return Result::Projection;
 for(int i=0;i<16;++i){
  if(i==0||i==5||i==10||i==11||i==14)continue;
  if(std::abs(p[i])>w*((i%4==3)?.005:.0001))return Result::Projection;
 }
 if(!s.width||!s.height||std::abs(double(p[5])*s.height/(double(p[0])*s.width)-1.)>.003)
  return Result::Extent;
 const double a=double(p[10])/p[14],b=double(p[11])/w;
 if(!(a>1.0000005&&b<0))return Result::Projection;
 lens={-b/a,-b/(a-1.),2.*std::atan(w/p[5]),p[14]>0?1.:-1.};
 if(!(lens.nearZ>0&&lens.farZ>lens.nearZ&&lens.fov>0&&lens.fov<3.14))
  return Result::Projection;
 return Result::Candidate;
}
// Only update the geometry and observed interval on success. Never fill
// units, motion source, motion scale, HUD, lease or authorization flags.
inline Result derive(const Sample& prev,const Sample& cur,bool early,
                     ldgf_asteria_v2::Submission& out)noexcept{
 if(!prev.cameraCandidate||!cur.cameraCandidate||!prev.thread||!prev.uid||
    !prev.epoch||!prev.generation||!prev.serial)return Result::Missing;
 if(prev.generation!=cur.generation||prev.epoch!=cur.epoch||
    prev.thread!=cur.thread||cur.uid<=prev.uid||!cur.serial||
    cur.serial!=prev.serial+1||!prev.presented||cur.presented==early)return Result::WrongPair;
 if(prev.width!=cur.width||prev.height!=cur.height||
    ((out.ticket.width||out.ticket.height||out.ticket.registration)&&
     (cur.width!=out.ticket.width||cur.height!=out.ticket.height)))return Result::Extent;
 if(prev.time==Clock::time_point{}||cur.time<=prev.time)return Result::Timing;
 const double ms=std::chrono::duration<double,std::milli>(cur.time-prev.time).count();
 if(!(ms>=4.&&ms<=250.))return Result::Timing;
 Lens a{},b{};
 auto rc=extract(prev,a);if(rc!=Result::Candidate)return rc;
 rc=extract(cur,b);if(rc!=Result::Candidate)return rc;
 float push[16]{};
 if(a.sign!=b.sign||std::abs(a.nearZ/b.nearZ-1)>.01||
    std::abs(a.farZ/b.farZ-1)>.01||
    !ldgf_f7_camera_push::prepare(prev,cur,push,early))return Result::Changed;
 const auto& v=cur.worldToView;
 for(int i=0;i<3;++i){
  out.right[i]=v[i];out.up[i]=v[4+i];out.forward[i]=float(b.sign*v[8+i]);
  out.position[i]=float(-(double(v[i])*v[3]+double(v[4+i])*v[7]+double(v[8+i])*v[11]));
 }
 out.nearPlane=float(b.nearZ);out.farPlane=float(b.farZ);
 out.verticalFov=float(b.fov);out.frameTimeMs=float(ms);
 return Result::Candidate;
}
}
