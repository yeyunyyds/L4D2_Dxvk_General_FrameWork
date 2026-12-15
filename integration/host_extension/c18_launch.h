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
inline char launch[33]{};
inline bool begin(FILE* log,HMODULE module,const char* role){
 char id[34]{};
 if(GetEnvironmentVariableA("LDGF_C18_LAUNCH",id,sizeof(id))!=32)return false;
 for(unsigned i=0;i<32;++i)
  if(!(id[i]>='0'&&id[i]<='9')&&!(id[i]>='a'&&id[i]<='f'))return false;
 std::array<unsigned char,32> hash{};
 char hex[65]="unknown";
 if(moduleDigest(module,hash))for(unsigned i=0;i<32;++i)sprintf_s(hex+2*i,65-2*i,"%02x",hash[i]);
 FILETIME ct{},et{},kt{},ut{};
 const bool timed=GetProcessTimes(GetCurrentProcess(),&ct,&et,&kt,&ut)!=0;
 ULARGE_INTEGER stamp{};if(timed){stamp.HighPart=ct.dwHighDateTime;stamp.LowPart=ct.dwLowDateTime;}
 memcpy(launch,id,33);
 std::fprintf(log,"LDGF_C18_START role=%s launch=%s pid=%lu created_ft=%llu module_sha256=%s\n",
              role,launch,GetCurrentProcessId(),stamp.QuadPart,hex);
 std::fflush(log);return true;
}
}
