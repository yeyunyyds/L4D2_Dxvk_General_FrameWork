// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_asteria_v2_ticket.h"
#include <cassert>
#include <cstdio>
using namespace ldgf_asteria_v2;
#if defined(_WIN32)
static void __stdcall retain(void*){}
#else
static void retain(void*){}
#endif
static Ticket ticket(){
 Ticket t{};t.registration=70;t.device=101;t.swapchain=900;
 t.generation=7;t.frame=15;t.width=1920;t.height=1200;
 t.imageIndex=2;t.acquireId=1400;
 return t;
}
int main(){
 auto t=ticket();ldgf_live_handoff::NativeTicket n{};
 assert(validateTicket(t,70,101,900,7,15,1920,1200,n));
 assert(n.imageIndex==2&&n.acquireSequence==1400);
 auto wrong=t;wrong.registration=71;
 assert(!validateTicket(wrong,70,101,900,7,15,1920,1200,n));
 wrong=t;wrong.device=999;
 assert(!validateTicket(wrong,70,101,900,7,15,1920,1200,n));
 wrong=t;wrong.acquireId=0;
 assert(!validateTicket(wrong,70,101,900,7,15,1920,1200,n));
 wrong=t;wrong.generation=8;
 assert(!validateTicket(wrong,70,101,900,7,15,1920,1200,n));
 wrong=t;wrong.size=71;
 assert(!validateTicket(wrong,70,101,900,7,15,1920,1200,n));
 Submission s{};s.ticket=t;
 s.depthImage=201;s.motionImage=202;s.hudlessImage=203;s.uiImage=204;
 s.producerQueue=333;s.depthFormat=FormatR32;s.motionFormat=FormatRG32;
 s.hudlessFormat=FormatRGBA8;s.uiFormat=FormatRGBA8;
 s.imageLayout=LayoutShaderReadOnly;
 s.motionSource=1;
 s.flags=DepthScene|GpuOrdered|HudAbsent|UiPremultiplied;
 s.frameTimeMs=16.66f;s.nearPlane=.1f;s.farPlane=1000.f;
 s.verticalFov=1.2f;s.metersPerUnit=.0254f;
 s.leaseContext=&s;s.retain=retain;s.release=retain;
 assert(validateSubmission(s));
 // A UI source must NEVER be interpreted without explicit premul
 // semantics; the real FFX SDK selects a DIFFERENT shader pipeline.
 auto unlabeled=s;unlabeled.flags&=~UiPremultiplied;
 assert(!validateSubmission(unlabeled));
 auto bad=s;bad.hudlessImage=0;
 assert(!validateSubmission(bad));
 bad=s;bad.uiImage=0;
 assert(!validateSubmission(bad));
 bad=s;bad.producerQueue=0;
 assert(!validateSubmission(bad));
 bad=s;bad.flags=DepthScene|GpuOrdered; // no HUD claim
 assert(!validateSubmission(bad));
 bad=s;bad.flags|=NoUiResources;
 assert(!validateSubmission(bad));
 // The schema supports scene-only inputs, but that state has no UI
 // resources; it MUST NOT be promoted into a verified HUD compositor.
 bad=s;bad.flags|=NoUiResources;
 bad.hudlessImage=bad.uiImage=0;
 bad.hudlessFormat=bad.uiFormat=0;
 assert(!validateSubmission(bad)); // no UI may carry no premul marker
 bad.flags&=~UiPremultiplied;
 assert(validateSubmission(bad));
 bad=s;bad.ticket.acquireId++;
 assert(validateSubmission(bad)); // structure alone cannot authenticate a ticket.
 assert(validateTicket(bad.ticket,70,101,900,7,15,1920,1200,n));
 std::puts("LDGF_ASTERIA_V2_TICKET_PASS ticket_abi=72 submission_abi=256 strict_identity=1 native_source_contract=1 not_generated_present=1");
 return 0;
}
