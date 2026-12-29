// SPDX-License-Identifier: MIT
#pragma once
#include <atomic>
#include <cstdint>
// Diagnostic join hints only. No identity/permission semantics, no new wire
// payload. Only the first successful transport of each kind is sampled.
namespace c48_stamp {
inline std::uint64_t tag(const void* bytes,unsigned size) noexcept {
 const auto p=static_cast<const unsigned char*>(bytes);
 std::uint64_t v=14695981039346656037ull;
 for(unsigned i=0;i<size;++i)v=(v^p[i])*1099511628211ull;
 return v?v:1;
}
inline std::atomic<std::uint64_t> first{0};
template<class Packet>inline void remember(const Packet& v) noexcept {
 if(first.load(std::memory_order_relaxed))return;
 std::uint64_t empty=0;
 first.compare_exchange_strong(empty,tag(&v,sizeof v),std::memory_order_relaxed);
}
#if defined(_WIN32) && !defined(_WIN64)
inline unsigned long long process() noexcept {
 FILETIME created{},exited{},kernel{},user{};
 if(!GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user))return 0;
 const DWORD parts[]={created.dwLowDateTime,created.dwHighDateTime,GetCurrentProcessId()};
 return tag(parts,sizeof parts);
}
#endif
}
