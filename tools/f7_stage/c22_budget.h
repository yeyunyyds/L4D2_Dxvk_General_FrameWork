// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
namespace c22 {
struct Budget {
 std::uint32_t epoch=0;
 std::uint64_t serial=0;
 unsigned eligible=0;
 bool open(std::uint32_t e,std::uint64_t s) noexcept {
  if(!e||!s)return false;
  if(e!=epoch||s!=serial){epoch=e;serial=s;eligible=0;}
  return eligible<128;
 }
 bool take() noexcept {
  if(eligible>=128)return false;
  ++eligible;
  return eligible==1||eligible==8||eligible==32||eligible==128;
 }
};
}
