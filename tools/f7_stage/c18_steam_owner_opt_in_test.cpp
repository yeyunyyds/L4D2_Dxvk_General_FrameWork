// SPDX-License-Identifier: MIT
#include "c18_launch.h"
#include "live_log.h"
#include "c18_draw_census.h"
#include <cstdio>
#include <cstring>
#include <string>

int main(){
 wchar_t exe[32768]{};
 HMODULE self=GetModuleHandleW(nullptr);
 const auto n=GetModuleFileNameW(self,exe,32768);
 if(!n||n>=32768)return 1;
 std::wstring path(exe,n);
 path.resize(path.find_last_of(L"\\/")+1);
 path+=L"LDGF-C18-STEAM-OWNER.enable";
 SetEnvironmentVariableA("LDGF_C18_LAUNCH",nullptr);
 FILE* log=nullptr;
 if(tmpfile_s(&log)||!log)return 2;
 if(ldgf_c18::begin(log,self,"f7",true))return 3;
 FILE* marker=nullptr;
 if(_wfopen_s(&marker,path.c_str(),L"wb")||!marker)return 4;
 std::fputs("wrong\n",marker);std::fclose(marker);
 if(ldgf_c18::begin(log,self,"f7",true))return 5;
 if(_wfopen_s(&marker,path.c_str(),L"wb")||!marker)return 6;
 std::fputs("C18_STEAM_F7_ONLY\n",marker);std::fclose(marker);
 if(ldgf_c18::begin(log,self,"host",true)||ldgf_c18::begin(log,self,"f7",false))return 7;
 if(!ldgf_c18::begin(log,self,"f7",true)||std::strlen(ldgf_c18::launch)!=32)return 8;
 SetEnvironmentVariableA("LDGF_C18_LAUNCH","aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
 if(!ldgf_c18::begin(log,self,"f7",true)||std::strcmp(ldgf_c18::launch,"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"))return 9;
 std::rewind(log);char line[512]{};
 if(!std::fgets(line,sizeof(line),log)||!std::strstr(line,"launch_scope=steam_f7_only"))return 10;
 if(!std::fgets(line,sizeof(line),log)||!std::strstr(line,"launch_scope=shared_env"))return 11;
 SetEnvironmentVariableW(L"LDGF_F7_CONTINUOUS",nullptr);
 SetEnvironmentVariableW(L"LDGF_F7_PREHUD",nullptr);
 auto check=[&](bool c,bool p,bool src) {
  const auto actual=ldgf_c18::f7CaptureConfig(self);
  return actual.continuous==c&&actual.preHudRequested==p&&actual.steamMarker==src;
 };
 std::wstring pixel(exe,n);
 pixel.resize(pixel.find_last_of(L"\\/")+1);
 pixel+=L"LDGF-C18-STEAM-PIXEL.enable";
 auto writePixel=[&](const char* contents) {
  FILE* out=nullptr;
  if(_wfopen_s(&out,pixel.c_str(),L"wb")||!out)return false;
  const bool written=std::fputs(contents,out)>=0;
  return std::fclose(out)==0&&written;
 };
 if(!check(false,false,false))return 12; // owner marker alone is not pixel opt-in
 if(!writePixel("C18_STEAM_F7_ONLY\n")||!check(false,false,false))return 13;
 if(!writePixel("C18_STEAM_PIXEL_TEST\nextra")||!check(false,false,false))return 14;
 if(!writePixel("C18_STEAM_PIXEL_TEST\r\n")||!check(true,true,true))return 15;
 if(!writePixel("C18_STEAM_PIXEL_TEST\n")||!check(true,true,true))return 16;
 SetEnvironmentVariableW(L"LDGF_F7_CONTINUOUS",L"0");
 if(!check(false,false,false))return 17;
 SetEnvironmentVariableW(L"LDGF_F7_CONTINUOUS",L"1");
 if(!check(true,false,false))return 18;
 SetEnvironmentVariableW(L"LDGF_F7_PREHUD",L"1");
 if(!check(true,true,false))return 19;
 SetEnvironmentVariableW(L"LDGF_F7_CONTINUOUS",nullptr);
 if(!check(false,true,false))return 20;
 SetEnvironmentVariableW(L"LDGF_F7_PREHUD",L"nonsense");
 if(!check(false,false,false))return 21;
 DeleteFileW(pixel.c_str());
 std::fclose(log);
 DeleteFileW(path.c_str()); // disposable native fixture only
 std::wstring live(exe,n);
 live.resize(live.find_last_of(L"\\/")+1);
 live+=L"c18-native-live-log.tmp";
 FILE* stream=nullptr;
 if(_wfopen_s(&stream,live.c_str(),L"w")||!stream)return 22;
 auto reader=[&]{
  return CreateFileW(live.c_str(),GENERIC_READ,
    FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,
    OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 };
 const auto denied=reader();
 if(denied!=INVALID_HANDLE_VALUE){CloseHandle(denied);return 23;}
 if(GetLastError()!=ERROR_SHARING_VIOLATION)return 24;
 std::fclose(stream);
 stream=ldgf_live_log::open(live.c_str());
 if(!stream)return 25;
 if(std::fputs("first receipt",stream)<0||std::fflush(stream))return 26;
 const auto rd=reader();
 if(rd==INVALID_HANDLE_VALUE)return 27;
 char buf[64]{};DWORD got=0;
 const bool readable=ReadFile(rd,buf,sizeof(buf),&got,nullptr)!=0;
 CloseHandle(rd);
 if(!readable||got!=13||std::memcmp(buf,"first receipt",13))return 28;
 const auto second=CreateFileW(live.c_str(),GENERIC_WRITE,
    FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,
    OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(second!=INVALID_HANDLE_VALUE){CloseHandle(second);return 29;}
 if(GetLastError()!=ERROR_SHARING_VIOLATION)return 30;
 std::fclose(stream);
 DeleteFileW(live.c_str());
 ldgf_f7_draw::Census census;
 using V=ldgf_f7_draw::Verdict;
 if(census.record(V::wrong_thread,false)!=V::wrong_thread||
    census.read(static_cast<std::size_t>(V::wrong_thread)))return 31;
 census.record(V::depth_enabled,true);
 census.record(V::candidate,true);
 census.record(V::depth_enabled,true);
 if(census.read(static_cast<std::size_t>(V::depth_enabled))!=2||
    census.read(static_cast<std::size_t>(V::candidate))!=1)return 32;
 std::puts("PASS opt-in for Steam F7 only, missing/invalid marker and environment precedence");
}
