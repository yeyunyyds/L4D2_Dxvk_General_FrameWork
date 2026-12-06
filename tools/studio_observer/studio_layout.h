#pragma once
// x86 offsets independently checked against the pinned Studio PE. Only a
// bounded diagnostic prefix is copied, not assumed to be an entire palette.
#include <array>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <algorithm>
namespace studio_probe {
inline uint32_t word(const unsigned char* p) noexcept {
 uint32_t v=0;std::memcpy(&v,p,4);return v;
}
struct Group {uint32_t header=0,hardware=0,records=0,count=0;};
inline Group group(const std::array<unsigned char,16>& data) noexcept{
 return {word(data.data()),word(data.data()+4),word(data.data()+8),word(data.data()+12)};
}
inline bool pointer(uint32_t p,uint32_t bytes) noexcept {
 return bytes&&p>=0x10000u&&(p&3u)==0&&p<=0xffffffffu-bytes;
}
inline bool validGroup(const Group& g) noexcept {
 return pointer(g.header,160)&&pointer(g.hardware,4)&&g.count&&g.count<=4096&&pointer(g.records,96);
}
struct Header {uint32_t checksum=0,version=0,length=0,bones=0;};
inline bool header(const std::array<unsigned char,160>& data,Header& h) noexcept{
 h={word(data.data()+8),word(data.data()+4),word(data.data()+76),word(data.data()+156)};
 return word(data.data())==0x54534449u&&h.version>=44&&h.version<=49&&h.checksum&&
 h.length>=160&&h.length<=64u*1024*1024&&h.bones&&h.bones<=256;
}
inline bool indexedAddress(uint32_t base,uint32_t index,uint32_t stride,uint32_t bytes,uint32_t& out) noexcept{
 const uint64_t address=uint64_t(base)+uint64_t(index)*stride;
 if(address>0xffffffffu||!pointer(static_cast<uint32_t>(address),bytes))return false;
 out=static_cast<uint32_t>(address);return true;
}
inline bool finiteMatrices(const float* p,unsigned count) noexcept{
 if(!p||!count||count>256)return false;
 for(unsigned i=0;i<count*12;++i)if(!std::isfinite(p[i])||std::abs(p[i])>1e8f)return false;
 return true;
}
}
