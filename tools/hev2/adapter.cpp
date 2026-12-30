// SPDX-License-Identifier: MIT
// Separate x64 ABI target. Never load the C50 bootstrap or claim a Vulkan Layer.
#include "session.h"
namespace {
ldgf::hev2::Session session;
BOOL WINAPI start(const LDBHostV2* host){return session.start(host);}
void WINAPI receive(const LDBMessageV2* m){session.message(m);}
void WINAPI observe(const LDBEventV2* e){session.event(e);}
void beforeNative(const LDBPresentCallV2* c){session.present(c);}
}
#pragma comment(linker, "/EXPORT:LDBHostExtensionGetApiV2")
extern "C" BOOL WINAPI LDBHostExtensionGetApiV2(uint32_t v,LDBPluginV2* out){
 if(!out||v!=LDB_ABI_V2||out->version!=v||out->size<sizeof(*out))return FALSE;
 *out={sizeof(*out),LDB_ABI_V2,UINT64_C(0x4c44474643353101),
   LDB_CAP_LIFECYCLE|LDB_CAP_ORDERED,LDB_CAP_GPU_QUERY|LDB_CAP_PRESENT_ONCE,
   LDB_LIFECYCLE_MASK
#ifdef LDGF_HEV2_TEST_DRAW
   |LDB_FIFO_DRAW_MASK
#endif
   ,start,observe,receive,beforeNative};
 return TRUE;
}
#ifdef LDGF_HEV2_TEST
extern "C" __declspec(dllexport) void WINAPI Inspect51(ldgf::hev2::Stats* s){*s=session.stats;}
#endif
