# SPDX-License-Identifier: MIT
# Exact-pinned, fail-closed source transformation of the already-applied
# MIT integration/fg/asteria-x64.patch. NO changes to the actual game or
# installed Vulkan Layer. This prepares a dormant opt-in FFX queue wait hook.
param([string]$SourceRoot="pinned-asteria")
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
$root=(Resolve-Path $SourceRoot).Path
function ReplaceOnce([string]$s,[string]$old,[string]$next,[string]$label){
 $index=$s.IndexOf($old,[StringComparison]::Ordinal)
 if($index -lt 0 -or $s.IndexOf($old,$index+$old.Length,[StringComparison]::Ordinal) -ge 0){
  throw "PINNED LAYER OVERLAY REFUSED: anchor not unique: $label"
 }
 return $s.Substring(0,$index)+$next+$s.Substring($index+$old.Length)
}
# Unlike substring replacement, this helper distinguishes the SDK's
# registered (8 spaces) and callback (12 spaces) VkQueueSubmit sites,
# and works with both LF and CRLF checkout line endings.
function ReplaceLineOnce([string]$s,[string]$old,[string]$next,[string]$label){
 $hits=[regex]::Matches($s,"(?m)^"+[regex]::Escape($old)+"(?=\r?$)")
 if($hits.Count -ne 1){throw "PINNED LAYER OVERLAY REFUSED: line anchor $label count=$($hits.Count)"}
 $match=$hits[0]
 return $s.Substring(0,$match.Index)+$next+$s.Substring($match.Index+$match.Length)
}
function Edit([string]$relative,[scriptblock]$body){
 $path=Join-Path $root $relative
 if(!(Test-Path $path)){throw "Pinned source missing $relative"}
 $original=[IO.File]::ReadAllText($path)
 $updated=& $body $original
 if($updated -ceq $original){throw "No pinned Asteria overlay change: $relative"}
 [IO.File]::WriteAllText($path,$updated,[Text.UTF8Encoding]::new($false))
 Write-Host "LDGF_READY_WAIT_PATCH_OK $relative"
}
$hdr="Runtime/FrameGeneration/Port/sources/FrameInterpolationSwapchain/FrameInterpolationSwapchainVK.h"
$src="Runtime/FrameGeneration/Port/sources/FrameInterpolationSwapchain/FrameInterpolationSwapchainVK.cpp"
Edit $hdr {
 param($s)
 $anchor="uint64_t VKAPI_CALL getLastPresentCountFFX(VkSwapchainKHR swapchain);"
 $replacement=$anchor+@'

// Readiness from a REAL producer VkQueueSubmit. Each binary semaphore may
// be waited exactly once and must remain alive until the SDK has executed
// both queue submissions. No Layer/game functionality is enabled by default.
VkBool32 VKAPI_CALL asteriaStageNativeProducerReadyWaitsFFX(
    VkSwapchainKHR swapchain, uint64_t exactFrameId,
    VkSemaphore graphicsReady, VkSemaphore interpolationReady,
    uint32_t expectedGraphicsFamily, uint32_t expectedInterpolationFamily,
    VkBool32 expectedAsyncActive);

// Returns TRUE ONLY if the real SDK Present/Compose queue's native
// timeline semaphore has reached the exact final source-read ordinal.
// This is a GPU observation, not getLastPresentCountFFX CPU Present count.
VkBool32 VKAPI_CALL asteriaNativePresenterGpuReadsCompleteFFX(
    VkSwapchainKHR swapchain, uint64_t sourcePresentOrdinal);
'@
 $s=ReplaceOnce $s $anchor $replacement "sdk public C symbol"
 $anchor="    uint64_t getLastPresentCount();"
 $replacement=$anchor+@'

    // Called only by the exact Layer ticket owner under the same present
    // synchronization discipline as QueuePresent. Does not submit GPU work.
    bool armNativeProducerReadyWaits(uint64_t frameId,
                                     VkSemaphore graphicsReady,
                                     VkSemaphore interpolationReady,
                                     uint32_t expectedGraphicsFamily,
                                     uint32_t expectedInterpolationFamily,
                                     VkBool32 expectedAsyncActive);

    // Nonblocking query against the actual SDK Presenter timeline. This
    // must stay FALSE for a missing device, semaphore or unqueued ordinal.
    bool nativePresenterGpuReadsComplete(uint64_t presentOrdinal);
'@
 $s=ReplaceOnce $s $anchor $replacement "sdk frame-scoped arm"
 $anchor="    UINT64        currentFrameID = 0;"
 $replacement=$anchor+@'

    struct NativeProducerReadyWaits {
        uint64_t frameID = 0;
        VkSemaphore graphics = VK_NULL_HANDLE;
        VkSemaphore interpolation = VK_NULL_HANDLE;
        bool armed = false;
        // Once any GPU wait is ambiguously submitted or a frame drifts,
        // quarantine this exact source. Never consume its binary signals
        // on another Acquire. Reset requires destroying the swapchain.
        bool poisoned = false;
    } nativeProducerReady;
'@
 $s=ReplaceOnce $s $anchor $replacement "sdk private exact frame pending"
 return $s
}
Edit $src {
 param($s)
 $anchor="void FrameInterpolationSwapChainVK::dispatchInterpolationCommands("
 $prepend=@'
bool FrameInterpolationSwapChainVK::nativePresenterGpuReadsComplete(
    uint64_t presentOrdinal)
{
    if (!presentOrdinal) return false;
    EnterCriticalSection(&criticalSection);
    const VkDevice device = presentInfo.device;
    const VkSemaphore done = presentInfo.presentSemaphore;
    uint64_t gpuCompleted = 0;
    const bool ready = device && done &&
        vkGetSemaphoreCounterValue(device, done, &gpuCompleted) == VK_SUCCESS &&
        gpuCompleted >= presentOrdinal;
    LeaveCriticalSection(&criticalSection);
    return ready;
}

bool FrameInterpolationSwapChainVK::armNativeProducerReadyWaits(
    uint64_t frameId, VkSemaphore graphicsReady, VkSemaphore interpolationReady,
    uint32_t expectedGraphicsFamily, uint32_t expectedInterpolationFamily,
    VkBool32 expectedAsyncActive)
{
    if (!frameId || !graphicsReady || !interpolationReady ||
        graphicsReady == interpolationReady ||
        expectedGraphicsFamily == UINT32_MAX ||
        expectedInterpolationFamily == UINT32_MAX ||
        (expectedAsyncActive != VK_TRUE && expectedAsyncActive != VK_FALSE))
        return false;
    EnterCriticalSection(&criticalSection);
    const bool accepted =
        presentInfo.device != VK_NULL_HANDLE &&
        presentInfo.gameQueue.queue != VK_NULL_HANDLE &&
        presentInfo.interpolationQueue.queue != VK_NULL_HANDLE &&
        // The PATCHED SDK allows actual async interpolation alongside
        // GameQueue UI composition. Verify actual Vulkan queue FAMILY
        // and identity, not only availability of an async queue.
        presentInfo.gameQueue.familyIndex == expectedGraphicsFamily &&
        presentInfo.interpolationQueue.familyIndex ==
            expectedInterpolationFamily &&
        ((expectedAsyncActive == VK_TRUE &&
          presentInfo.asyncComputeQueue.queue != VK_NULL_HANDLE &&
          presentInfo.interpolationQueue.queue ==
            presentInfo.asyncComputeQueue.queue) ||
         (expectedAsyncActive == VK_FALSE &&
          presentInfo.interpolationQueue.queue ==
            presentInfo.gameQueue.queue)) &&
        !nativeProducerReady.armed && !nativeProducerReady.poisoned &&
        // The registered VkCommandBuffer branch skips Layer's dynamic
        // FrameGenerationCallback, hence it cannot consume this frame's
        // native V2 depth/motion/HUD. Refuse BEFORE consuming any ready
        // binary semaphore, even if other API-level checks pass.
        replacementSwapBufferIndex <
            _countof(registeredInterpolationCommandLists) &&
        registeredInterpolationCommandLists[replacementSwapBufferIndex] == nullptr;
    if (accepted)
    {
        nativeProducerReady.frameID = frameId;
        nativeProducerReady.graphics = graphicsReady;
        nativeProducerReady.interpolation = interpolationReady;
        nativeProducerReady.armed = true;
    }
    LeaveCriticalSection(&criticalSection);
    return accepted;
}

'@
 $s=ReplaceOnce $s $anchor ($prepend+$anchor) "actual frame-ready staging method"
 $anchor="    addPresentInfoSemaphores(pPresentInfo, ToWaitGameQueue);"
 $replacement=@'
    if (nativeProducerReady.armed)
    {
        // Wrong source window: FAIL CLOSED. Do not consume an Acquire's
        // semaphores on another frame or fabricate a source completion.
        if (nativeProducerReady.frameID != currentFrameID)
        {
            // The graphics wait might already have been placed on a
            // different async path; its owner cannot safely be reused.
            nativeProducerReady.poisoned = true;
            return VK_ERROR_INITIALIZATION_FAILED;
        }
        // This wait occurs in the SDK's own first game-queue submission,
        // before HUD composition or scene usage. No external vkQueueSubmit.
        ToWaitGameQueue.add(nativeProducerReady.graphics);
    }

'@+$anchor
 $s=ReplaceOnce $s $anchor $replacement "native SDK game queue semaphore wait"
 $anchor="    ToWaitInterpolationQueue.add(presentInfo.gameSemaphore, gameSemaphoreValue);"
 $replacement=$anchor+@'
    if (nativeProducerReady.armed)
    {
        // Separate binary producer signal for the true FFX interpolation
        // queue. Inserting at the existing SDK wait list means this GPU
        // dependency precedes the callback's actual recorded FFX work.
        ToWaitInterpolationQueue.add(nativeProducerReady.interpolation);
        // DO NOT reset here: the FFX interpolation callback and queue
        // submit have not yet run. Reset only after real SDK output exists.

    }
'@
 $s=ReplaceOnce $s $anchor $replacement "native SDK interpolation semaphore wait"
 $anchor="        currentBackBufferIndex, &interpolatedFrame, &realFrame, ToWaitInterpolationQueue);"
 $replacement=$anchor+@'

    if (nativeProducerReady.armed)
    {
        // Only a successfully recorded/submitted FFX generated resource
        // allows the next exact Acquire to arm a new producer. On a
        // dropped/failed FFX callback the first graphics wait may already
        // have consumed one binary semaphore: permanently quarantine.
        if (!interpolatedFrame.resource)
        {
            nativeProducerReady.poisoned = true;
            return VK_ERROR_INITIALIZATION_FAILED;
        }
        nativeProducerReady = {};
    }
'@
 $s=ReplaceOnce $s $anchor $replacement "retain ready signals through actual native FFX dispatch"
 # A real VkQueueSubmit failure is NOT a frame, even if a command
 # buffer already recorded a valid-looking resource handle. Release
 # asserts are no substitute for checking the actual VkResult.
 # Registered command lists and the internal FFX callback both use
 # their own queue submits. Refuse to publish output on EITHER failure.
 # Native V2 source must execute the actual Layer FFX callback, not
 # a pre-recorded interpolation command list from another source frame.
 # A command list can be registered AFTER ArmReadyWaits returned, so
 # guard at BOTH exact SDK boundaries. The outer presentInterpolated
 # refuses missing output and permanently poisons this binary pair.
 $anchor="    auto pRegisteredCommandList = registeredInterpolationCommandLists[currentBackBufferIndex];"
 $replacement=$anchor+@'
    if (nativeProducerReady.armed && pRegisteredCommandList != nullptr)
    {
        // No LayerFrameGenerationCallback would run in the registered
        // branch, so native V2 depth/motion/camera would be bypassed.
        // These one-shot semaphores must never be recycled or claimed
        // as a valid generated frame.
        nativeProducerReady.poisoned = true;
        return;
    }
'@
 $s=ReplaceOnce $s $anchor $replacement "native V2 disallow stale registered FFX command lists"
 $anchor='            FFX_ASSERT_MESSAGE_FORMAT(res == VK_SUCCESS, "barriers prior to dispatchInterpolationCommands failed with error %d", res);'
 $replacement=$anchor+"`n"+@'
            if (res != VK_SUCCESS)
                return; // Prebarrier queue failed: do not run interpolation.
'@
 $s=ReplaceOnce $s $anchor $replacement "registered FFX interpolation prebarrier submit failure"
 $anchor='        FFX_ASSERT_MESSAGE_FORMAT(res == VK_SUCCESS, "dispatchInterpolationCommands failed with error %d", res);'
 $replacement=$anchor+"`n"+@'
        if (res != VK_SUCCESS)
            return; // Registered FFX queued work FAILED; never claim output.
'@
 $s=ReplaceLineOnce $s $anchor $replacement "registered FFX interpolation submit failure"
 $anchor='            FFX_ASSERT_MESSAGE_FORMAT(res == VK_SUCCESS, "dispatchInterpolationCommands failed with error %d", res);'
 $replacement=$anchor+"`n"+@'
            if (res != VK_SUCCESS)
                return; // No generated output / no safe binary-semaphore reuse.
'@
 $s=ReplaceLineOnce $s $anchor $replacement "unregistered FFX interpolation submit failure"
 # An early game-queue ownership/signal submission may fail after the
 # source clone signaled binary-ready. Never continue into FFX and
 # never allow this exact source-ready pair to be armed on a later frame.
 $anchor='        FFX_ASSERT_MESSAGE_FORMAT(res == VK_SUCCESS, "[presentInterpolated] queue family ownership transfer failed with error %d", res);'
 $replacement=$anchor+"`n"+@'
        if (res != VK_SUCCESS)
        {
            if (nativeProducerReady.armed) nativeProducerReady.poisoned = true;
            return res;
        }
'@
 $s=ReplaceOnce $s $anchor $replacement "native graphics ownership-transfer submit failure"
 $anchor='        FFX_ASSERT_MESSAGE_FORMAT(res == VK_SUCCESS, "[presentInterpolated] game queue signal failed with error %d", res);'
 $replacement=$anchor+"`n"+@'
        if (res != VK_SUCCESS)
        {
            if (nativeProducerReady.armed) nativeProducerReady.poisoned = true;
            return res;
        }
'@
 $s=ReplaceOnce $s $anchor $replacement "native graphics game semaphore submit failure"
 # The main pinned patch already extends the exported FFX helper region.
 $anchor="VkBool32 VKAPI_CALL waitForInterpolationCompletionFFX("
 $prepend=@'
VkBool32 VKAPI_CALL asteriaNativePresenterGpuReadsCompleteFFX(
    VkSwapchainKHR swapchain, uint64_t ordinal)
{
    auto *wrapper = static_cast<FrameInterpolationSwapChainVK *>(
        asteria_vk::ProxyObject(VK_NULL_HANDLE, swapchain));
    return wrapper && wrapper->nativePresenterGpuReadsComplete(ordinal)
        ? VK_TRUE : VK_FALSE;
}

VkBool32 VKAPI_CALL asteriaStageNativeProducerReadyWaitsFFX(
    VkSwapchainKHR swapchain, uint64_t frameId,
    VkSemaphore graphicsReady, VkSemaphore interpolationReady,
    uint32_t expectedGraphicsFamily, uint32_t expectedInterpolationFamily,
    VkBool32 expectedAsyncActive)
{
    auto *wrapper = static_cast<FrameInterpolationSwapChainVK *>(
        asteria_vk::ProxyObject(VK_NULL_HANDLE, swapchain));
    return wrapper && wrapper->armNativeProducerReadyWaits(
        frameId, graphicsReady, interpolationReady,
        expectedGraphicsFamily, expectedInterpolationFamily,
        expectedAsyncActive) ? VK_TRUE : VK_FALSE;
}

'@
 $s=ReplaceOnce $s $anchor ($prepend+$anchor) "native SDK proxy C wrapper"
 return $s
}
Write-Host "LDGF_C03_NATIVE_FFX_READY_WAITS_OVERLAY_PASS stage_and_sdk_queue_sites=2 native_submit=0 generated_present=0"
