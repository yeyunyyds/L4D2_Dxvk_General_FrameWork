"""Fault-inject the Host's actual staging allocator (no Vulkan submission)."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'tools/host_extension/fsr_gpu_snapshot.h').read_text()
body = source[source.index(' void allocateTinyDepthBuffer()'):
              source.index(' void barrier(')]
stub = r"""
#include <cassert>
#include <cstdint>
#include <stdexcept>
#include <vector>
using VkBuffer=int;
using VkDeviceMemory=int;
using VkPhysicalDeviceMemoryProperties=struct {
 uint32_t memoryTypeCount; struct { uint32_t propertyFlags; } memoryTypes[1];
};
enum {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
 VK_SHARING_MODE_EXCLUSIVE, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT=1,
 VK_MEMORY_PROPERTY_HOST_COHERENT_BIT=2, VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
struct VkBufferCreateInfo { int type; int size=0, usage=0, sharingMode=0; };
struct VkMemoryRequirements { int size; uint32_t memoryTypeBits; };
struct VkMemoryAllocateInfo { int type; int allocationSize=0; uint32_t memoryTypeIndex=0; };
namespace ldgf_f7_pixels { constexpr int Bytes=6400; }
namespace ldgf_depth {
 inline void require(bool b,const char* s){ if(!b)throw std::runtime_error(s); }
 inline void check(int r,const char* s){require(r==0,s);}
}
int fault=0;
void props(int, VkPhysicalDeviceMemoryProperties* out){ *out={1,{{fault==3?1u:3u}}}; }
using PFN_vkGetPhysicalDeviceMemoryProperties=decltype(&props);
struct Snapshot {
 int device=1,physical=1;
 VkBuffer tinyDepthBuffer{};
 VkDeviceMemory tinyDepthMemory{};
 std::vector<int> disposed;
 int vkCreateBuffer(int,const VkBufferCreateInfo*,void*,VkBuffer* b){*b=fault==1?99:11;return fault==1?-1:0;}
 void vkGetBufferMemoryRequirements(int,VkBuffer,VkMemoryRequirements* req){*req={6400,1};}
 PFN_vkGetPhysicalDeviceMemoryProperties vkGetInstanceProcAddrFromInstance(){return fault==2?nullptr:&props;}
 int vkAllocateMemory(int,const VkMemoryAllocateInfo*,void*,VkDeviceMemory* m){*m=fault==4?99:22;return fault==4?-1:0;}
 int vkBindBufferMemory(int,VkBuffer,VkDeviceMemory,int){return fault==5?-1:0;}
 void vkDestroyBuffer(int,VkBuffer b,void*){disposed.push_back(b);}
 void vkFreeMemory(int,VkDeviceMemory m,void*){disposed.push_back(m);}
"""
cases = r"""
};
int main(){
 for(int i=1;i<=5;++i){
  Snapshot s;
  fault=i;
  bool refused=false;
  try {s.allocateTinyDepthBuffer();} catch(const std::runtime_error&) {refused=true;}
  assert(refused);
  assert(!s.tinyDepthBuffer&&!s.tinyDepthMemory);
  const auto expected=i==1?std::vector<int>{}:i==5?std::vector<int>{11,22}:std::vector<int>{11};
  assert(s.disposed==expected);
  fault=0;
  s.allocateTinyDepthBuffer();
  assert(s.tinyDepthBuffer==11&&s.tinyDepthMemory==22&&s.disposed==expected);
 }
}
"""
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp)
    cpp, binary = path/'fault.cpp', path/'fault'
    cpp.write_text(stub + body + cases)
    subprocess.run(['c++', '-std=c++17', '-fsanitize=undefined', str(cpp), '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
print('PASS create/proc/type/allocate/bind failures; no partial handles; retry owns bound pair')
