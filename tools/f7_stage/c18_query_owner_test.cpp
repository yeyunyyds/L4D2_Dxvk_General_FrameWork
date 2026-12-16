// SPDX-License-Identifier: MIT
#include "c18_query_owner.h"
#include <cstring>

namespace {
 __declspec(noinline) HRESULT WINAPI fixtureQuery(void*, const void*, void**) {
  return E_NOINTERFACE;
 }
}
int main(){
 using namespace ldgf_c18_query_owner;
 const auto addr=reinterpret_cast<std::uintptr_t>(&fixtureQuery);
 const std::uintptr_t table[]={addr};
 const void* object[]={table};
 if(snapshot(object)!=addr||snapshot(nullptr)!=0||snapshot(reinterpret_cast<void*>(1))!=0)return 1;
 const auto module=describe(snapshot(object));
 if(std::strcmp(module.status,"image")||
    _stricmp(module.name,"C18QueryOwnerTest.exe")||
    std::strlen(module.sha256)!=64)return 2;
 const auto missing=describe(0);
 if(std::strcmp(missing.status,"no_entry"))return 3;
 // Data-only, private allocation: no code is written, modified or executed.
 void* privateMem=VirtualAlloc(nullptr,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
 if(!privateMem)return 4;
 const auto other=describe(reinterpret_cast<std::uintptr_t>(privateMem));
 VirtualFree(privateMem,0,MEM_RELEASE);
 if(std::strcmp(other.status,"non_image")||std::strcmp(other.name,"unknown"))return 5;
 std::puts("PASS query slot snapshot and worker image basename/hash; no owner for a private address");
}
