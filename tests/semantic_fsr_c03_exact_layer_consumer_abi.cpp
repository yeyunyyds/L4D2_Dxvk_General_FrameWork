// SPDX-License-Identifier: MIT
// Compile with the REAL pinned AsteriaFrameInputApi.h *after* the
// official integration/fg/asteria-x64.patch has applied cleanly.
#include "../tools/host_extension/fsr_asteria_v2_ticket.h"
#include "Runtime/FrameGeneration/Layer/AsteriaFrameInputApi.h"
#include <cstddef>
#include <type_traits>
static_assert(ASTERIA_FG_CONSUMER_EXACT_API_V2==2u);
static_assert(sizeof(ldgf_asteria_v2::ConsumerExact)==
              sizeof(AsteriaFrameInputConsumerExactV2));
static_assert(sizeof(ldgf_asteria_v2::ConsumerExact)==96);
static_assert(offsetof(ldgf_asteria_v2::ConsumerExact,ticket)==
              offsetof(AsteriaFrameInputConsumerExactV2,ticket));
static_assert(offsetof(ldgf_asteria_v2::ConsumerExact,graphicsFamily)==
              offsetof(AsteriaFrameInputConsumerExactV2,graphics_family));
static_assert(offsetof(ldgf_asteria_v2::ConsumerExact,asyncComputeFamily)==
              offsetof(AsteriaFrameInputConsumerExactV2,async_compute_family));
static_assert(offsetof(ldgf_asteria_v2::ConsumerExact,flags)==
              offsetof(AsteriaFrameInputConsumerExactV2,flags));
static_assert(offsetof(ldgf_asteria_v2::ConsumerExact,reserved)==
              offsetof(AsteriaFrameInputConsumerExactV2,reserved));
static_assert(sizeof(ldgf_asteria_v2::Ticket)==
              sizeof(AsteriaFrameInputTicketV1));
static_assert(sizeof(ldgf_asteria_v2::Consumer)==
              sizeof(AsteriaFrameInputConsumerV1));
// Exact native interface dispatch is a 1-pointer stdcall method.
// The old device-only V1 export remains entirely distinct.
static_assert(!std::is_same_v<ldgf_asteria_v2::QueryConsumerFn,
                              ldgf_asteria_v2::QueryConsumerExactFn>);
int main(){return 0;}
