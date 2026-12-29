# SPDX-License-Identifier: MIT
"""Only the LDGF staging checkout. Isolate a previously unused, Layer-added queue."""
from pathlib import Path
import sys
root=Path(sys.argv[1])/'Runtime/FrameGeneration/Layer'
layer=root/'AsteriaFrameGenerationLayer.cpp'
runtime=root/'FrameGenerationRuntime.h'
def once(s,a,b):
    if s.count(a)!=1: raise SystemExit('C50 unexpected anchor '+a[:64])
    return s.replace(a,b)
r=runtime.read_text(encoding='utf-8')
c=layer.read_text(encoding='utf-8')
r=once(r,'struct FgQueueCandidate\n{','struct FgQueueCandidate\n{')
r=once(r,'VkQueue queue = VK_NULL_HANDLE;\n};\n\nstruct GpuImage','VkQueue queue = VK_NULL_HANDLE;\n    uint32_t c50AppCount = UINT32_MAX;\n};\n\nstruct GpuImage')
r=once(r,'bool asyncWorkloadsActive = false;', 'bool asyncWorkloadsActive = false;\n    uint32_t c50Reader = UINT32_MAX;')
r=once(r,'state.gameQueue = queues.gameQueue;', '''state.gameQueue = queues.gameQueue;
    state.c50Reader = UINT32_MAX;
    for (const auto &q : queues.candidates)
    {
        if (!q.queue || q.family != queues.asyncComputeFamily || q.family == queues.graphicsFamily) continue;
        unsigned earlier=0;
        for (const auto &p:queues.candidates)
            if (p.family==q.family && p.flags==q.flags && p.queue && p.index<3) earlier |= 1u<<p.index;
        if (c50::spare(q.index,q.c50AppCount,earlier==7?3:0,
            (q.flags & VK_QUEUE_COMPUTE_BIT) && !(q.flags & VK_QUEUE_GRAPHICS_BIT),
            q.queue==queues.gameQueue || q.queue==queues.presentQueue ||
            q.queue==queues.asyncComputeQueue || q.queue==queues.imageAcquireQueue,false))
        {
            state.c50Reader=q.index;
            break;
        }
    }''')
a='resolvedFgQueues.candidates.push_back({family, index, flags, queue});'
c=once(c,a,'''uint32_t appCount50=0, matches50=0;
                        for(uint32_t k=0;k<info->queueCreateInfoCount;++k){
                            const auto &original=info->pQueueCreateInfos[k];
                            if(original.queueFamilyIndex!=family)continue;
                            ++matches50;
                            appCount50=original.flags?UINT32_MAX:original.queueCount;
                        }
                        if(matches50>1)appCount50=UINT32_MAX;
                        resolvedFgQueues.candidates.push_back({family,index,flags,queue,appCount50});''')
# Separate private diagnostic export. Never expose the SDK queue itself.
anchor='static bool IsFgSwapchainHandle(VkSwapchainKHR swapchain)\n{'
c=once(c,anchor,'''extern "C" __declspec(dllexport) uint32_t __stdcall LDGFC50PrivateReader(
    const AsteriaFrameInputTicketV1 *input,uint32_t family)
{
    if(!input || family==UINT32_MAX)return UINT32_MAX;
    try {
        AsteriaFrameInputConsumerExactV2 q{};
        q.struct_size=sizeof(q);q.api_version=ASTERIA_FG_CONSUMER_EXACT_API_V2;q.ticket=*input;
        if(AsteriaQueryFrameInputConsumerExactV2(&q)!=ASTERIA_FG_INPUT_OK ||
           q.async_compute_family!=family || q.flags!=1u)return UINT32_MAX;
        uint32_t index=UINT32_MAX,matches=0;
        {
            const std::lock_guard<std::mutex> lock(StateMutex);
            for(const auto &entry:FgSwapchains){
                const auto &s=entry.second;
                if(!s||!s->nativeProviderBound||s->retiredForAcquisition||
                   asteria_vk::Bits(s->device)!=input->device||
                   asteria_vk::Bits(s->proxySwapchain)!=input->swapchain||
                   !s->asyncWorkloadsEnabled||s->asyncComputeFamily!=family)continue;
                ++matches;index=s->c50Reader;
            }
        }
        if(matches!=1 || index<3 || index==UINT32_MAX ||
           AsteriaQueryFrameInputConsumerExactV2(&q)!=ASTERIA_FG_INPUT_OK ||
           q.async_compute_family!=family || q.flags!=1u)return UINT32_MAX;
        return index;
    }catch(...){return UINT32_MAX;}
}

'''+anchor)
(root/'LDGFC50Private.h').write_bytes(Path('integration/host_extension/c50_private.h').read_bytes())
runtime.write_text('#include "LDGFC50Private.h"\n'+r,encoding='utf-8')
layer.write_text(c,encoding='utf-8')
print('C50_PRIVATE_READER_PATCH_PASS')
