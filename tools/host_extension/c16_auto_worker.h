// SPDX-License-Identifier: MIT
#pragma once
#include "c16_auto_snapshot.h"
#include <new>
#include <cwchar>
namespace ldgf_c16::autosave {
// One attempt per Host lifetime; never waits on render thread. Worker owns
// only a CPU copy and a module reference, not a GPU resource or live log.
inline volatile LONG status=0; // 0 idle, 1 submitted, 2 saved, 3 failed
inline LONG current() noexcept {return InterlockedCompareExchange(&status,0,0);}
struct Job { HMODULE owner; Page snapshot; };
inline DWORD WINAPI writeJob(void* incoming) noexcept {
 auto* job=static_cast<Job*>(incoming);
 const auto owner=job->owner;
 wchar_t output[4096]{},temp[4096]{};
 const DWORD n=GetModuleFileNameW(owner,output,4096);
 bool saved=false;
 if(n&&n<4096){
  wchar_t* tail=output+n;
  while(tail>output&&tail[-1]!=L'\\'&&tail[-1]!=L'/')--tail;
  FILETIME born{},exit{},kernel{},user{};
  if(tail>output&&GetProcessTimes(GetCurrentProcess(),&born,&exit,&kernel,&user)){
   const uint64_t stamp=(uint64_t(born.dwHighDateTime)<<32)|born.dwLowDateTime;
   const auto room=4096-static_cast<size_t>(tail-output);
   if(room>128&&swprintf_s(tail,room,L"LDGF-C16-Auto-%lu-%llu-%llu.bin",
     GetCurrentProcessId(),static_cast<unsigned long long>(stamp),
     static_cast<unsigned long long>(job->snapshot.serial))>0&&
      swprintf_s(temp,L"%ls.partial",output)>0)
     saved=writeSnapshot(temp,output,job->snapshot);
  }
 }
 delete job;
 InterlockedExchange(&status,saved?2:3);
 FreeLibraryAndExitThread(owner,0);
}
inline bool submit(bool requested,Page* page) noexcept {
 if(!requested||current()!=0)return false;
 Page sample{};
 if(!snapshotComplete(page,sample)||InterlockedCompareExchange(&status,1,0)!=0)return false;
 HMODULE owner=nullptr;
 if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
       reinterpret_cast<LPCWSTR>(const_cast<LONG*>(&status)),&owner)){
  InterlockedExchange(&status,3);return false;
 }
 auto* job=new(std::nothrow) Job{owner,sample};
 if(!job){FreeLibrary(owner);InterlockedExchange(&status,3);return false;}
 const HANDLE thread=CreateThread(nullptr,0,writeJob,job,0,nullptr);
 if(!thread){delete job;FreeLibrary(owner);InterlockedExchange(&status,3);return false;}
 CloseHandle(thread);
 return true;
}
}
