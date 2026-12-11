// SPDX-License-Identifier: MIT
#include "../integration/host_extension/f7_camera_witness.h"
#include <cassert>
#include <limits>
int main(){
 using namespace ldgf_bridge;
 F7EngineCameraWitness w{};
 w.epoch=1;w.width=1920;w.height=1200;w.thread=123;w.serial=46;
 F7EngineCameraWitness parsed{};
 assert(f7Camera(&w,sizeof(w),parsed));
 assert(parsed.status==F7EngineCameraUnavailable);
 w.status=F7EngineCameraReady;
 assert(!f7Camera(&w,sizeof(w),parsed));
 w.worldToScreen[0]=1;w.worldToView[0]=1;
 assert(f7Camera(&w,sizeof(w),parsed));
 assert(parsed.serial==46&&parsed.worldToView[0]==1);
 assert(!f7Camera(&w,sizeof(w)-4,parsed));
 w.worldToView[1]=std::numeric_limits<float>::quiet_NaN();
 assert(!f7Camera(&w,sizeof(w),parsed));
 w.worldToView[1]=0;
 w.version=999;
 assert(!f7Camera(&w,sizeof(w),parsed));
 w.version=F7EngineCameraVersion;
 w.status=F7EngineCameraUnavailable;
 assert(!f7Camera(&w,sizeof(w),parsed));
 w.worldToView[0]=0;w.worldToScreen[0]=0;
 assert(f7Camera(&w,sizeof(w),parsed));
}
