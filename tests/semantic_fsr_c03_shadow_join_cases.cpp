// SPDX-License-Identifier: MIT
#if defined(NDEBUG)
#undef NDEBUG
#endif
#include "../tools/host_extension/fsr_c03_shadow_join_contract.h"
#include <cassert>
using namespace ldgf_c03_shadow_join;
int main(){
 Frame shadow{3,4,128,96,21,100,102,109,70005,true,true};
 Frame scene=shadow;
 Native black{11,12,13,1,128,96,37,21,22,true,true};
 Native original{11,12,13,1,128,96,37,23,24,true,true};
 assert(assess(shadow,scene,black,original)==
        Decision::PrivateUnverifiedThreeImagesOnly);
 auto a=shadow;a.serial=70006;
 assert(assess(a,scene,black,original)==Decision::WrongSerial);
 a=shadow;a.stageUid=99;
 assert(assess(a,scene,black,original)==Decision::WrongUidWindow);
 a=shadow;a.candidateUid=110;
 assert(assess(a,scene,black,original)==Decision::WrongUidWindow);
 a=shadow;a.presentUid=100;
 assert(assess(a,scene,black,original)==Decision::WrongUidWindow);
 a=shadow;a.originalPresentOk=false;
 assert(assess(a,scene,black,original)==Decision::MissingSource);
 a=shadow;a.realD3D9Copy=false;
 assert(assess(a,scene,black,original)==Decision::MissingSource);
 a=shadow;a.width++;
 assert(assess(a,scene,black,original)==Decision::ExtentOrFormatMismatch);
 a=shadow;a.format++;
 assert(assess(a,scene,black,original)==Decision::ExtentOrFormatMismatch);
 auto c=scene;c.stageUid=0;
 assert(assess(shadow,c,black,original)==Decision::WrongUidWindow);
 c=scene;c.candidateUid=scene.stageUid;
 assert(assess(shadow,c,black,original)==Decision::WrongUidWindow);
 c=scene;c.epoch++;
 assert(assess(shadow,c,black,original)==Decision::WrongSerial);
 auto n=black;n.queue++;
 assert(assess(shadow,scene,n,original)==Decision::NativeDeviceMismatch);
 n=black;n.family++;
 assert(assess(shadow,scene,n,original)==Decision::NativeDeviceMismatch);
 n=black;n.format++;
 assert(assess(shadow,scene,n,original)==Decision::ExtentOrFormatMismatch);
 n=black;n.firstImage=23;
 assert(assess(shadow,scene,n,original)==Decision::AliasedImages);
 n=black;n.secondImage=24;
 assert(assess(shadow,scene,n,original)==Decision::AliasedImages);
 n=black;n.firstImage=24;
 assert(assess(shadow,scene,n,original)==Decision::AliasedImages);
 n=black;n.firstImage=0;
 assert(assess(shadow,scene,n,original)==Decision::AliasedImages);
 n=black;n.bothGpuFencesComplete=false;
 assert(assess(shadow,scene,n,original)==Decision::UnfencedSources);
 n=black;n.privateOwnersPinned=false;
 assert(assess(shadow,scene,n,original)==Decision::UnfencedSources);
 c=scene;c.serial=0;
 assert(assess(shadow,c,black,original)==Decision::MissingSource);
 c=scene;c.originalPresentOk=false;
 assert(assess(shadow,c,black,original)==Decision::MissingSource);
 auto badNative=original;badNative.secondImage=badNative.firstImage;
 assert(assess(shadow,scene,black,badNative)==Decision::AliasedImages);
 badNative=original;badNative.bothGpuFencesComplete=false;
 assert(assess(shadow,scene,black,badNative)==Decision::UnfencedSources);
 badNative=original;badNative.width++;
 assert(assess(shadow,scene,black,badNative)==Decision::ExtentOrFormatMismatch);
 return 0;
}
