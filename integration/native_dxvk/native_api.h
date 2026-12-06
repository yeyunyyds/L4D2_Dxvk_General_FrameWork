#pragma once
#include <cstdint>
// Fixed-width diagnostic ABI; no Vulkan handles, pointers, or resource leases
// returned. All calls use cdecl on x86; the device is a live caller-owned COM ref.
namespace ldgf_native {
constexpr uint32_t Version=1;
enum Status:uint32_t { Ok=0, NoDepth=1, Unsupported=2, AllocationFailed=3, Duplicate=4, Invalid=5 };
struct Info {
 uint32_t size=sizeof(Info),version=Version,status=Invalid,generation=0;
 uint32_t view=0,width=0,height=0,format=0,samples=0,usage=0,sampled=0;
 uint32_t markers=0,presentQueued=0,presentAtMarker=0;
};
static_assert(sizeof(Info)==56,"LDGF native ABI");
using Mark=uint32_t (__cdecl*)(void*,uint32_t,Info*);
using Query=uint32_t (__cdecl*)(void*,Info*);
}
