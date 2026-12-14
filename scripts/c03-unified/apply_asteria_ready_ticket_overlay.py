#!/usr/bin/env python3
"""Exact-pinned default-OFF native Layer V2 Acquire -> FFX ready waits.
Apply only AFTER integration/fg/asteria-x64.patch and the SDK ready-wait
overlay. This is source code transformation for a linked research DLL, not
a game modification or a claim of actual FFX generated Present.
"""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "pinned-asteria")
if not root.is_dir():
    raise SystemExit("PINNED ASTERIA SOURCE MISSING")

def replace(relative, old, new, label):
    p = root / relative
    s = p.read_text(encoding="utf-8")
    if s.count(old) != 1:
        raise RuntimeError(f"READY WAIT LAYER ANCHOR REFUSED {relative}:{label} count={s.count(old)}")
    p.write_text(s.replace(old, new), encoding="utf-8", newline="")
    print("LDGF_READY_LAYER_PATCH_OK", relative, label)

api = "Runtime/FrameGeneration/Layer/AsteriaFrameInputApi.h"
replace(api, "#define ASTERIA_FG_CONSUMER_EXACT_API_V2 2u",
"""#define ASTERIA_FG_CONSUMER_EXACT_API_V2 2u
#define ASTERIA_FG_NATIVE_READY_WAITS_API_V1 1u""", "version")
replace(api, "} AsteriaFrameInputConsumerExactV2;",
"""} AsteriaFrameInputConsumerExactV2;
// Binary producer signals are separate for the graphics and
// interpolation consumer queues, scoped to an exact native Acquire.
typedef struct AsteriaFrameInputReadyWaitsV1
{
    uint32_t struct_size;
    uint32_t api_version;
    AsteriaFrameInputTicketV1 ticket;
    uint64_t graphics_ready_semaphore;
    uint64_t interpolation_ready_semaphore;
    uint32_t flags;
    uint32_t reserved;
} AsteriaFrameInputReadyWaitsV1;""", "C ABI")
anchor = 'static_assert(sizeof(AsteriaFrameInputConsumerExactV2) == 96, "Asteria exact consumer ABI changed");'
replace(api, anchor,
anchor + '\nstatic_assert(sizeof(AsteriaFrameInputReadyWaitsV1) == 104, "Asteria ready-wait ABI changed");',
"ABI size")
anchor = "typedef int32_t (ASTERIA_FG_CALL *PFN_AsteriaQueryFrameInputConsumerExactV2)(AsteriaFrameInputConsumerExactV2 *);"
replace(api, anchor,
anchor + "\ntypedef int32_t (ASTERIA_FG_CALL *PFN_AsteriaArmFrameInputReadyV1)(const AsteriaFrameInputReadyWaitsV1 *);",
"ABI export")

inputs="Runtime/FrameGeneration/Layer/FrameGenerationInputs.h"
anchor="    std::shared_ptr<void> lifetime;"
replace(inputs,anchor,anchor+"""
    // Only V2 sources qualify; estimated and legacy V1 do not.
    bool nativeGpuV2 = false;
    bool readyWaitsArmed = false;
    uint64_t graphicsReadySemaphore = 0;
    uint64_t interpolationReadySemaphore = 0;""","pending source ownership")

bridge="Runtime/FrameGeneration/Layer/FrameInputBridge.h"
anchor="        frame->lifetime = lease; frame->device = input.ticket.device; frame->frameID = input.ticket.frame_id;"
replace(bridge,anchor,anchor+"\n        frame->nativeGpuV2 = true;",
        "mark real V2 source only")
