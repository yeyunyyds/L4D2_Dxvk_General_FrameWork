// SPDX-License-Identifier: MIT
#pragma once
#include <ldb_device.h>
namespace ldgf::hev2 {
constexpr uint64_t owner=UINT64_C(0x4c44474643353101);
struct Negotiation {
 LdbHev2QueryDeviceFn query=nullptr;
 static constexpr uint32_t requested=LDB_DEVICE_COMPUTE|LDB_DEVICE_TIMELINE|LDB_DEVICE_TIMESTAMPS;
 bool begin(LdbHev2RequestDeviceFn request,LdbHev2QueryDeviceFn lookup)noexcept{
  if(!request||!lookup||query||!request(owner,requested))return false;
  query=lookup;
  return true;
 }
 uint32_t inspect(void* device,void* producer)const noexcept{
  LdbHev2DeviceGrant g{};g.size=sizeof(g);
  if(!query||!device||!producer||!query(owner,device,&g)||g.size!=sizeof(g)||
     (g.flags&~requested))return 0;
  if(!g.queue||g.queue==producer||g.family==UINT32_MAX||g.index==UINT32_MAX)
    g.flags&=~LDB_DEVICE_COMPUTE;
  return g.flags; // No borrowed queue stored, no queue operations.
 }
};
}
