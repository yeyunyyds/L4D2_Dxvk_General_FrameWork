// Exercises actual Vulkan queue submission + fence on a CI software GPU.
// It never imports DXVK or touches an L4D2 surface.
#include "semantic_vulkan_fixture.h"
#include "host_extension/fsr_submit_lifecycle.h"
#include <stdexcept>
#include <cstdlib>
int main(){
 try {
  using namespace ldgf_fsr_submit;
  Driver d(true,false);
  Lifecycle lifecycle;
  if(!lifecycle.begin())throw std::runtime_error("begin state");
  VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
  begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkcheck(vkBeginCommandBuffer(d.cmd,&begin),"record empty");
  vkcheck(vkEndCommandBuffer(d.cmd),"end empty");
  if(!lifecycle.end(true))throw std::runtime_error("end state");
  VkFence fence{};
  VkFenceCreateInfo info{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  vkcheck(vkCreateFence(d.device,&info,nullptr,&fence),"create fence");
  VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
  submit.commandBufferCount=1;submit.pCommandBuffers=&d.cmd;
  vkcheck(vkQueueSubmit(d.queue,1,&submit,fence),"submit empty");
  if(!lifecycle.submit(true))throw std::runtime_error("submitted state");
  const VkResult retired=vkWaitForFences(d.device,1,&fence,VK_TRUE,250000000ull);
  // This CI-only probe cannot destroy its fence/pool until retirement.
  // On timeout terminate the process immediately, without Vulkan cleanup.
  if(retired!=VK_SUCCESS)std::_Exit(2);
  if(!lifecycle.fence(true)||!lifecycle.reusable())
   throw std::runtime_error("fence retirement state");
  vkDestroyFence(d.device,fence,nullptr);
  if(validationErrors.load()!=0)throw std::runtime_error("validation errors");
  std::cout<<"FSR Vulkan empty-queue fence: retired; zero validation errors\n";
  return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
