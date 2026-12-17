// SPDX-License-Identifier: MIT
#include <d3d9.h>
#include <cassert>
#include <cstring>
#include "../tools/host_extension/c16_auto_worker.h"
int main() {
 using namespace ldgf_c16;
 Page src{},copy{};
 copy.serial=900;
 assert(!snapshotComplete(&src,copy)&&copy.serial==900);
 src.present=1;src.device=2;src.generation=3;src.epoch=4;
 src.serial=5;src.stageUid=9;src.presentUid=10;
 for(auto& row : src.rows) {
  row.width=row.vw=1920;row.height=row.vh=1200;
  row.viewportKnown=1;row.completeUid=11;
 }
 src.rows[0].format=97;src.rows[1].format=44;
 src.rows[0].ready=1;src.rows[0].bytes[20]=0x5a;
 assert(!snapshotComplete(&src,copy)&&copy.serial==900);
 src.rows[1].ready=1;src.rows[1].bytes[20]=0xa5;
 src.rows[1].completeUid=9;
 assert(!snapshotComplete(&src,copy)&&copy.serial==900);
 src.rows[1].completeUid=11;src.rows[1].vx=1;
 assert(!snapshotComplete(&src,copy)&&copy.serial==900);
 src.rows[1].vx=0;src.present=-1;
 assert(!snapshotComplete(&src,copy)&&copy.serial==900);
 src.present=1;
 assert(snapshotComplete(&src,copy));
 assert(!std::memcmp(&src,&copy,sizeof(src)));
 wchar_t base[32768]{}, temp[32768]{}, final[32768]{};
 assert(GetTempPathW(32768,base)>0);
 assert(swprintf_s(temp,L"%lsldgf-c16-%lu.tmp",base,GetCurrentProcessId())>0);
 assert(swprintf_s(final,L"%lsldgf-c16-%lu.bin",base,GetCurrentProcessId())>0);
 assert(writeSnapshot(temp,final,copy));
 assert(GetFileAttributesW(temp)==INVALID_FILE_ATTRIBUTES);
 auto old=copy;copy.rows[0].bytes[20]=0;
 assert(!writeSnapshot(temp,final,copy));
 assert(GetFileAttributesW(temp)==INVALID_FILE_ATTRIBUTES);
 HANDLE file=CreateFileW(final,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
 assert(file!=INVALID_HANDLE_VALUE);
 Page loaded{};DWORD got=0;
 assert(ReadFile(file,&loaded,sizeof(loaded),&got,nullptr)&&got==sizeof(loaded));
 CloseHandle(file);assert(DeleteFileW(final));
 assert(!std::memcmp(&loaded,&old,sizeof(loaded)));
 assert(!autosave::submit(false,&src)&&autosave::current()==0);
 Page incomplete=src;incomplete.rows[1].ready=0;
 assert(!autosave::submit(true,&incomplete)&&autosave::current()==0);
 assert(autosave::submit(true,&src));
 assert(!autosave::submit(true,&src));
 for(int i=0;i<1000&&autosave::current()==1;++i)Sleep(10);
 assert(autosave::current()==2);
 wchar_t autoFile[4096]{};
 const auto m=GetModuleFileNameW(nullptr,autoFile,4096);
 assert(m>0&&m<4096);
 auto* name=wcsrchr(autoFile,L'\\');assert(name);++name;
 FILETIME born{},exit{},kernel{},user{};
 assert(GetProcessTimes(GetCurrentProcess(),&born,&exit,&kernel,&user));
 const uint64_t stamp=(uint64_t(born.dwHighDateTime)<<32)|born.dwLowDateTime;
 assert(swprintf_s(name,4096-static_cast<size_t>(name-autoFile),L"LDGF-C16-Auto-%lu-%llu-%llu.bin",
   GetCurrentProcessId(),static_cast<unsigned long long>(stamp),
   static_cast<unsigned long long>(src.serial))>0);
 file=CreateFileW(autoFile,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
 assert(file!=INVALID_HANDLE_VALUE);
 assert(ReadFile(file,&loaded,sizeof(loaded),&got,nullptr)&&got==sizeof(loaded));
 CloseHandle(file);assert(DeleteFileW(autoFile));
 assert(!std::memcmp(&loaded,&src,sizeof(loaded)));
}
