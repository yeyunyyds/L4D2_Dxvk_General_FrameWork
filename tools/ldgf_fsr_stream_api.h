// SPDX-License-Identifier: MIT
#pragma once
#include <cstddef>
#include <cstdint>
#include <vulkan/vulkan.h>

// Private, official FidelityFX OF+FI multi-frame stream API.
// This is deliberately NOT a swapchain presenter and is not the
// experimental two-dispatch F7 scene ABI. Each call emits into a
// CALLER-owned, distinct 2D RGBA8 VkImage in GENERAL layout, with usage
// STORAGE|SAMPLED|TRANSFER_SRC. Caller MUST provide graphics/compute
// queue synchronization and keep all image owners alive through their
// last GPU reader/presenter lease. This API records commands only.
// GPU completion, native acquire tickets and generated Presents remain
// the caller's responsibility. DO NOT use camera-only motion or clamped
// scene color as evidence of correct world/HUD composition.
namespace ldgf_fsr_stream {
inline constexpr std::uint32_t Version=1;
inline constexpr std::uint32_t PrivateOffscreen=1u<<0;
inline constexpr std::uint32_t NoGeneratedPresent=1u<<1;
inline constexpr std::uint32_t Required=PrivateOffscreen|NoGeneratedPresent;
struct Frame {
 std::uint32_t size=sizeof(Frame),version=Version;
 std::uint32_t width=0,height=0;
 std::uint32_t flags=0,reserved=0;
 std::uint64_t generation=0,frame=0; // continuous input sequence
 VkImage color=VK_NULL_HANDLE; // RGBA8 SHADER_READ_ONLY_OPTIMAL; TRANSFER_SRC usage required
 VkImage depth=VK_NULL_HANDLE; // R32F GENERAL
 VkImage motion=VK_NULL_HANDLE; // RG32F GENERAL
 VkImage output=VK_NULL_HANDLE; // caller-owned RGBA8 GENERAL (distinct)
 float viewProjection[16]{};
 float frameTimeMs=0.f;        // actual source interval, NOT fabricated
 std::uint32_t resetHistory=0; // true only after a source serial discontinuity
 std::uint32_t reservedEnd=0;
};
struct Api {
 std::uint32_t version=Version,size=sizeof(Api);
 // Return positive cumulative dispatched frame count on acceptance.
 // Each successful call RECORDS but DOES NOT submit or fence VkCommandBuffer.
 // Once GPU work is submitted, the caller must ensure completion before
 // recording a new frame into the same SDK context (shared FFX scratch).
 // On ANY internal SDK failure the context is poisoned; discard the
 // command buffer without submitting it, then quarantine uncertain owners.
 int (*record)(void* context,VkCommandBuffer,const Frame*,
               char* error,std::size_t errorSize)=nullptr;
};
using GetApi=const Api* (*)(std::uint32_t);
} // namespace ldgf_fsr_stream
