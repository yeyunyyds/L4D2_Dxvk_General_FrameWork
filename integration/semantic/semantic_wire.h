#pragma once
// Explicit little-endian transport envelope, independent of compiler packing.
// Carries camera and semantic boundary notifications, never GPU handles/pointers.
// The receiver resolves snapshots using its own ordered dispatcher state.
#include "frame_coordinator.h"
#include <array>
#include <cstddef>
#include <cstring>
#include <limits>
namespace ldgf::semantic::wire {
static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559,"IEEE binary32 required");
constexpr uint32_t magic=0x31464753u; // SGF1
constexpr uint32_t version=1;
constexpr size_t headerBytes=48, cameraBytes=84, maxBytes=headerBytes+cameraBytes;
enum class Kind : uint32_t { Main=1, WorldDepth=2, SceneBeforeHud=3, Invalidate=4 };
struct Marker {
  Kind kind=Kind::Invalidate;
  Key key{};
  uint64_t sequence=0;
  Camera camera{};
};
struct Packet { std::array<uint8_t,maxBytes> bytes{}; size_t size=0; };
inline void put32(uint8_t* p,uint32_t n) noexcept { for(unsigned i=0;i<4;++i) p[i]=uint8_t(n>>(8*i)); }
inline void put64(uint8_t* p,uint64_t n) noexcept { for(unsigned i=0;i<8;++i) p[i]=uint8_t(n>>(8*i)); }
inline uint32_t get32(const uint8_t* p) noexcept { uint32_t n=0; for(unsigned i=0;i<4;++i)n|=uint32_t(p[i])<<(8*i); return n; }
inline uint64_t get64(const uint8_t* p) noexcept { uint64_t n=0; for(unsigned i=0;i<8;++i)n|=uint64_t(p[i])<<(8*i); return n; }
inline void putFloat(uint8_t* p,float f) noexcept { uint32_t u=0; std::memcpy(&u,&f,4); put32(p,u); }
inline float getFloat(const uint8_t* p) noexcept { auto u=get32(p); float f=0; std::memcpy(&f,&u,4); return f; }
inline size_t sizeFor(Kind k) noexcept {
  switch(k) {
    case Kind::Main: return maxBytes;
    case Kind::WorldDepth: case Kind::SceneBeforeHud: case Kind::Invalidate: return headerBytes;
    default: return 0;
  }
}
inline bool encode(const Marker& m,Packet& out) noexcept {
  out={};
  const size_t n=sizeFor(m.kind);
  if(!n || !m.key.valid() || !m.sequence || (m.kind==Kind::Main && !m.camera.valid())) return false;
  auto* p=out.bytes.data();
  put32(p,magic); put32(p+4,version); put32(p+8,static_cast<uint32_t>(m.kind)); put32(p+12,static_cast<uint32_t>(n));
  put64(p+16,m.key.device); put64(p+24,m.key.generation); put64(p+32,m.key.frame); put64(p+40,m.sequence);
  if(m.kind==Kind::Main) {
    for(size_t i=0;i<16;++i) putFloat(p+48+4*i,m.camera.viewProjection[i]);
    putFloat(p+112,m.camera.nearPlane); putFloat(p+116,m.camera.farPlane); putFloat(p+120,m.camera.verticalFov);
    put32(p+124,m.camera.extent.width); put32(p+128,m.camera.extent.height);
  }
  out.size=n; return true;
}
inline bool decode(const uint8_t* p,size_t n,Marker& out) noexcept {
  out={};
  if(!p || n<headerBytes || n>maxBytes || get32(p)!=magic || get32(p+4)!=version || get32(p+12)!=n) return false;
  Marker m{}; m.kind=static_cast<Kind>(get32(p+8));
  if(sizeFor(m.kind)!=n) return false;
  m.key={get64(p+16),get64(p+24),get64(p+32)}; m.sequence=get64(p+40);
  if(!m.key.valid() || !m.sequence) return false;
  if(m.kind==Kind::Main) {
    for(size_t i=0;i<16;++i) m.camera.viewProjection[i]=getFloat(p+48+4*i);
    m.camera.nearPlane=getFloat(p+112); m.camera.farPlane=getFloat(p+116); m.camera.verticalFov=getFloat(p+120);
    m.camera.extent={get32(p+124),get32(p+128)};
    if(!m.camera.valid()) return false;
  }
  out=m; return true;
}
} // namespace ldgf::semantic::wire
