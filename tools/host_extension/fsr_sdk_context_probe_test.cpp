#include "fsr_sdk_context_probe.h"
#include "fsr_empty_queue_probe.h"
#include <cassert>
int main(){
 using namespace ldgf_fsr_context;
 assert(!ldgf_fsr_context::requested()); // No SDK create
 assert(!ldgf_fsr_submit::requested()); // No queue submit
 const auto missing=once(VK_NULL_HANDLE,VK_NULL_HANDLE,1280,720);
 assert(!missing.dllLoaded&&!missing.created&&!missing.destroyed);
 const auto invalid=once(VK_NULL_HANDLE,VK_NULL_HANDLE,0,0);
 assert(!invalid.created&&!invalid.destroyed);
 return 0;
}
