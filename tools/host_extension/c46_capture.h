// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
namespace c46 {
inline bool enabled=false;
constexpr bool burst(std::uint64_t s) noexcept {
 return s>=192 && s%32<3;
}
constexpr bool full(unsigned window) noexcept {return window==0||window==1||window==4;}
constexpr bool capture(unsigned window,unsigned copies,std::uint64_t s) noexcept {
 if(copies<32&&s>=192&&s%32<8)return burst(s);
 return full(window);
}
template<class Color,class Depth>
bool matches(const Color& c,const Depth& d,unsigned uid) noexcept {
 return uid&&c.gpuCopiesComplete&&c.originalPresentSucceeded&&c.finalDisplayColorCopied&&
 c.nativeTicketExactlyRequeried&&d.exactTicketRequeried&&d.exactConsumerQueueObserved&&
 c.presentUid==uid&&c.beforePresentUid==uid&&c.stageUid&&c.stageUid==d.stageUid&&
 c.epoch==d.sourceEpoch&&c.generation==d.generation&&c.serial==d.serial&&
 c.width==d.width&&c.height==d.height;
}
}
