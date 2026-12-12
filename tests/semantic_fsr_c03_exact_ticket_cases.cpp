// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_c03_exact_ticket_contract.h"
#include <cassert>
using namespace ldgf_c03_exact_ticket;
static Ticket ticket(std::uint64_t frame,std::uint64_t acquire) {
 Ticket t{};
 t.registration=17;t.device=42;t.swapchain=99;
 t.generation=3;t.frame=frame;
 t.width=1920;t.height=1080;t.imageIndex=1;
 t.acquireId=acquire;
 return t;
}
int main() {
 const auto discover=ticket(20,31);
 auto exact=discover;
 assert(verifyExactRequery(discover,exact,17,42));
 exact.acquireId++;
 assert(!verifyExactRequery(discover,exact,17,42));
 exact=discover;exact.imageIndex++;
 assert(!verifyExactRequery(discover,exact,17,42));
 exact=discover;exact.swapchain++;
 assert(!verifyExactRequery(discover,exact,17,42));
 exact=discover;exact.generation++;
 assert(!verifyExactRequery(discover,exact,17,42));
 exact=discover;exact.frame++;
 assert(!verifyExactRequery(discover,exact,17,42));
 assert(!verifyExactRequery(discover,discover,17,43));
 assert(!verifyExactRequery(discover,discover,18,42));
 Source a{},b{};
 a.generation=b.generation=11;a.epoch=b.epoch=7;
 a.stageUid=101;a.presentUid=104;a.serial=51;
 b.stageUid=105;b.presentUid=0;b.serial=52;
 a.sourcePresentConfirmed=true;b.sourcePresentConfirmed=false;
 a.exactlyRequeried=b.exactlyRequeried=true;
 a.ticket=ticket(20,31);b.ticket=ticket(21,32);
 assert(assess(a,b,107)==Decision::EvidenceOnly);
 b.ticket.acquireId=31;
 assert(assess(a,b,107)==Decision::WrongLayerFrame);
 b.ticket.acquireId=32;b.ticket.frame=20;
 assert(assess(a,b,107)==Decision::WrongLayerFrame);
 b.ticket.frame=23;
 assert(assess(a,b,107)==Decision::WrongLayerFrame);
 b.ticket.frame=21;b.ticket.swapchain=100;
 assert(assess(a,b,107)==Decision::WrongLayerScope);
 b.ticket.swapchain=99;b.ticket.generation=4;
 assert(assess(a,b,107)==Decision::WrongLayerScope);
 b.ticket.generation=3;b.ticket.imageIndex=2;
 assert(assess(a,b,107)==Decision::EvidenceOnly);
 b.ticket.imageIndex=1;b.exactlyRequeried=false;
 assert(assess(a,b,107)==Decision::UnverifiedTicket);
 b.exactlyRequeried=true;b.serial=54;
 assert(assess(a,b,107)==Decision::SourceGap);
 b.serial=52;b.epoch=8;
 assert(assess(a,b,107)==Decision::WrongSourceScope);
 b.epoch=7;b.presentUid=107;
 assert(assess(a,b,107)==Decision::WrongSourceOrder);
 b.presentUid=0;b.sourcePresentConfirmed=true;
 assert(assess(a,b,107)==Decision::WrongSourceOrder);
 b.sourcePresentConfirmed=false;
 assert(assess(a,b,105)==Decision::WrongSourceOrder);
 assert(assess(a,b,107)==Decision::EvidenceOnly);
 return 0;
}
