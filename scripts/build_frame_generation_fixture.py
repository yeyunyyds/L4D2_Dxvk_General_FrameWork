"""Build the exact FG runtime with actual Present/backbuffer pixel checks."""
import json
import os
from pathlib import Path
import subprocess
import hashlib
from prepare_research import ROOT
out=ROOT/'.research/fg-fixture';out.mkdir(parents=True,exist_ok=True)
s=(ROOT/'tools/dxvk_host_capture.cpp').read_text().replace('#include "dxvk_capture_shared.h"','#include "dxvk_capture_shared.h"\n#include "frame_generation.h"')
a=s.index('void draw(');b=s.index('void run(const Options& args)');s=s[:a]+s[b:]
s=s.replace('LARGE_INTEGER frequency{}, start{}, stop{};', 'LARGE_INTEGER frequency{}, start{};').replace('    uint32_t background = D3DCOLOR_XRGB(16 + frame % 100, 32, 192);\n','')
pos=s.index('void run(const Options& args)');s=s[:pos]+'#include "frame_generation_scene.h"\n\n'+s[pos:]
s=s.replace('      hr(device->Reset(&params), "Reset");','      fgFixtureReset();\n      ldb_fg::beforeReset(device.get());\n      const HRESULT resetResult=device->Reset(&params);\n      ldb_fg::reset(device.get(),++fgFixtureUid,resetResult);\n      hr(resetResult,"Reset");')
a=s.index('    draw(device.get(), frame,');b=s.index('\n  }\n  capture.reset();',a)
s=s[:a]+r'''    if(ldb_fg::readEnv(L"LDB_FG_FIXTURE_CAPTURE_CLOCK")==L"1" && (frame==2||frame==7||frame==10)) Sleep(frame==7?21000:2300);
    fgFixtureScene(device.get(),frame,params.BackBufferWidth,params.BackBufferHeight);
    uint32_t calls=0;
    bool special=ldb_fg::readEnv(L"LDB_FG_FIXTURE_CASE")==L"partial" || ldb_fg::readEnv(L"LDB_FG_FIXTURE_CASE")==L"failure";
    bool quality=ldb_fg::readEnv(L"LDB_FG_FIXTURE_CASE")==L"quality" || ldb_fg::readEnv(L"LDB_FG_FIXTURE_CASE")==L"mask_contamination";
    bool failure=ldb_fg::readEnv(L"LDB_FG_FIXTURE_CASE")==L"failure";
    bool generatedExpected=ldb_fg::readEnv(L"LDB_FG_FIXTURE_EXPECT_NO_FSR")!=L"1" && (ldb_fg::readEnv(L"LDB_FG_FIXTURE_CASE")!=L"thin_effect" || dxvk_capture::ResidentFg::wantsFsr()) && ldb_fg::config().enabled && frame!=0 && int(frame)!=args.resetFrame && !((special||quality)&&(frame==2||frame==3)) && !(dxvk_capture::ResidentFg::wantsFsr() && quality && frame==4);
    Com<IDirect3DSwapChain9> chain;
    if(frame%2)hr(device->GetSwapChain(0,chain.put()),"FG fixture swapchain");
    HRESULT result=ldb_fg::present(device.get(),++fgFixtureUid,[&](){
      bool generated=generatedExpected&&(ldb_fg::config().generatedOnly||calls==0);
      fgFixtureCheck(device.get(),frame,params.BackBufferWidth,params.BackBufferHeight,generated,calls++);
      if(failure && frame==2)return D3DERR_INVALIDCALL;
      return chain.get()?chain->Present(nullptr,nullptr,nullptr,nullptr,0):device->Present(nullptr,nullptr,nullptr,nullptr);
    },special&&frame==2,chain.get());
    if(failure&&frame==2){if(result!=D3DERR_INVALIDCALL)throw std::runtime_error("Original failure HRESULT changed");std::cout<<"{\"event\":\"fixture_failure\",\"hresult_preserved\":true}\n";}else hr(result,"FG fixture Present");
    const uint32_t expectedCalls=generatedExpected&&!ldb_fg::config().generatedOnly?2u:1u;
    if(calls!=expectedCalls)throw std::runtime_error("Expected generated Present did not execute");
'''+s[b:]
s=s.replace('  capture.reset();\n  std::cout << "{\\"event\\":\\"completed\\",','  capture.reset();\n  fgFixtureReset();\n  ldb_fg::destroy(device.get());\n  std::cout << "{\\"event\\":\\"completed\\",')
p=out/'frame_generation_fixture.cpp';p.write_text(s)
compiler=Path(os.environ.get('LDGF_FIXTURE_COMPILER',str(ROOT/'.research/windows-tools/root/usr/bin/x86_64-w64-mingw32-g++-posix')));env=os.environ.copy();env['PATH']=str(compiler.parent)+os.pathsep+env.get('PATH','');exe=out/(os.environ.get('LDGF_FIXTURE_EXE','frame_generation_fixture.exe'))
if exe.name!=os.environ.get('LDGF_FIXTURE_EXE','frame_generation_fixture.exe') or exe.suffix!='.exe':
 raise ValueError('Invalid fixture executable name')
source_shader=os.environ.get('LDGF_FIXTURE_SOURCE_SHADER')=='1'
extra_includes=[Path(p).resolve(strict=True) for p in os.environ.get('LDGF_FIXTURE_INCLUDES','').split(os.pathsep) if p]
if source_shader:
 for name in ('semantic_generate_spirv.h','dxvk_interop.h','vulkan/vulkan.h'):
  if not any((p/name).is_file() for p in extra_includes+[ROOT/'.research/bin',ROOT/'.research/sources/vulkan_headers/include']):
   raise RuntimeError(f'Source fixture missing generated/dependency header: {name}')
cmd=[str(compiler),'-std=c++17','-O2','-Wall','-Wextra','-Werror','-Wno-cast-function-type','-static','-municode',*[f'-I{p}' for p in [ROOT/'tools',ROOT/'integration/ldb',ROOT/'tests',ROOT/'integration/fg',ROOT/'.research/bin',ROOT/'.research/sources/vulkan_headers/include',*extra_includes]],str(p),'-luser32','-luuid','-o',str(exe)]
if source_shader: cmd.insert(1,'-DLDGF_RESIDENT_SOURCE_SHADER=1')
subprocess.run(cmd,check=True,env=env)
fsr=ROOT/'.research/fsr-backend/windows/LDBFsrBackend64.dll'
if fsr.exists():
 import shutil
 shutil.copyfile(fsr,out/fsr.name)
(out/(exe.stem+'.build.json')).write_text(json.dumps({'exe_sha256':hashlib.sha256(exe.read_bytes()).hexdigest(),'command':cmd,'actual_game':'unrun'},indent=2)+'\n');print(exe)
