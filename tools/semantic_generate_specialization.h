#pragma once
#include <vulkan/vulkan.h>
#include <cstdint>
#include <cstddef>
namespace dxvk_capture {
struct GenerateSpecialization {
 struct Values {float fallback;uint32_t dilation;} values;
 VkSpecializationMapEntry entries[2]{{0,offsetof(Values,fallback),sizeof(float)},{1,offsetof(Values,dilation),sizeof(uint32_t)}};
 VkSpecializationInfo info{};
 GenerateSpecialization(float fallback,uint32_t dilation):values{fallback,dilation}{
  info.mapEntryCount=2;info.pMapEntries=entries;info.dataSize=sizeof(values);info.pData=&values;
 }
 GenerateSpecialization(const GenerateSpecialization&)=delete;
 GenerateSpecialization& operator=(const GenerateSpecialization&)=delete;
};
static_assert(sizeof(GenerateSpecialization::Values)==8,"FG specialization ABI");
}
