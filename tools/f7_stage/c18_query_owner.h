// SPDX-License-Identifier: MIT
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include "../../integration/host_extension/c18_launch.h"

namespace ldgf_c18_query_owner {
// Snapshot only the IUnknown dispatch slot of this live interface. Do not
// call the address, chase thunks, load/unload a module or hash on this thread.
inline std::uintptr_t snapshot(const void* object) noexcept {
 const auto proc=GetCurrentProcess();
 std::uintptr_t table=0, entry=0;
 SIZE_T n=0;
 if(!object||!ReadProcessMemory(proc,object,&table,sizeof(table),&n)||
    n!=sizeof(table)||!table)return 0;
 n=0;
 if(!ReadProcessMemory(proc,reinterpret_cast<const void*>(table),&entry,sizeof(entry),&n)||
    n!=sizeof(entry))return 0;
 return entry;
}

struct Owner {
 const char* status="no_entry";
 char name[128]="unknown";
 char sha256[65]="unknown";
};

// Resolve later on the diagnostic worker (not the render callback). The
// observed slot can belong to a wrapper. It cannot identify its downstream
// target, and an address may have ceased to be mapped by the time we resolve.
inline Owner describe(std::uintptr_t addr) noexcept {
 Owner out;
 if(!addr)return out;
 MEMORY_BASIC_INFORMATION mbi{};
 const auto ptr=reinterpret_cast<const void*>(addr);
 if(!VirtualQuery(ptr,&mbi,sizeof(mbi))||mbi.State!=MEM_COMMIT) {
  out.status="mapping_unavailable";return out;
 }
 if(mbi.Type!=MEM_IMAGE){out.status="non_image";return out;}
 HMODULE mod=nullptr;
 if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
    reinterpret_cast<LPCWSTR>(addr),&mod)){
  out.status="module_unavailable";return out;
 }
 out.status="image";
 wchar_t path[32768]{};
 const DWORD n=GetModuleFileNameW(mod,path,32768);
 if(n>0&&n<32768){
  const wchar_t* base=path;
  for(DWORD i=0;i<n;++i)if(path[i]==L'\\'||path[i]==L'/')base=path+i+1;
  const auto len=static_cast<std::size_t>(path+n-base);
  bool ok=len&&len<sizeof(out.name);
  for(std::size_t i=0;ok&&i<len;++i){
   const auto c=base[i];
   ok=(c>=L'A'&&c<=L'Z')||(c>=L'a'&&c<=L'z')||(c>=L'0'&&c<=L'9')||c==L'.'||c==L'_'||c==L'-';
  }
  if(ok){
   for(std::size_t i=0;i<len;++i)out.name[i]=static_cast<char>(base[i]);
   out.name[len]=0;
  }
 }
 std::array<unsigned char,32> digest{};
 if(ldgf_c18::moduleDigest(mod,digest))
  for(unsigned i=0;i<32;++i)sprintf_s(out.sha256+2*i,65-2*i,"%02x",digest[i]);
 FreeLibrary(mod);
 return out;
}
}
