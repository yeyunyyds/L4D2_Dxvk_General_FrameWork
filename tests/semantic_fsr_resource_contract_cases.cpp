// SPDX-License-Identifier: MIT
#include "../tools/ldgf_fsr_trial_resources.h"
#include <cassert>
#include <cstdint>
#include <cstring>
#include <limits>
using namespace ldgf_fsr_trial;
static VkImage handle(uint64_t key){
  static_assert(sizeof(VkImage)<=sizeof(key),"unexpected image handle");
  VkImage image{};
  std::memcpy(&image,&key,sizeof(image));
  return image;
}
static LdbFsrFrame valid(){
  LdbFsrFrame f{};
  f.width=1280;f.height=720;f.frame=42;f.flags=1;
  f.depthFormat=VK_FORMAT_D24_UNORM_S8_UINT;
  f.finalFormat=VK_FORMAT_B8G8R8A8_UNORM;
  for(uint32_t i=0;i<Slots;++i)f.images[i]=handle(100+i);
  for(unsigned i=0;i<4;++i){
    f.currentToPrevious[i*5]=1.f;
    f.viewProjection[i*5]=1.f;
  }
  return f;
}
int main(){
 auto f=valid();assert(validFrameShape(f));
 f.images[6]=f.images[2];assert(!validFrameShape(f));
 f=valid();f.images[8]=VK_NULL_HANDLE;assert(!validFrameShape(f));
 f=valid();f.images[4]=f.images[3];assert(!validFrameShape(f));
 f=valid();f.width=0;assert(!validFrameShape(f));
 f=valid();f.width=8192;assert(!validFrameShape(f));
 f=valid();f.flags=8;assert(!validFrameShape(f));
 f=valid();f.depthFormat=VK_FORMAT_R32_SFLOAT;assert(!validFrameShape(f));
 f=valid();f.finalFormat=VK_FORMAT_R32G32_SFLOAT;assert(!validFrameShape(f));
 f=valid();f.frameTimeMs=std::numeric_limits<float>::infinity();
 assert(!validFrameShape(f));
 f=valid();f.viewProjection[0]=std::numeric_limits<float>::quiet_NaN();
 assert(!validFrameShape(f));
 f=valid();std::memset(f.currentToPrevious,0,sizeof(f.currentToPrevious));
 assert(!validFrameShape(f));
 f=valid();std::memset(f.viewProjection,0,sizeof(f.viewProjection));
 assert(!validFrameShape(f));
 f=valid();f.size=0;assert(!validFrameShape(f));
 return 0;
}
