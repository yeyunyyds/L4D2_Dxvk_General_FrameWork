// SPDX-License-Identifier: MIT
// Explicit layer discovery and activation in an isolated Windows process.
#define VK_NO_PROTOTYPES
#include <windows.h>
#include <vulkan/vulkan.h>
#include <cstdio>
#include <cstring>
int wmain(int argc,wchar_t** argv){
 if(argc!=3)return 1;
 const bool on=wcscmp(argv[2],L"on")==0;
 auto loaded=[](){return GetModuleHandleW(L"AsteriaFrameGenerationLayer64.dll");};
 auto loader=LoadLibraryExW(argv[1],nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
 if(!loader||loaded())return 2;
 auto get=(PFN_vkGetInstanceProcAddr)GetProcAddress(loader,"vkGetInstanceProcAddr");
 if(!get)return 3;
 auto create=(PFN_vkCreateInstance)get(nullptr,"vkCreateInstance");
 if(!create)return 4;
 const char* name="VK_LAYER_LDGF_c27";
 VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
 app.pApplicationName="C27 offline";app.apiVersion=VK_API_VERSION_1_1;
 VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
 ci.pApplicationInfo=&app;
 if(on){ci.enabledLayerCount=1;ci.ppEnabledLayerNames=&name;}
 VkInstance instance{};
 auto result=create(&ci,nullptr,&instance);
 if(result!=VK_SUCCESS||!instance){std::printf("create failed %d\n",int(result));return 5;}
 auto destroy=(PFN_vkDestroyInstance)get(instance,"vkDestroyInstance");
 auto enumerate=(PFN_vkEnumeratePhysicalDevices)get(instance,"vkEnumeratePhysicalDevices");
 auto layer=loaded();
 if(!destroy||!enumerate||bool(layer)!=on)return 6;
 if(on&&!GetProcAddress(layer,"AsteriaArmFrameInputReadyV1"))return 7;
 uint32_t n=0;
 if(enumerate(instance,&n,nullptr)!=VK_SUCCESS||!n)return 8;
 destroy(instance,nullptr);
 std::printf("C27_INSTANCE_PASS layer=%u devices=%u destroyed=1 swapchain=0 sdk_dispatch=0 generated_present=0\n",unsigned(on),n);
 return 0;
}
