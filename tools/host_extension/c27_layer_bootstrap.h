// SPDX-License-Identifier: MIT
#pragma once
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>
namespace c27_boot {
// Called only by the x64 Host V1 query, outside DllMain. Process-local,
// explicit opt-in. Never install a global manifest or touch user settings.
inline bool present(const wchar_t* key)noexcept{
 SetLastError(ERROR_SUCCESS);
 return GetEnvironmentVariableW(key,nullptr,0)!=0||GetLastError()!=ERROR_ENVVAR_NOT_FOUND;
}
inline bool regular(const std::wstring& path)noexcept{
 DWORD a=GetFileAttributesW(path.c_str());
 return a!=INVALID_FILE_ATTRIBUTES&&!(a&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT));
}
inline const char* prepare(HMODULE module,bool requested,bool eligible)noexcept{
 if(!requested)return "off";
 if(!eligible)return "incomplete";
 if(GetModuleHandleW(L"vulkan-1.dll")||GetModuleHandleW(L"AsteriaFrameGenerationLayer64.dll"))
  return "late";
 const wchar_t* keys[]={L"VK_ADD_LAYER_PATH",L"ASTERIA_FG_NATIVE_READY_WAITS",
                        L"ASTERIA_FG_ENABLE",L"VK_INSTANCE_LAYERS"};
 for(auto key:keys)if(present(key))return "conflict";
 if(present(L"VK_LAYER_PATH")||present(L"VK_LOADER_LAYERS_ENABLE")||
    present(L"VK_LOADER_LAYERS_DISABLE")||present(L"VK_LOADER_LAYERS_ALLOW"))return "conflict";
 try{
  wchar_t path[32768]{};
  DWORD n=GetModuleFileNameW(module,path,32768);
  if(!n||n>=32768)return "path";
  std::wstring dir(path,n);
  auto at=dir.find_last_of(L"\\/");
  if(at==std::wstring::npos||dir.find(L';')!=std::wstring::npos)return "path";
  dir.resize(at+1);dir+=L"C27Layer";
  DWORD attr=GetFileAttributesW(dir.c_str());
  const auto json=dir+L"\\c27.json";
  if(attr==INVALID_FILE_ATTRIBUTES||!(attr&FILE_ATTRIBUTE_DIRECTORY)||(attr&FILE_ATTRIBUTE_REPARSE_POINT)||
     !regular(json)||!regular(dir+L"\\AsteriaFrameGenerationLayer64.dll"))return "missing";
  constexpr char expected[]=R"LDGF({"file_format_version":"1.0.0","layer":{"name":"VK_LAYER_Asteria_FrameGeneration","type":"GLOBAL","library_path":".\\AsteriaFrameGenerationLayer64.dll","api_version":"1.3.0","implementation_version":"1","description":"C27 isolated"}})LDGF";
  FILE* in=nullptr;
  if(_wfopen_s(&in,json.c_str(),L"rb")||!in)return "missing";
  char buf[sizeof(expected)]{};
  const auto size=std::fread(buf,1,sizeof(buf),in);
  const bool valid=!std::ferror(in)&&size==sizeof(expected)-1&&!std::memcmp(buf,expected,size);
  std::fclose(in);
  if(!valid)return "manifest";
  const wchar_t* values[]={dir.c_str(),L"1",L"1",L"VK_LAYER_Asteria_FrameGeneration"};
  for(unsigned i=0;i<4;++i){
   if(!SetEnvironmentVariableW(keys[i],values[i])){
    while(i) {--i;SetEnvironmentVariableW(keys[i],nullptr);}
    return "environment_error";
   }
  }
  return "requested";
 }catch(...){return "path";}
}
}
