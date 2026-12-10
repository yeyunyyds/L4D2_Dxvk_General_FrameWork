// SPDX-License-Identifier: MIT
#include "../tools/host_extension/fsr_source_pin.h"
#include <cassert>
#include <cstdint>
struct FakeCom {
 uint32_t refs=1,adds=0,releases=0;
 uint32_t AddRef() noexcept {++adds;return ++refs;}
 uint32_t Release() noexcept {++releases;return --refs;}
};
int main(){
 using ldgf_fsr_source_pin::Pin;
 FakeCom source{},texture{};
 Pin<FakeCom,FakeCom> owner;
 assert(!owner.retained());
 assert(!owner.hold(nullptr,&texture));
 assert(!owner.hold(&source,nullptr));
 assert(source.refs==1&&texture.refs==1);
 assert(owner.hold(&source,&texture));
 assert(owner.retained()&&source.refs==2&&texture.refs==2);
 assert(!owner.hold(&source,&texture));
 assert(source.adds==1&&texture.adds==1);
 owner.release();
 assert(!owner.retained());
 assert(source.refs==1&&texture.refs==1);
 assert(source.releases==1&&texture.releases==1);
 owner.release();
 assert(source.releases==1&&texture.releases==1);
 // An ambiguous Vulkan submission must not release native image owners
 // when the temporary Snapshot C++ object is destroyed.
 FakeCom uncertainSource{},uncertainTexture{};
 {
  Pin<FakeCom,FakeCom> timedOut;
  assert(timedOut.hold(&uncertainSource,&uncertainTexture));
  assert(uncertainSource.refs==2&&uncertainTexture.refs==2);
 }
 assert(uncertainSource.refs==2&&uncertainTexture.refs==2);
 assert(uncertainSource.releases==0&&uncertainTexture.releases==0);
 // Only a verified device-retirement path outside the orphaned owner
 // may then release leaked references; this synthetic case does so.
 uncertainSource.Release();uncertainTexture.Release();
 assert(uncertainSource.refs==1&&uncertainTexture.refs==1);
 return 0;
}