anchor="    int32_t Submit(const AsteriaFrameInputSubmissionV2 &input)"
insert="""    // Only after an actual V2 source was accepted, before its Present.
    int32_t ArmNativeReady(const AsteriaFrameInputReadyWaitsV1 &ready)
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (closed || !registration->active.load() || submitting ||
            presentInProgress || ambiguousAcquire || acquisitions.size() != 1)
            return ASTERIA_FG_INPUT_UNAVAILABLE;
        if (!TicketMatches(ready.ticket, ticket))
            return ASTERIA_FG_INPUT_STALE_TICKET;
        if (!pending || !pending->nativeGpuV2 ||
            pending->frameID != ready.ticket.frame_id)
            return ASTERIA_FG_INPUT_UNAVAILABLE;
        if (pending->readyWaitsArmed)
            return ASTERIA_FG_INPUT_BUSY;
        auto armed = std::make_shared<FrameInputs>(*pending);
        armed->graphicsReadySemaphore = ready.graphics_ready_semaphore;
        armed->interpolationReadySemaphore = ready.interpolation_ready_semaphore;
        armed->readyWaitsArmed = true;
        pending = std::move(armed);
        return ASTERIA_FG_INPUT_OK;
    }

"""
replace(bridge,anchor,insert+anchor,"pending V2 ticket arm")
anchor="inline int32_t Submit(const AsteriaFrameInputSubmissionV2 &input)"
insert="""inline int32_t ArmNativeReady(const AsteriaFrameInputReadyWaitsV1 &ready)
{
    const auto provider = Find(ready.ticket.registration);
    if (!provider) return ASTERIA_FG_INPUT_UNAVAILABLE;
    std::shared_ptr<Session> unique;
    for (auto &candidate : Sessions(provider))
    {
        AsteriaFrameInputTicketV1 queried{};
        if (candidate->Query(ready.ticket.device, ready.ticket.swapchain, queried)
                != ASTERIA_FG_INPUT_OK)
            continue;
        if (!TicketMatches(ready.ticket, queried))
            return ASTERIA_FG_INPUT_STALE_TICKET;
        if (unique) return ASTERIA_FG_INPUT_UNAVAILABLE;
        unique = candidate;
    }
    return unique ? unique->ArmNativeReady(ready) : ASTERIA_FG_INPUT_UNAVAILABLE;
}

"""
replace(bridge,anchor,insert+anchor,"unique source Session lookup")

runtime="Runtime/FrameGeneration/Layer/FrameGenerationRuntime.h"
# The original native lease-retirement path only checked
# getLastPresentCountFFX(), a CPU count of issued vkQueuePresentKHR calls.
# It is NOT proof the SDK/UI GPU queue finished sampling private VkImages.
# Native-V2 sources additionally require a nonblocking query of the REAL
# SDK present timeline (which is signaled after GPU composition) AND the
# existing FFX interpolation completion before releasing any lease.
anchor="        if (interpolationCompleted && presentationCompleted)"
replace(runtime,anchor,
"""        const bool nativeFinalGpuReaderComplete =
            !oldest.input || !oldest.input->nativeGpuV2 ||
            (oldest.interpolationCompletionValue &&
             oldest.presentCompletionValue &&
             asteriaNativePresenterGpuReadsCompleteFFX(
                 state.proxySwapchain, oldest.presentCompletionValue) == VK_TRUE);
        if (interpolationCompleted && presentationCompleted &&
            nativeFinalGpuReaderComplete)""",
"native V2 GPU final-reader poll, not CPU Present count")
# Under source-ring pressure the existing forced drain calls actual
# ffxWaitForPresents(); still refuse reclamation unless the same exact
# native SDK timeline ordinal really signaled.
anchor="""             getLastPresentCountFFX(state.proxySwapchain) < oldest.presentCompletionValue)) break;
        ReadCompletedContentProbe(state, oldest.input->frameID);"""
