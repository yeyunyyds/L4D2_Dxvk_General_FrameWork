// SPDX-License-Identifier: MIT
#include "../../../integration/host_extension/c18_launch.h"
#include <d3d9.h>
#include "../../host_extension/c16_mailbox.h"
#include "../../host_extension/c19_tile.h"
#include <cstdlib>
int main(int argc,char**){
 const bool child=argc>1;
 auto mod=GetModuleHandleW(nullptr);
 bool ok=ldgf_c18::begin(stdout,mod,child?"host":"f7");
 if(child){
  ldgf_c16::Page p{};p.present=1;
  for(unsigned i=0;i<2;++i){
   auto& r=p.rows[i];r.width=16;r.height=20;r.format=i?44:97;r.completeUid=42;
   ldgf_c19::emit(stdout,&p,i);
   r.ready=1;p.present=-1;ldgf_c19::emit(stdout,&p,i);
   p.present=1;r.bytes[0]=171;ldgf_c19::emit(stdout,&p,i);ldgf_c19::emit(stdout,&p,i);
  }
  return 0;
 }
 const auto c=ldgf_c18::f7CaptureConfig(mod);
 if(!ok||!c.steamMarker||!c.continuous||!c.preHudRequested)return 1;
 STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
 wchar_t cmd[]=L"check.exe host";
 if(!CreateProcessW(nullptr,cmd,nullptr,nullptr,TRUE,0,nullptr,nullptr,&si,&pi))return 2;
 return WaitForSingleObject(pi.hProcess,10000)==WAIT_OBJECT_0?0:3;
}
