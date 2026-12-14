"""Exercise the actual capture method with deterministic slot and D3D substitutes.

This tests admission control and callback placement, not Vulkan completion.
"""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
header = (root / 'tools/host_extension/fsr_f7_async_gpu_capture.h').read_text()
method = header[header.index(' template<class AdmittedRegion>'):
                header.index(' // Match the independent, immediately preceding F7 camera')]
host = (root / 'tools/host_extension/host.cpp').read_text()
start = host.index('     const auto status=s->f7AsyncGpu->capture(')
end = host.index('     // The by-value producer', start)
callback_site = host[start:end]
assert callback_site.index('->capture(') < callback_site.index('reserve(')
preamble = r"""
#include <array>
#include <cassert>
#include <cstdint>
#include <new>
#include <stdexcept>
using namespace std;
struct D3DSURFACE_DESC { unsigned Width=64, Height=64, MultiSampleType=0; };
struct IDirect3DSurface9 {
 int GetDesc(D3DSURFACE_DESC* d) { *d={}; return 0; }
};
struct IDirect3DDevice9 {
 IDirect3DSurface9 a,b;
 bool fail=false;
 int GetRenderTarget(int,IDirect3DSurface9** out){ *out=&a; return fail?-1:0; }
 int GetDepthStencilSurface(IDirect3DSurface9** out){ *out=&b; return 0; }
};
#define SUCCEEDED(x) ((x)>=0)
#define D3DMULTISAMPLE_NONE 0
namespace ldgf_depth {
template<class T> struct Ref { T* p=nullptr; T** put(){return &p;} };
inline void require(bool b,const char* s){if(!b) throw runtime_error(s);}
}
namespace ldgf_fsr_snapshot {
struct Snapshot {
 bool nativeMatches(void*){return true;}
 bool gpuPending(){return false;}
 bool asyncPoisoned(){return false;}
 void requestC16(int*){}
 void beginAsync(void*,void*,void*,unsigned,unsigned){}
};
}
struct Capture {
 enum class Result { Refused, AlreadyPending, Dropped, Quarantined, Captured };
 enum class Stage { Free, CopyPending, AwaitPresent };
 struct Slot {
  Stage stage=Stage::Free;
  ldgf_fsr_snapshot::Snapshot* owner=nullptr;
  array<uint64_t,8> receipt{};
 };
 static constexpr uint32_t Slots=3;
 uint32_t waitingSlot_=UINT32_MAX,currentGeneration_=0;
 bool disabled_=false;
 struct Counts { unsigned refused=0, attempts=0, dropped=0, reused=0, submitted=0; } counts_;
 array<Slot,Slots> entries_{};
 void quarantine(Slot&){}
 ~Capture(){for(auto& s:entries_) delete s.owner;}
"""
test = r"""
};
int main(){
 using R=Capture::Result;
 Capture c;
 IDirect3DDevice9 d;
 unsigned requests=0;
 int row=0;
 auto claim=[&]() { ++requests; return &row; };
 c.waitingSlot_=0;
 assert(c.capture(&d,2,30,7,4,64,64,claim)==R::AlreadyPending && requests==0);
 c.waitingSlot_=UINT32_MAX;
 for(auto& s:c.entries_)s.stage=Capture::Stage::AwaitPresent;
 assert(c.capture(&d,2,31,7,5,64,64,claim)==R::Dropped && requests==0);
 c.entries_[0].stage=Capture::Stage::Free;
 assert(c.capture(&d,2,32,7,6,63,64,claim)==R::Refused && requests==0);
 assert(c.capture(&d,2,33,7,7,64,64,claim)==R::Captured && requests==1);
 assert(c.capture(&d,2,34,7,8,64,64,claim)==R::AlreadyPending && requests==1);
 Capture missing;
 d.fail=true;
 assert(missing.capture(&d,2,30,7,4,64,64,claim)==R::Refused && requests==1);
}
"""
with tempfile.TemporaryDirectory() as temp:
    p = Path(temp)
    cpp, exe = p / 'admission.cpp', p / 'admission'
    cpp.write_text(preamble + method + test)
    subprocess.run(['c++', '-std=c++17', '-fsanitize=undefined', '-Wall', '-Wextra',
                    str(cpp), '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
print('PASS busy slot, full ring, invalid/missing surface, then admitted frame')
