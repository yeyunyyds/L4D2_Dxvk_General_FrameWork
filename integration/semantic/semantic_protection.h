// SPDX-License-Identifier: MIT
#pragma once
// Backend-independent protection policy oracle, not a runtime adapter.
// GPU masks must use this same truth table; do not call per pixel on CPU.
#include "frame_coordinator.h"
#include <cstdint>
namespace ldgf::semantic::protection {
enum Category : uint8_t { Hud=1, Viewmodel=2, Body=4, Dynamic=8 };
constexpr uint8_t All=Hud|Viewmodel|Body|Dynamic;
enum class Mode : uint8_t { Legacy, Augment, ReplaceVerified };
struct Policy {
 Mode mode=Mode::Legacy;
 uint8_t enabled=All;
};
// Producer-owned evidence, never inferred from a model name, phase ordinal,
// bounding box, candidate depth, or a zero motion value. The adapter must
// prove frame ownership, pixel alignment, visible coverage and GPU lifetime.
// complete is per category, not "some models were successfully drawn".
struct Evidence {
 Key key{};
 Resource mask{};
 bool orderedBoundary=false, pixelAligned=false, visibleCoverage=false, retained=false;
 uint8_t positiveCategories=0, completeCategories=0;
};
struct Plan {
 uint8_t enabled=0, positive=0, replace=0;
};
// No use of previous frame masks, auxiliary views or uncertified resources.
inline Plan plan(const Key& key,const Extent& extent,const Policy& policy,const Evidence& e) noexcept {
 Plan p{};p.enabled=uint8_t(policy.enabled&All);
 if(policy.mode!=Mode::Augment&&policy.mode!=Mode::ReplaceVerified)return p;
 if(!key.valid()||!extent.valid()||!(key==e.key)||!e.mask.valid(key,extent)||
    !e.orderedBoundary||!e.pixelAligned||!e.visibleCoverage||!e.retained)return p;
 if((e.positiveCategories&~All)||(e.completeCategories&~All)||
    (e.completeCategories&~e.positiveCategories))return p;
 p.positive=uint8_t(e.positiveCategories&p.enabled);
 if(policy.mode==Mode::ReplaceVerified)p.replace=uint8_t(e.completeCategories&p.positive);
 return p;
}
// Per-pixel oracle: legacy and semantic category bits are separate inputs.
// A verified positive can add protection even when capture is incomplete.
// A negative can remove legacy protection only when coverage of that category
// is complete; an incomplete/unknown category cannot silently become clear.
inline uint8_t resolve(const Plan& p,uint8_t legacy,uint8_t semantic) noexcept {
 return uint8_t(((legacy&p.enabled)&~p.replace)|(semantic&p.positive));
}
}
