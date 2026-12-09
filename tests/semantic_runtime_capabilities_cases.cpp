#include "../integration/semantic/runtime_capabilities.h"
#include <cassert>
using namespace ldgf::runtime;
int main() {
 Receipt r{};r.device=1;r.generation=2;r.frame=3;
 r.producerSequence=7;r.hostSequence=7;
 assert(!eligible(r,Consumer::Transport));
 r.verified=Transport;
 assert(eligible(r,Consumer::Transport));
 assert(!eligible(r,Consumer::Motion));
 assert(!eligible(r,Consumer::FrameGeneration));
 assert(!eligible(r,Consumer::RayTracingScene));
 r.hostSequence=8;
 assert(!eligible(r,Consumer::Transport));
 r.hostSequence=7;
 r.verified=Motion;
 assert(eligible(r,Consumer::Motion));
 assert(!eligible(r,Consumer::FrameGeneration));
 assert(eligible(r,Consumer::RayTracingScene));
 r.verified=FrameGeneration;
 assert(eligible(r,Consumer::FrameGeneration));
 r.generation=0;
 assert(!eligible(r,Consumer::FrameGeneration));
 r.generation=2;r.version=2;
 assert(!eligible(r,Consumer::Motion));
 r.version=1;r.producerSequence=0;
 assert(!eligible(r,Consumer::Motion));
 return 0;
}
