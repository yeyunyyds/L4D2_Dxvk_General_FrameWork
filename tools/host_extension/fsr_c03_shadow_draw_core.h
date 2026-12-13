// SPDX-License-Identifier: MIT
#pragma once
// Generic proof of native DRAW dispatch ordering. The Host adapter passes
// a real D3D9 trampoline for the same source Draw* parameters three times:
// private black -> private white -> restore RT/viewport -> original.
// Never call the real game draw after an unverified RT restoration.
// No D3D9/MinHook dependency so all failure paths run in portable CI.
#include <cstdint>
#include <utility>
namespace ldgf_c03_shadow_core {
struct Outcome {
 bool black=false,white=false,restored=false,originalCalled=false;
 std::int32_t originalResult=0;
 bool bothShadows()const noexcept{return black&&white&&restored&&originalCalled;}
};
template<class Black,class White,class Restore,class Draw>
inline Outcome execute(Black&& black,White&& white,
                       Restore&& restore,Draw&& gameDraw)noexcept{
 Outcome x{};
 x.black=static_cast<bool>(black());
 if(x.black)x.white=static_cast<bool>(white());
 x.restored=static_cast<bool>(restore()); // always, even if shadow failed
 if(!x.restored)return x; // never draw into a possibly wrong RT
 x.originalResult=static_cast<std::int32_t>(gameDraw());
 x.originalCalled=true;
 return x;
}
} // namespace ldgf_c03_shadow_core
