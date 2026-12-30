// SPDX-License-Identifier: MIT
// Independent acquire/present test only. No FFX, LDB or game output.
#define VK_USE_PLATFORM_XCB_KHR
#define LDGF_FIXTURE_XCB
#include "../tools/semantic_vulkan_fixture.h"
#include "../tools/core/present.h"
#include <cassert>
#include <chrono>
#include <thread>
using namespace ldgf::core;
int main(){
 W=320;H=192;
 auto* x=xcb_connect(nullptr,nullptr);assert(x&&!xcb_connection_has_error(x));
 auto screen=xcb_setup_roots_iterator(xcb_get_setup(x)).data;
 auto win=xcb_generate_id(x);
 xcb_create_window(x,XCB_COPY_FROM_PARENT,win,screen->root,0,0,W,H,0,
                   XCB_WINDOW_CLASS_INPUT_OUTPUT,screen->root_visual,0,nullptr);
 xcb_map_window(x,win);xcb_flush(x);
 {
 Driver d;
 VkXcbSurfaceCreateInfoKHR ci{VK_STRUCTURE_TYPE_XCB_SURFACE_CREATE_INFO_KHR};
 ci.connection=x;ci.window=win;
 VkSurfaceKHR surface{};
 vkcheck(vkCreateXcbSurfaceKHR(d.instance,&ci,nullptr,&surface),"surface");
 VkBool32 available=0;vkcheck(vkGetPhysicalDeviceSurfaceSupportKHR(d.physical,d.family,surface,&available),"support");
 assert(available);
 VkSurfaceCapabilitiesKHR caps{};
 vkcheck(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(d.physical,surface,&caps),"caps");
 assert(caps.supportedUsageFlags&VK_IMAGE_USAGE_TRANSFER_DST_BIT);
 uint32_t count=0;
 vkcheck(vkGetPhysicalDeviceSurfaceFormatsKHR(d.physical,surface,&count,nullptr),"count");
 std::vector<VkSurfaceFormatKHR> formats(count);
 vkcheck(vkGetPhysicalDeviceSurfaceFormatsKHR(d.physical,surface,&count,formats.data()),"formats");
 auto fmt=std::find_if(formats.begin(),formats.end(),[](auto f){return f.format==VK_FORMAT_B8G8R8A8_UNORM;});
 assert(fmt!=formats.end());
 VkSwapchainCreateInfoKHR sc{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
 sc.surface=surface;sc.minImageCount=caps.minImageCount;sc.imageFormat=fmt->format;
 sc.imageColorSpace=fmt->colorSpace;sc.imageExtent={W,H};sc.imageArrayLayers=1;
 sc.imageUsage=VK_IMAGE_USAGE_TRANSFER_DST_BIT;sc.imageSharingMode=VK_SHARING_MODE_EXCLUSIVE;
 sc.preTransform=caps.currentTransform;sc.compositeAlpha=VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
 sc.presentMode=VK_PRESENT_MODE_FIFO_KHR;sc.clipped=VK_TRUE;
 Target old{};
 for(unsigned gen=1;gen<=2;++gen){
  VkSwapchainKHR chain{};
  vkcheck(vkCreateSwapchainKHR(d.device,&sc,nullptr,&chain),"create");
  vkcheck(vkGetSwapchainImagesKHR(d.device,chain,&count,nullptr),"chain count");
  std::vector<VkImage> images(count);
  vkcheck(vkGetSwapchainImagesKHR(d.device,chain,&count,images.data()),"images");
  VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  VkFence done{};VkSemaphore acquired{};
  vkcheck(vkCreateFence(d.device,&fi,nullptr,&done),"done");
  vkcheck(vkCreateSemaphore(d.device,&si,nullptr,&acquired),"acquire signal");
  std::vector<VkSemaphore> ready(count);
  for(auto& s:ready)vkcheck(vkCreateSemaphore(d.device,&si,nullptr,&s),"present wait");
  Presenter p(1,d.device,chain,gen,count,W,H);
  for(unsigned n=1;n<=12;n++){
   uint32_t index=0;
   vkcheck(vkAcquireNextImageKHR(d.device,chain,2000000000ull,acquired,{},&index),"acquire");
   Target t{};
   assert(p.acquired(n,n,index,t)&&!p.acquired(n,n,index,t));
   d.begin();
   VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
   b.oldLayout=VK_IMAGE_LAYOUT_UNDEFINED;b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
   b.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;
   b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
   b.image=images[index];b.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
   vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
   bool red=n%2==1;
   VkClearColorValue color{{float(red),0.f,float(!red),1.f}};
   vkCmdClearColorImage(d.cmd,b.image,b.newLayout,&color,1,&b.subresourceRange);
   b.oldLayout=b.newLayout;b.newLayout=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
   b.srcAccessMask=b.dstAccessMask;b.dstAccessMask=0;
   vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,0,0,nullptr,0,nullptr,1,&b);
   vkcheck(vkEndCommandBuffer(d.cmd),"end");
   VkPipelineStageFlags stage=VK_PIPELINE_STAGE_TRANSFER_BIT;
   VkSubmitInfo sub{VK_STRUCTURE_TYPE_SUBMIT_INFO};
   sub.pWaitDstStageMask=&stage;sub.waitSemaphoreCount=1;sub.pWaitSemaphores=&acquired;
   sub.signalSemaphoreCount=1;sub.pSignalSemaphores=&ready[index];
   sub.commandBufferCount=1;sub.pCommandBuffers=&d.cmd;
   vkcheck(vkQueueSubmit(d.queue,1,&sub,done),"submit");
   auto send=[&](const Target& v){return p.present(v,d.queue,ready[index],vkQueuePresentKHR);};
   auto wrong=t;wrong.generation++;
   assert(!send(wrong).attempted&&!send(old).attempted);
   auto r=send(t);assert(r.attempted&&r.result==VK_SUCCESS&&!send(t).attempted);old=t;
   vkcheck(vkWaitForFences(d.device,1,&done,VK_TRUE,2000000000ull),"complete");
   vkcheck(vkResetFences(d.device,1,&done),"recycle");
   // Independent X server pixel witness for every alternating clear, not physical scanout.
   bool matches=false;
   for(int j=0;j<250&&!matches;++j){
    auto req=xcb_get_image(x,XCB_IMAGE_FORMAT_Z_PIXMAP,win,10,10,1,1,~0u);
    auto* reply=xcb_get_image_reply(x,req,nullptr);assert(reply&&xcb_get_image_data_length(reply)>=3);
    auto* rgb=xcb_get_image_data(reply);
    matches=rgb[0]==(red?0:255)&&rgb[1]==0&&rgb[2]==(red?255:0);
    free(reply);
    if(!matches)std::this_thread::sleep_for(std::chrono::milliseconds(2));
   }
   assert(matches);
  }
  p.retire();assert(!p.acquired(13,13,0,old));
  vkcheck(vkDeviceWaitIdle(d.device),"test teardown");
  for(auto s:ready)vkDestroySemaphore(d.device,s,nullptr);
  vkDestroyFence(d.device,done,nullptr);vkDestroySemaphore(d.device,acquired,nullptr);
  vkDestroySwapchainKHR(d.device,chain,nullptr);
 }
 vkDestroySurfaceKHR(d.instance,surface,nullptr);
 }
 xcb_destroy_window(x,win);xcb_disconnect(x);
 assert(!validationErrors.load());
 std::puts("C51_WSI_PASS acquired=24 present=24 xcb_pixels=24 generations=2 generated=0 game=0 validation_errors=0");
}
