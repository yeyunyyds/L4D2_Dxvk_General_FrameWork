// SPDX-License-Identifier: MIT
#pragma once
// Source-aligned stable entity identity. No engine ABI or memory accesses.
// Input must be read by a separately verified, synchronous *client model
// renderer* producer. Never synthesize a handle from a Studio pointer hash.
#include "geometry_cache.h"
#include <cstdint>

namespace ldgf::semantic::native_model {
// Pinned mirror: public/const.h MAX_EDICT_BITS=11, entry bits=12,
// CBaseHandle::ToInt() encodes (serial << 12)|entry.
// Actual installed client binary ABI remains unverified.
constexpr uint32_t entryBits=12u, entryMask=(1u<<entryBits)-1u;
constexpr uint32_t invalidHandle=0xffffffffu;
constexpr uint32_t normalRenderMode=0u;
constexpr uint32_t opaqueOnlyFlags=0x01u;
constexpr uint64_t mainWorldViewClass=1u;
struct Handle {
 uint32_t raw=invalidHandle,entry=0,serial=0;
 explicit operator bool() const noexcept {
  return raw!=invalidHandle&&entry!=0&&entry<=entryMask&&
         ((serial<<entryBits)|entry)==raw;
 }
};
inline Handle decode(uint32_t raw) noexcept {
 return {raw,raw&entryMask,raw>>entryBits};
}
// This input is intentionally supplied at the higher-level
// CModelRenderSystem::DrawModels/SortModels path. The lower-level Studio
// array is grouped/queued and has NO authoritative entity handle field.
struct Observation {
 uint32_t refEHandle=invalidHandle;
 uint32_t renderMode=0xffffffffu, studioFlags=0;
 uint32_t lod=0,body=0,skin=0;
 geometry::Revision revision{};
 bool clientAbiVerified=false;     // installed client DLL, not source mirror
 bool clientEntityChainVerified=false; // GetIClientUnknown()->GetBaseEntity()
 bool liveAssetRevisionVerified=false; // MDL/VVD/VTX bytes, not model name alone
 bool paletteCapturedAtDraw=false; // full same-instance palette
 bool synchronousWorldView=false;  // native frame, not RenderView counter
};
enum class Status : uint8_t {
 Accepted, InvalidHandle, WrongRenderPass, UnknownSource, UnknownRevision
};
inline uint64_t fingerprint(const geometry::Revision& revision) noexcept {
 // Non-cryptographic stable table key, never an asset authenticity claim.
 uint64_t v=14695981039346656037ull;
 for(unsigned i=0;i<4;++i){v^=(revision.checksum>>(i*8))&255u;v*=1099511628211ull;}
 for(auto b:revision.hashes){v^=b;v*=1099511628211ull;}
 return v?v:1u;
}
inline Status identity(const Observation& o,pose::Identity& id) noexcept {
 id={}; // rejected observation never preserves a previous identity
 const Handle h=decode(o.refEHandle);
 if(!h)return Status::InvalidHandle;
 if(o.renderMode!=normalRenderMode||o.studioFlags!=opaqueOnlyFlags||
    o.lod!=0)return Status::WrongRenderPass;
 if(!o.clientAbiVerified||!o.clientEntityChainVerified||
    !o.paletteCapturedAtDraw||!o.synchronousWorldView)
   return Status::UnknownSource;
 if(!o.liveAssetRevisionVerified||!o.revision.valid())
   return Status::UnknownRevision;
 const auto f=fingerprint(o.revision);
 // Offset entry and serial to retain valid zero serial without confusing
 // it with an absent identity. A recycled slot with a changed serial
 // cannot match. These values do not outlive the observer's map/generation.
 id.instance=uint64_t(h.entry)+1u;
 id.incarnation=uint64_t(h.serial)+1u;
 id.model=f;
 id.revision=f;
 id.topology=f;
 id.view=mainWorldViewClass; // stable render class, NOT a view serial
 id.lod=o.lod;id.body=o.body;id.skin=o.skin;
 return Status::Accepted;
}
} // namespace ldgf::semantic::native_model