replace(runtime,anchor,
"""             getLastPresentCountFFX(state.proxySwapchain) < oldest.presentCompletionValue)) break;
        if (oldest.input && oldest.input->nativeGpuV2 &&
            (!oldest.interpolationCompletionValue ||
             !oldest.presentCompletionValue ||
             asteriaNativePresenterGpuReadsCompleteFFX(
                 state.proxySwapchain, oldest.presentCompletionValue) != VK_TRUE))
            break;
        ReadCompletedContentProbe(state, oldest.input->frameID);""",
"native V2 exact final GPU readers after forced FFX presenter drain")
anchor="inline bool IsSeparateUiCompositionRequested()"
insert="""inline bool IsNativeReadyWaitsRequested()
{
    wchar_t value[16]{};
    const DWORD size = GetEnvironmentVariableW(
        L"ASTERIA_FG_NATIVE_READY_WAITS", value, 16);
    return size == 1 && value[0] == L'1';
}

"""
replace(runtime,anchor,insert+anchor,"default-OFF explicit opt-in")
anchor="    if (TimedSetFrameGenerationConfig(state, &config) == FFX_OK) return true;"
replacement="""    if (configuredInput && configuredInput->nativeGpuV2 &&
        (!IsNativeReadyWaitsRequested() || !configuredInput->readyWaitsArmed))
    {
        // Never submit native source reads without true producer signals.
        state.historyReset.store(true);
        config.frameGenerationEnabled = false;
        TimedSetFrameGenerationConfig(state, &config);
        std::atomic_store_explicit(&state.currentInputs,
            std::shared_ptr<const FrameInputs>{}, std::memory_order_release);
        return false;
    }
    if (TimedSetFrameGenerationConfig(state, &config) == FFX_OK)
    {
        if (configuredInput && configuredInput->nativeGpuV2)
        {
            VkSemaphore graphics = VK_NULL_HANDLE;
            VkSemaphore interpolation = VK_NULL_HANDLE;
            static_assert(sizeof(graphics) == sizeof(uint64_t));
            std::memcpy(&graphics, &configuredInput->graphicsReadySemaphore,
                sizeof(graphics));
            std::memcpy(&interpolation, &configuredInput->interpolationReadySemaphore,
                sizeof(interpolation));
            if (!asteriaStageNativeProducerReadyWaitsFFX(
                    state.proxySwapchain, frame, graphics, interpolation,
                    state.graphicsFamily,
                    state.asyncWorkloadsActive ? state.asyncComputeFamily
                                               : state.graphicsFamily,
                    state.asyncWorkloadsActive ? VK_TRUE : VK_FALSE))
            {
                state.historyReset.store(true);
                config.frameGenerationEnabled = false;
                TimedSetFrameGenerationConfig(state, &config);
                std::atomic_store_explicit(&state.currentInputs,
                    std::shared_ptr<const FrameInputs>{}, std::memory_order_release);
                return false;
            }
        }
        return true;
    }"""
replace(runtime,anchor,replacement,"real FFX per-frame queue stage after native V2 admission")

layer="Runtime/FrameGeneration/Layer/AsteriaFrameGenerationLayer.cpp"
anchor='extern "C" int32_t __stdcall AsteriaQueryFrameInputConsumerExactV2('
insert="""// Exact Layer V2 source + acquired swapchain, producer semaphore arming.
// No queue submit or fake completion. The SDK owns actual FFX wait lists.
extern "C" int32_t __stdcall AsteriaArmFrameInputReadyV1(
    const AsteriaFrameInputReadyWaitsV1 *request)
{
    if (!request || request->struct_size != sizeof(*request) ||
        request->api_version != ASTERIA_FG_NATIVE_READY_WAITS_API_V1 ||
        request->flags || request->reserved ||
        request->ticket.struct_size != sizeof(request->ticket) ||
        request->ticket.api_version != ASTERIA_FG_INPUT_API_V1 ||
        request->ticket.reserved ||
        !request->ticket.registration || !request->ticket.device ||
        !request->ticket.swapchain || !request->ticket.generation ||
        !request->ticket.frame_id || !request->ticket.acquire_id ||
        request->ticket.image_index == UINT32_MAX ||
        !request->graphics_ready_semaphore ||
        !request->interpolation_ready_semaphore ||
        request->graphics_ready_semaphore == request->interpolation_ready_semaphore)
        return ASTERIA_FG_INPUT_INVALID_ARGUMENT;
    if (!asteria_fg_runtime::IsNativeReadyWaitsRequested())
        return ASTERIA_FG_INPUT_UNAVAILABLE;
    try { return asteria_fg_runtime::input_bridge::ArmNativeReady(*request); }
    catch (...) { return ASTERIA_FG_INPUT_INTERNAL_ERROR; }
}

"""
replace(layer,anchor,insert+anchor,"Layer real x64 export")
defs="Runtime/FrameGeneration/Layer/AsteriaFrameGenerationLayer.def"
anchor="    AsteriaQueryFrameInputConsumerExactV2"
replace(defs,anchor,anchor+"\n    AsteriaArmFrameInputReadyV1","x64 exports")
print("LDGF_C03_EXACT_LAYER_READY_ARM_PASS exact_v2=1 default_off=1 game_wait=1 interp_wait=1 game=0 generated_present=0")
