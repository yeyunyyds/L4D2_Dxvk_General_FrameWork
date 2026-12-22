// SPDX-License-Identifier: MIT
#pragma once
#include <cstring>
namespace c24 {
constexpr unsigned tileBytes(unsigned fmt,bool scene){
 return fmt==44?256u:(scene&&fmt==97?512u:0u);
}
constexpr unsigned preOffset=256;
template<class Row> bool split(Row& primary,Row* pre,const void* data,unsigned size){
 const unsigned n=tileBytes(primary.format,pre==nullptr);
 if(!data||!n||size!=(pre?512u:n)||primary.width<8||primary.height<8||
    (pre&&(pre==&primary||pre->format!=44||pre->width!=primary.width||pre->height!=primary.height)))return false;
 std::memcpy(primary.bytes,data,n);
 if(pre)std::memcpy(pre->bytes,static_cast<const unsigned char*>(data)+preOffset,256);
 return true;
}
}
