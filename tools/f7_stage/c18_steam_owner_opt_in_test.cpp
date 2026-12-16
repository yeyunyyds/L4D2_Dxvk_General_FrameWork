// SPDX-License-Identifier: MIT
#include "c18_launch.h"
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
 std::fclose(log);
 DeleteFileW(path.c_str()); // disposable native fixture only
 std::puts("PASS opt-in for Steam F7 only, missing/invalid marker and environment precedence");
}
