// SPDX-License-Identifier: MIT
#pragma once
#include <cstddef>
#include <cstdint>
#include <vulkan/vulkan.h>

// Isolated native FFX frame interpolation test ABI. This is NOT the
// production frame-generation / Present API and does not certify game
// color tone mapping, world/HUD phase, or full geometry-motion quality.
// Every image belongs to a private, GPU-fenced producer/consumer owner.
namespace ldgf_fsr_scene {
inline constexpr uint32_t Version = 1;
inline constexpr uint32_t PrivateSceneCandidate = 1u << 0;
inline constexpr uint32_t NoPresentation = 1u << 1;
inline constexpr uint32_t Required = PrivateSceneCandidate | NoPresentation;
struct Frame {
 uint32_t size = sizeof(Frame), version = Version;
 uint32_t width = 0, height = 0;
 uint32_t flags = 0, reserved = 0;
 uint64_t frame = 0; // Exact consecutive native input serial.
 VkImage color = VK_NULL_HANDLE; // RGBA8, shader-read-only; imperfect HDR clamp
 VkImage depth = VK_NULL_HANDLE; // R32F, GENERAL
 VkImage motion = VK_NULL_HANDLE; // RG32F, GENERAL, camera-only candidate
 float viewProjection[16]{};
 float frameTimeMs = 16.6667f;
};
struct Api {
 uint32_t version = Version;
 uint32_t size = sizeof(Api);
 // Uses the same context allocated by LdbFsrApi::create. The *caller*
 // records, submits, fences, retires, and pins all source owners.
 // Negative error = command buffer MUST NOT be submitted. A partially
 // recorded failure poisons the context; do not reuse it.
 int (*dispatch)(void*,VkCommandBuffer,const Frame*,char*,size_t) = nullptr;
 // Private, library-owned FFX output image; never a game swapchain image.
 // Handle is valid until LdbFsrApi::destroy and only after the GPU fence.
 VkImage (*outputImage)(void*) = nullptr;
};
using GetApi = const Api* (*)(uint32_t);
} // namespace ldgf_fsr_scene
