// SPDX-License-Identifier: MIT
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_c03_host_shadow_draw.h"
#include <cassert>
int main(){
 using namespace ldgf_c03_host_shadow;
 static_assert(Slots==3&&MaxTailDraws==512);
 Capture capture;
 assert(capture.idle()&&!capture.armed()&&!capture.disabled());
 ldgf_bridge::F7PreHudWitness candidate{};
 candidate.serial=1;candidate.epoch=2;
 candidate.width=128;candidate.height=96;
 candidate.format=ldgf_bridge::F7BGRA8;candidate.thread=123;
 assert(!capture.arm(nullptr,1,10,11,candidate));
 IDirect3DSurface9 *black=nullptr,*white=nullptr;
 Receipt receipt{};receipt.generation=1;receipt.epoch=2;
 receipt.serial=1;receipt.presentUid=13;
 assert(!capture.acquire(receipt,&black,&white));
 assert(!black&&!white);
 assert(!capture.releaseGpu(receipt,false));
 assert(!capture.beforePresent(nullptr,1,12,false));
 assert(!capture.afterPresent(1,13,true).serial);
 assert(!Hook::get().install(nullptr,&capture));
 // The real Host load harness deliberately passes device=(void*)1.
 // Invalid yet non-null pointers must be rejected before dereference.
 assert(!Hook::get().install(
   reinterpret_cast<IDirect3DDevice9*>(1),&capture));
 capture.stop(false);
 assert(capture.disabled()&&!capture.armed());
 return 0;
}
