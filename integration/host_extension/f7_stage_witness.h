// SPDX-License-Identifier: MIT
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

// Optional game-process post-scene receipt via the existing LDB typed channel.
// This is a producer *claim*, not authenticated renderer code or a GPU lease.
// Only by-value metadata crosses IPC. No D3D9/COM/Vulkan pointer is sent.
namespace ldgf_bridge {
constexpr uint32_t F7StageType=8,F7StageVersion=1,F7AfterScene=1;
// Historical 16K diagnostic checkpoint, NOT a producer lifetime cap or GPU queue.
constexpr uint32_t F7ContinuousCap=16384;
#pragma pack(push,4)
struct F7StageWitness {
 uint32_t version=F7StageVersion,stage=F7AfterScene,epoch=0;
 uint32_t width=0,height=0,thread=0;
 uint64_t serial=0;
 uint32_t flags=1; // producer says it checked a full RT0/DS pair
};
#pragma pack(pop)
static_assert(sizeof(F7StageWitness)==36,"F7 stage wire layout");
inline bool f7Stage(const void* data,size_t bytes,F7StageWitness& out)noexcept{
 out={};
 if(!data||bytes!=sizeof(F7StageWitness))return false;
 std::memcpy(&out,data,bytes);
 return out.version==F7StageVersion&&out.stage==F7AfterScene&&
  out.epoch&&out.thread&&out.serial&&out.flags==1&&
  out.width>=64&&out.height>=64&&out.width<=4096&&out.height<=4096;
}
} // namespace ldgf_bridge
