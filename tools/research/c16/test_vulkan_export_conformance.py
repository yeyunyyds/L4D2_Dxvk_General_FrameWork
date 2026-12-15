"""Real Vulkan ROI readback -> synthetic ABI page -> original exporter -> C16 audit.

The test uses synthetic textures and frame IDs. No live Host, DXVK or game
Present is authenticated. Pass the pinned Vulkan proof checkout as argv[1].
"""
import ast
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

from export import BASE, HEADER, export
from result_gate import classify
from test_export import page

source_root = Path(__file__).resolve().parents[3]
pinned = Path(sys.argv[1])

def real_copy(root):
    src = (root/'tools/host_extension/fsr_gpu_snapshot.h').read_text()
    return src[src.index(' void barrier('):src.index(' void restore(Source')]

body = real_copy(source_root)
assert body == real_copy(pinned), 'copy code must match the validated Vulkan implementation'
spec = ast.parse((pinned/'tests/test_c16_vulkan_roi.py').read_text())
literals = {n.targets[0].id: ast.literal_eval(n.value)
            for n in spec.body if isinstance(n,ast.Assign) and isinstance(n.targets[0],ast.Name)
            and n.targets[0].id in ('harness','tests')}

def replace_once(text, old, replacement):
    assert text.count(old)==1, old
    return text.replace(old, replacement)

cases = replace_once(literals['tests'], '4,64,68,on', '4,67,65,on')
cases = replace_once(cases,
    'auto byte=[](unsigned x,unsigned y,unsigned c){return uint8_t(x*13+y*19+c*23);};',
    '''auto byte=[stride](unsigned x,unsigned y,unsigned c){
     if(stride==8){
      // Finite positive FP16, a distinct raw lane pattern at each pixel.
      const unsigned value=0x3800u+((x*13+y*19+(c/2)*23)&1023u);
      return uint8_t(value>>((c%2)*8));
     }
     return uint8_t(x*13+y*19+c*23);
    };''')
cases = replace_once(cases, '  vkUnmapMemory(dev,output.mem);\n  for(Buffer',
    '''  if(on){
   std::ofstream f(stride==8?"hdr.roi":"final.roi",std::ios::binary);
   f.write(static_cast<const char*>(ptr),64*stride);
   if(!f)throw std::runtime_error("fixture output failed");
  }
  vkUnmapMemory(dev,output.mem);
  for(Buffer''')

def pixel(x,y,stride):
    if stride==8:
        words=tuple(0x3800+((x*13+y*19+c*23)&1023) for c in range(4))
        return struct.unpack('<4e',struct.pack('<4H',*words))
    return tuple(((x*13+y*19+c*23)&255)/255 for c in (2,1,0,3))

with tempfile.TemporaryDirectory() as temp:
    dst=Path(temp)
    cpp,exe=dst/'roi.cpp',dst/'roi'
    cpp.write_text('#include <fstream>\n'+literals['harness']+body+cases)
    subprocess.run(['c++','-std=c++17',str(cpp),'-lvulkan','-o',str(exe)],check=True)
    r=subprocess.run([str(exe)],cwd=dst,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True)
    print(r.stdout,end='')
    r.check_returncode()
    assert 'validation error' not in r.stdout.lower() and 'SYNC-HAZARD' not in r.stdout
    data=page()
    for i,(fmt,name,size) in enumerate(((97,'hdr.roi',512),(44,'final.roi',256))):
        raw=(dst/name).read_bytes()
        assert len(raw)==size
        off=HEADER.size+i*552
        struct.pack_into('<10I',data,off,1,67,65,fmt,32+i,0,0,67,65,1)
        data[off+40:off+40+size]=raw
    capture=dst/'capture'
    export(data,capture,BASE,'vulkan-odd-fixture','synthetic')
    result=classify(capture/'manifest.jsonl')
    assert (result['verdict'], result['verified_blobs']) == ('synthetic-pair',2)
    assert result['details']['space']=='comparable' and result['details']['encoding']=='bytes-only'
    for stage,stride in (('f7_hdr',8),('final',4)):
        decoded=result['details']['stages'][stage]
        assert decoded['first_rgba']==pixel(29,28,stride)
        assert decoded['last_rgba']==pixel(36,35,stride)
        assert decoded['count']==64 and decoded['transfer']=='unknown'
    print('PASS: Vulkan FP16/BGRA readback through C16 export and audit, synthetic only')
