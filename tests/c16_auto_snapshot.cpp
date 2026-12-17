// SPDX-License-Identifier: MIT
#include <d3d9.h>
#include <cassert>
#include <cstring>
#include "../tools/host_extension/c16_auto_snapshot.h"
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
}
