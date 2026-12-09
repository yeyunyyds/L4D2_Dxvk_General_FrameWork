// SPDX-License-Identifier: MIT
// Exercise an actual dynamically loaded native FSR3 trial ABI without
// handing it any game image or allocating an SDK Vulkan context.
#include "fsr_backend_api.h"
#include "ldgf_fsr_trial_api.h"
#include <dlfcn.h>
#include <iostream>
#include <stdexcept>
#include <string>
int main(int argc,char** argv){
 try{
  if(argc!=2)throw std::runtime_error("usage: abi-smoke libLDGFFsrTrial64.so");
  void* handle=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);
  if(!handle){const char* reason=dlerror();throw std::runtime_error(reason?reason:"dlopen failed");}
  auto legacy=reinterpret_cast<LdbFsrGetApi>(dlsym(handle,"LdbFsrGetInterface"));
  using TrialGet=const ldgf_fsr_trial::Api*(*)(uint32_t);
  auto trial=reinterpret_cast<TrialGet>(dlsym(handle,"LdgfFsrGetTrialInterface"));
  if(!legacy||!trial)throw std::runtime_error("missing native FSR3 ABI exports");
  const auto* api=legacy(LDB_FSR_API_VERSION);
  const auto* research=trial(ldgf_fsr_trial::Version);
  if(!api||api->version!=LDB_FSR_API_VERSION||api->size!=sizeof(LdbFsrApi)||
     !api->create||!api->dispatch||!api->destroy||
     !research||research->version!=ldgf_fsr_trial::Version||
     research->size!=sizeof(ldgf_fsr_trial::Api)||
     !research->dispatch||!research->reset||
     legacy(LDB_FSR_API_VERSION+1u)!=nullptr||
     trial(ldgf_fsr_trial::Version+1u)!=nullptr)
    throw std::runtime_error("FSR3 native ABI or version rejection failure");
  if(dlclose(handle)!=0)throw std::runtime_error("native ABI dlclose failed");
  std::cout<<"FSR3 trial native ABI: exports, sizes, function pointers and version rejection passed\n";
  return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
