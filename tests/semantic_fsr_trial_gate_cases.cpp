#include "../tools/ldgf_fsr_trial_gate.h"
#include <cassert>
#include <cstdint>

using namespace ldgf_fsr_trial;
Frame valid(uint64_t generation = 1, uint64_t frame = 10,
            uint64_t ticket = 100) {
  Frame e{};
  e.flags = Required;
  e.generation = generation;
  e.frameId = e.colorFrame = e.depthFrame = e.motionFrame = frame;
  e.sourceViewId = 3;
  e.presentTicket = ticket;
  e.producerQueue = e.consumerQueue = 123;
  e.producerCommand = e.consumerCommand = 789;
  return e;
}
int main() {
  Gate gate;
  auto a = valid();
  assert(gate.inspect(a) == Decision::Reset);
  gate.commit(a);
  auto b = valid(1,11,101);
  assert(gate.inspect(b) == Decision::Continue);
  gate.commit(b);
  assert(gate.inspect(b) == Decision::Reject);
  assert(gate.inspect(valid(1,13,103)) == Decision::Reject);
  assert(gate.inspect(valid(1,12,100)) == Decision::Reject);
  assert(gate.inspect(valid(2,1,1)) == Decision::Reject);
  for (int issue = 0; issue < 12; ++issue) {
    auto c = valid(1,12,102);
    switch (issue) {
      case 0: c.version++; break;
      case 1: c.size--; break;
      case 2: c.flags &= ~SameRenderView; break;
      case 3: c.flags |= 0x80000000u; break;
      case 4: c.colorFrame--; break;
      case 5: c.depthFrame--; break;
      case 6: c.motionFrame--; break;
      case 7: c.consumerQueue++; break;
      case 8: c.consumerCommand++; break;
      case 9: c.producerCommand = 0; break;
      case 10: c.presentTicket = 0; break;
      case 11: c.sourceViewId = 0; break;
    }
    assert(gate.inspect(c) == Decision::Reject);
  }
  // A rejection must not promote or mutate previously accepted history.
  assert(gate.inspect(valid(1,12,102)) == Decision::Continue);
  gate.reset();
  assert(gate.inspect(valid(2,1,1)) == Decision::Reject);
  assert(gate.inspect(valid(1,12,102)) == Decision::Reset);
  // Reset within one generation is allowed but old borrowed Vulkan image
  // handles must never be silently bound to a new swapchain generation.
  Gate freshBackend;
  assert(freshBackend.inspect(valid(2,1,1)) == Decision::Reset);
  auto fresh = valid(2,1,1);
  freshBackend.commit(fresh);
  assert(freshBackend.inspect(valid(2,2,2)) == Decision::Continue);
  return 0;
}
