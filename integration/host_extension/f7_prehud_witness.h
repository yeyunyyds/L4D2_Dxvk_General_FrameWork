// SPDX-License-Identifier: MIT
#pragma once
// By-value FIRST alpha-blended fullscreen backbuffer draw candidate.
// Sent from the x86 render-command producer before invoking its Draw*.
// This is a candidate boundary, NOT proof that the draw is HUD or that
// the remote Host had copied the pixels before that Draw* reached DXVK.
#include <cstdint>
#include <cstddef>
#include <cstring>
namespace ldgf_bridge {
inline constexpr std::uint32_t F7PreHudType=10,F7PreHudVersion=1;
inline constexpr std::uint32_t F7PreHudCandidateFlags=1u;
// D3D9 enum values; x86 plugin statically checks against its SDK.
inline constexpr std::uint32_t F7BGRA8=21u,F7BGRX8=22u,
 F7ABGR8=32u,F7RGB10A2=35u;
inline constexpr bool f7DisplayColor(std::uint32_t format)noexcept{
 return format==F7BGRA8||format==F7BGRX8||
        format==F7ABGR8||format==F7RGB10A2;
}
#pragma pack(push,4)
struct F7PreHudWitness{
 std::uint32_t version=F7PreHudVersion,epoch=0;
 std::uint32_t width=0,height=0,thread=0,format=0,drawKind=0;
 std::uint64_t serial=0;
 std::uint32_t flags=F7PreHudCandidateFlags;
};
#pragma pack(pop)
static_assert(sizeof(F7PreHudWitness)==40,"F7 pre-HUD candidate ABI");
inline bool f7PreHud(const void* bytes,std::size_t size,
                     F7PreHudWitness& out)noexcept{
 out={};
 if(!bytes||size!=sizeof(F7PreHudWitness))return false;
 std::memcpy(&out,bytes,size);
 return out.version==F7PreHudVersion&&out.epoch&&out.serial&&
   out.thread&&out.width>=64&&out.height>=64&&
   out.width<=4096&&out.height<=4096&&
   f7DisplayColor(out.format)&&out.drawKind>=1&&out.drawKind<=4&&
   out.flags==F7PreHudCandidateFlags;
}
} // namespace ldgf_bridge
