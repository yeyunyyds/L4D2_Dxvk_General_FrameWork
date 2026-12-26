# SPDX-License-Identifier: MIT
"""Apply after the pinned Asteria overlays, to the isolated C27 build only."""
from pathlib import Path
import sys

source = Path(sys.argv[1]) / 'Runtime/FrameGeneration/Layer/AsteriaFrameGenerationLayer.cpp'
code = source.read_text(encoding='utf-8')
marker = '    bool fgRequested = IsFrameGenerationDeviceRequested();'
if code.count(marker) != 1 or 'resolvedFgQueues.candidates.size() >= 4' not in code:
    raise SystemExit('C27 expected exact device path and four-queue contract')
guard = """
    // Check a necessary condition before modifying any application features.
    // Distinct graphics/present/compute/acquire suitability is still checked later.
    if (fgRequested)
    {
        uint64_t possible = 0;
        const auto families = Next<PFN_vkGetPhysicalDeviceQueueFamilyProperties>(
            parent, "vkGetPhysicalDeviceQueueFamilyProperties");
        if (families)
        {
            uint32_t count = 0;
            families(physical, &count, nullptr);
            try
            {
                std::vector<VkQueueFamilyProperties> props(count);
                if (count) families(physical, &count, props.data());
                for (uint32_t i = 0; i < count; ++i)
                    if (props[i].queueFlags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT | VK_QUEUE_TRANSFER_BIT))
                        possible += props[i].queueCount;
            }
            catch (const std::bad_alloc &) { possible = 0; }
        }
        metadata["c27_candidate_queues"] = possible;
        if (possible < 4)
        {
            fgRequested = false;
            metadata["frame_generation_device_status"] = "insufficient_candidate_queues";
        }
    }
"""
# A swapchain handle may be recycled. Count at each successful insertion,
# while the Layer already holds StateMutex, instead of counting map keys.
insert = 'State["swapchains"][Name(Id(*swapchain))] = std::move(metadata);'
if code.count(insert) != 2:
    raise SystemExit('C27 swapchain receipt sites changed')
code = code.replace(insert, '''Count(metadata.at("frame_input_provider_available").get<bool>()
                        ? "c27_swap_with_provider" : "c27_swap_without_provider");
            ''' + insert)
source.write_text(code.replace(marker, marker + guard), encoding='utf-8')
