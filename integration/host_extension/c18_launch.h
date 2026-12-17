// SPDX-License-Identifier: MIT
#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <array>
#include <atomic>
#include <cstring>
#include <cstdio>
#pragma comment(lib,"bcrypt.lib")
namespace ldgf_c18 {
inline bool moduleDigest(HMODULE module,std::array<unsigned char,32>& digest) noexcept {
 wchar_t path[32768]{};
 const auto length=GetModuleFileNameW(module,path,32768);
 if(!length||length>=32768)return false;
 HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,
                         OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(file==INVALID_HANDLE_VALUE)return false;
 BCRYPT_ALG_HANDLE alg=nullptr;
 BCRYPT_HASH_HANDLE hash=nullptr;

 bool ok=BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)==0;
 if(ok)ok=BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0)==0;
 unsigned char buffer[16384];DWORD read=0;
 if(ok)for(;;) {
  if(!ReadFile(file,buffer,sizeof(buffer),&read,nullptr)){ok=false;break;}
  if(!read)break;
  if(BCryptHashData(hash,buffer,read,0)!=0){ok=false;break;}
 }
 if(ok)ok=BCryptFinishHash(hash,digest.data(),ULONG(digest.size()),0)==0;
 if(hash)BCryptDestroyHash(hash);
 if(alg)BCryptCloseAlgorithmProvider(alg,0);
 CloseHandle(file);
 if(!ok)return false;
 return true;
}
// Read an explicit marker beside F7; a missing/invalid marker leaves normal
// Steam launch unchanged, and Host never opts into this process-local scope.
template<std::size_t N,std::size_t M>
inline bool adjacentOptIn(HMODULE module,const wchar_t (&filename)[N],
                         const char (&token)[M]) noexcept {
 static_assert(M>1&&M+1<40);
 wchar_t path[32768]{};
 DWORD n=GetModuleFileNameW(module,path,32768);
 if(!n||n>=32768)return false;
 while(n&&path[n-1]!=L'\\'&&path[n-1]!=L'/')--n;
 if(!n||n+sizeof(filename)/sizeof(wchar_t)>32768)return false;
 std::memcpy(path+n,filename,sizeof(filename));
 const auto file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,
      OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
 if(file==INVALID_HANDLE_VALUE)return false;
 char contents[40]{};
 DWORD got=0;
 const bool read=ReadFile(file,contents,sizeof(contents),&got,nullptr)!=0;
 CloseHandle(file);
 constexpr size_t len=M-1;
 return read&&(got==len+1||got==len+2)&&!std::memcmp(contents,token,len)&&
   contents[got-1]=='\n'&&(got==len+1||contents[len]=='\r');
}
inline bool steamOwnerOptIn(HMODULE module) noexcept {
 return adjacentOptIn(module,L"LDGF-C18-STEAM-OWNER.enable","C18_STEAM_F7_ONLY");
}
struct CaptureConfig {
 bool continuous, preHudRequested, steamMarker;
};
inline CaptureConfig f7CaptureConfig(HMODULE module) noexcept {
 wchar_t continuous[4]{},prehud[4]{};
 SetLastError(ERROR_SUCCESS);
 const auto cn=GetEnvironmentVariableW(L"LDGF_F7_CONTINUOUS",continuous,4);
 const bool cMissing=!cn&&GetLastError()==ERROR_ENVVAR_NOT_FOUND;
 SetLastError(ERROR_SUCCESS);
 const auto pn=GetEnvironmentVariableW(L"LDGF_F7_PREHUD",prehud,4);
 const bool pMissing=!pn&&GetLastError()==ERROR_ENVVAR_NOT_FOUND;
 // Either explicit environment setting, including 0 or an invalid value,
 // owns this pair. Never silently combine a partial override with a marker.
 if(cMissing&&pMissing&&adjacentOptIn(module,L"LDGF-C18-STEAM-PIXEL.enable",
                                    "C18_STEAM_PIXEL_TEST"))
  return {true,true,true};
 return {cn==1&&continuous[0]==L'1',pn==1&&prehud[0]==L'1',false};
}
inline char launch[33]{};
inline bool begin(FILE* log,HMODULE module,const char* role,bool allowSteamOwner=false){
 char id[34]{};
 SetLastError(ERROR_SUCCESS);
 const auto len=GetEnvironmentVariableA("LDGF_C18_LAUNCH",id,sizeof(id));
 bool local=false;
 if(len!=32){
  if(len||GetLastError()!=ERROR_ENVVAR_NOT_FOUND||!allowSteamOwner||
     std::strcmp(role,"f7")||!steamOwnerOptIn(module))return false;
  std::array<unsigned char,16> nonce{};
  if(BCryptGenRandom(nullptr,nonce.data(),ULONG(nonce.size()),BCRYPT_USE_SYSTEM_PREFERRED_RNG)!=0)
   return false;
  for(unsigned i=0;i<16;++i)sprintf_s(id+2*i,sizeof(id)-2*i,"%02x",nonce[i]);
  local=true;
 }
 for(unsigned i=0;i<32;++i)
  if(!(id[i]>='0'&&id[i]<='9')&&!(id[i]>='a'&&id[i]<='f'))return false;
 std::array<unsigned char,32> hash{};
 char hex[65]="unknown";
 if(moduleDigest(module,hash))for(unsigned i=0;i<32;++i)sprintf_s(hex+2*i,65-2*i,"%02x",hash[i]);
 FILETIME ct{},et{},kt{},ut{};
 const bool timed=GetProcessTimes(GetCurrentProcess(),&ct,&et,&kt,&ut)!=0;
 ULARGE_INTEGER stamp{};if(timed){stamp.HighPart=ct.dwHighDateTime;stamp.LowPart=ct.dwLowDateTime;}
 memcpy(launch,id,33);
 std::fprintf(log,"LDGF_C18_START role=%s launch=%s pid=%lu created_ft=%llu module_sha256=%s launch_scope=%s\n",
              role,launch,GetCurrentProcessId(),stamp.QuadPart,hex,local?"steam_f7_only":"shared_env");
 std::fflush(log);return true;
}
}
