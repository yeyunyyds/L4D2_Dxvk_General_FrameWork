// SPDX-License-Identifier: MIT
// Real, headless SDK stream with a synthetic two-bone triangle, occlusion,
// camera fallback, HUD composite and independent CPU verification.
// No external game resources, WSI, Layer or display authority.
#include <fstream>
#include "c51_compute.h"
#include "../tools/core/stream.h"
#include "../tools/host_extension/pose_surface.h"
#include "fsr_backend_api.h"
#include <cassert>
#include <dlfcn.h>
#include <chrono>
#include <cstdlib>
#include <thread>
#ifdef LDGF_C51_SERVICE
#include "c51_d3d_fixture.h"
#include "../tools/hev2/worker_blit.h"
#include "../tools/hev2/stream_read.h"
#endif
namespace {
using namespace ldgf::core;
using namespace c48_surface;
void clearSource(Driver& d,Image& img,VkImageLayout finalLayout,float value){
 img.transition(VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                0,VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
 VkClearColorValue color{};
 color.float32[0]=value;color.float32[1]=value*.7f;
 color.float32[2]=value*.3f;color.float32[3]=1.f;
 VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
 vkCmdClearColorImage(d.cmd,img.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      &color,1,&range);
 img.transition(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,finalLayout,
                VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
}
void run(const char* path,const char* motionPath,const char* uiPath){
 W=320;H=192;
 Driver d(true,true,-1,true);
 void* lib=dlopen(path,RTLD_NOW|RTLD_LOCAL);
 if(!lib)throw std::runtime_error(dlerror());
 const auto getLegacy=reinterpret_cast<LdbFsrGetApi>(
      dlsym(lib,"LdbFsrGetInterface"));
 const auto getStream=reinterpret_cast<ldgf_fsr_stream::GetApi>(
      dlsym(lib,"LdgfFsrGetSceneStreamInterface"));
 if(!getLegacy||!getStream)throw std::runtime_error("FFX stream exports missing");
 const auto* legacy=getLegacy(LDB_FSR_API_VERSION);
 const auto* stream=getStream(ldgf_fsr_stream::Version);
 if(!legacy||!stream||stream->size!=sizeof(*stream)||!stream->record||
    getStream(ldgf_fsr_stream::Version+1)!=nullptr)
  throw std::runtime_error("FFX stream ABI/version invalid");
 void* ctx=nullptr;char err[512]{};
 int code=legacy->create(d.device,d.physical,W,H,&ctx,err,sizeof(err));
 if(code||!ctx)throw std::runtime_error(std::string("stream context: ")+err);
 constexpr VkImageUsageFlags srcUsage=VK_IMAGE_USAGE_SAMPLED_BIT|
     VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|
     VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
 constexpr VkImageUsageFlags outUsage=VK_IMAGE_USAGE_STORAGE_BIT|
     VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|
     VK_IMAGE_USAGE_TRANSFER_DST_BIT;
 {
#ifdef LDGF_C51_SERVICE
  const bool bgra=std::getenv("LDGF_TEST_BGRA")!=nullptr;
  if(bgra)sourceFormat=VK_FORMAT_B8G8R8A8_UNORM;
  VkFormatProperties srcProps{},dstProps{};
  vkGetPhysicalDeviceFormatProperties(d.physical,VkFormat(sourceFormat),&srcProps);
  vkGetPhysicalDeviceFormatProperties(d.physical,VK_FORMAT_R8G8B8A8_UNORM,&dstProps);
  const bool canBlit=(srcProps.optimalTilingFeatures&VK_FORMAT_FEATURE_BLIT_SRC_BIT)&&
                     (dstProps.optimalTilingFeatures&VK_FORMAT_FEATURE_BLIT_DST_BIT);
  Image color(d,VkFormat(sourceFormat),srcUsage);
  VkFormatProperties workerProps{};
  vkGetPhysicalDeviceFormatProperties(d.physical,VK_FORMAT_B8G8R8A8_UNORM,&workerProps);
  assert((dstProps.optimalTilingFeatures&VK_FORMAT_FEATURE_BLIT_SRC_BIT)&&
         (workerProps.optimalTilingFeatures&VK_FORMAT_FEATURE_BLIT_DST_BIT));
  Image workerImage(d,VK_FORMAT_B8G8R8A8_UNORM,outUsage);
  Buffer workerPixels(d,W*H*4);
  Image scratch(d,VK_FORMAT_R8G8B8A8_UNORM,srcUsage);
#else
  Image color(d,VK_FORMAT_R8G8B8A8_UNORM,srcUsage);
#endif
  Image depth(d,VK_FORMAT_R32_SFLOAT,srcUsage);
  Image motion(d,VK_FORMAT_R32G32_SFLOAT,srcUsage);
  Image camera(d,VK_FORMAT_R32G32_SFLOAT,srcUsage),ui(d,VK_FORMAT_R8G8B8A8_UNORM,srcUsage);
  Image output(d,VK_FORMAT_R8G8B8A8_UNORM,outUsage),composite(d,VK_FORMAT_R8G8B8A8_UNORM,outUsage);
  Buffer poses(d,96,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT),depths(d,W*H*8,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
  Buffer mv(d,W*H*8),raw(d,W*H*4),result(d,W*H*4),world(d,W*H*4),overlay(d,W*H*4);
  auto* z=static_cast<float*>(depths.mapped);
  auto* clip=static_cast<float*>(poses.mapped);
  auto* pixels=static_cast<unsigned char*>(world.mapped);
  auto* hud=static_cast<unsigned char*>(overlay.mapped);
  auto* source=static_cast<const unsigned char*>(raw.mapped);
  auto* dest=static_cast<const unsigned char*>(result.mapped);
  Pass raster(d,motionPath,{&poses,&depths},{&motion,&camera});
  Pass blend(d,uiPath,{},{&output,&ui,&composite});
  constexpr auto general=VK_IMAGE_LAYOUT_GENERAL;
  constexpr auto compute=VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
  constexpr auto transfer=VK_PIPELINE_STAGE_TRANSFER_BIT;
  constexpr auto rw=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
  constexpr auto read=VK_ACCESS_TRANSFER_READ_BIT;
  d.begin();
#ifdef LDGF_C51_SERVICE
  clearSource(d,scratch,general,0.f);
#endif
  clearSource(d,depth,general,.5f);clearSource(d,camera,general,1.f);
  for(auto* img:{&output,&composite,&motion})
   img->transition(VK_IMAGE_LAYOUT_UNDEFINED,general,0,rw,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,compute);
  for(unsigned k=0;k<W*H;k++){
   hud[4*k]=hud[4*k+1]=0;
   hud[4*k+2]=hud[4*k+3]=k%3==0?0:(k%3==1?128:255);
  }
  ui.upload(overlay,true,compute);
  ui.transition(VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,general,VK_ACCESS_SHADER_READ_BIT,rw,compute,compute);
  d.submit(); // isolated setup only
  ldgf_fsr_stream::Frame f{};
  f.flags=ldgf_fsr_stream::Required;
  f.width=W;f.height=H;f.generation=1;
  f.color=color.image;f.depth=depth.image;f.motion=motion.image;
  f.frameTimeMs=16.66f;
  const float aspect=float(W)/float(H);
  f.viewProjection[0]=1.f/(std::tan(.5f)*aspect);
  f.viewProjection[5]=1.f/std::tan(.5f);
  f.viewProjection[10]=100.f/99.9f;
  f.viewProjection[11]=-10.f/99.9f;
  f.viewProjection[14]=1.f;
  f.output=output.image;
  Stream session(1,stream,ctx,d.device,vkGetFenceStatus);
#ifdef LDGF_C51_SERVICE
  driver=&d;src=&color;sourceLayout=bgra?VK_IMAGE_LAYOUT_GENERAL:VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  ldgf::hev2::StreamRead service(session);
  auto& api=*static_cast<const LDBGpuApi*>(ldb_gpu::queryInterface(LDB_GPU_V2,LDB_GPU_REVISION));
  VkCommandBuffer second{};
  VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  alloc.commandPool=d.pool;alloc.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;alloc.commandBufferCount=1;
  vkcheck(vkAllocateCommandBuffers(d.device,&alloc,&second),"service cmd");
  f.color={};
#else
  VkFence fence{};VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  vkcheck(vkCreateFence(d.device,&fi,nullptr,&fence),"fence");
#endif
  ldgf_bridge::Pose now{},old{};
 now.h.version=ldgf_bridge::VerifiedPoseVersion;now.h.identity=4097;now.h.bones=2;
 now.h.view=2;now.h.checksum=31;
 for(int i=0;i<2;i++)for(int k=0;k<3;k++)now.matrices[12*i+5*k]=1;
 old=now;old.h.view=1;
 ldgf_bridge::Camera a{},b{};
 a.width=W;a.height=H;a.view=2;a.call=1;
 for(int k=0;k<4;k++)a.clip[k*5]=1;
 b=a;b.view=1;
 Pair p{now,old,a,b,42,42,1,1};
 Vertex tri[3]={{{-.5f,.5f,.5f},2,{{0,.25f},{1,.75f}}},
                {{.5f,.5f,.5f},2,{{0,.25f},{1,.75f}}},
                {{-.5f,-.5f,.5f},2,{{0,.25f},{1,.75f}}}};
 Sample s{};
 ldgf::motion_admission::Evidence e{true,true,true,true,true,true,true,true,true};
  unsigned dynamic=0,occluded=0,checked=0;
  Token prior{};
  unsigned long long varied=0,signature=0;
  for(unsigned i=0;i<64;i++){
   f.frame=2+i+(i>=32?2:0);
   f.resetHistory=i==32;
   Source key{1,1,f.frame,W,H};
   a.view=now.h.view=unsigned(f.frame);
   b.view=old.h.view=unsigned(f.frame-1);
   auto offset=[](unsigned serial){return float(int(serial%8)-4)/64.f;};
   now.matrices[15]=offset(a.view);old.matrices[15]=offset(b.view);
   for(unsigned j=0;j<6;++j){
    Clip v{};assert(skin(tri[j%3],j<3?now:old,j<3?a:b,v));
    clip[4*j]=float(v.x);clip[4*j+1]=float(v.y);clip[4*j+2]=float(v.z);clip[4*j+3]=float(v.w);
   }
   std::fill_n(z,2*W*H,.5f);
   if(i%4==1){z[2*(70*W+108)+1]=.3f;++occluded;}
   e.bindSpace=(i%7!=0&&!f.resetHistory);
   const bool admitted=ldgf::motion_admission::canRasterMotion(e);
   for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++){
    unsigned k=4*(y*W+x);
    pixels[k]=(x+3*i)%256;pixels[k+1]=(2*y+i)%256;
    pixels[k+2]=(x>80+int(120*offset(a.view))&&y>=48&&x+2*y<368)?210:30;
    pixels[k+3]=255;
#ifdef LDGF_C51_SERVICE
    if(bgra)std::swap(pixels[k],pixels[k+2]);
#endif
   }
   d.begin();
#ifdef LDGF_C51_SERVICE
   if(i&&bgra)color.transition(general,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
       VK_ACCESS_MEMORY_READ_BIT,VK_ACCESS_SHADER_READ_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,compute);
#endif
   color.upload(world,i==0,compute);
#ifdef LDGF_C51_SERVICE
   if(bgra)color.transition(VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,general,
       VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_MEMORY_READ_BIT,compute,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
#endif
   Token token{};
   auto record=[&](){return session.record(key,d.cmd,f,token,err,sizeof(err));};
#ifdef LDGF_C51_SERVICE
   // Synthetic producer. The Host service records only AFTER this queue submit.
   vkcheck(vkEndCommandBuffer(d.cmd),"producer");
   VkSubmitInfo producer{VK_STRUCTURE_TYPE_SUBMIT_INFO};
   producer.commandBufferCount=1;producer.pCommandBuffers=&d.cmd;
   vkcheck(vkQueueSubmit(d.queue,1,&producer,{}),"producer submit");
   std::swap(second,d.cmd);
   auto commands=[&](const LDBGpuContext& gpu,const LDBGpuImage& borrowed)->VkCommandBuffer{
    assert(gpu.queueFamily==d.family&&gpu.queue==d.queue&&!locked);
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    vkcheck(vkBeginCommandBuffer(d.cmd,&begin),"service begin");
    if(bgra)assert(!ColorRead::begin(borrowed,d.cmd,scratch.image,false,vkCmdPipelineBarrier,vkCmdBlitImage));
    f.color=ColorRead::begin(borrowed,d.cmd,scratch.image,canBlit,vkCmdPipelineBarrier,vkCmdBlitImage);
    assert(f.color&&(bgra?f.color==scratch.image:f.color==color.image));
#endif
   raster.dispatch(admitted);
   motion.transition(general,general,VK_ACCESS_SHADER_WRITE_BIT,rw,compute,compute);
   if(!i){
    f.output=f.color;assert(record()==Result::Invalid);f.output=output.image;
   }else{
    key.epoch=2;assert(record()==Result::Recreate);key.epoch=1;
    if(i==32){f.resetHistory=0;assert(record()==Result::Invalid);f.resetHistory=1;}
   }
   if(record()!=Result::Ok)throw std::runtime_error(std::string("SDK: ")+err);
   assert(record()==Result::Busy&&!session.release(token));
   output.transition(general,general,rw,VK_ACCESS_SHADER_READ_BIT,compute,compute);
   blend.dispatch(true);
#ifdef LDGF_C51_SERVICE
   // Stand-in output descriptor only. The SDK, composite and blit are real Vulkan.
   LdbPassFrameV2 target{};
   target.token=i+1;target.device=d.device;target.image=workerImage.image;
   target.extent={W,H,1};target.format=VK_FORMAT_B8G8R8A8_UNORM;
   target.layout=general;target.usage=outUsage;target.samples=VK_SAMPLE_COUNT_1_BIT;
   if(!i)workerImage.transition(VK_IMAGE_LAYOUT_UNDEFINED,general,0,rw,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,compute);
   composite.transition(general,general,rw,read,compute,transfer);
   auto send=[&](VkImage srcImage){
    return ldgf::hev2::writeWorker(d.cmd,target,d.device,srcImage,{W,H},vkCmdPipelineBarrier,vkCmdBlitImage);
   };
   assert(!send(target.image));
   target.usage=VK_IMAGE_USAGE_TRANSFER_SRC_BIT;assert(!send(composite.image));
   target.usage=outUsage;assert(send(composite.image));
   workerImage.transition(general,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_ACCESS_TRANSFER_WRITE_BIT,read,transfer,transfer);
   workerImage.read(workerPixels);
   workerImage.transition(VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,general,read,VK_ACCESS_TRANSFER_WRITE_BIT,transfer,transfer);
   composite.transition(general,general,read,rw,transfer,compute);
#endif
   auto readback=[&](Image& img,Buffer& buf){
    img.transition(general,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,rw,read,compute,transfer);
    img.read(buf);
    img.transition(VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,general,read,rw,transfer,compute);
   };
   readback(motion,mv);readback(output,raw);readback(composite,result);
   VkMemoryBarrier sync{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
   sync.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;sync.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
   vkCmdPipelineBarrier(d.cmd,transfer,VK_PIPELINE_STAGE_HOST_BIT,0,1,&sync,0,nullptr,0,nullptr);
#ifdef LDGF_C51_SERVICE
    ColorRead::end(borrowed,d.cmd,f.color,vkCmdPipelineBarrier);
    f.color={};
    vkcheck(vkEndCommandBuffer(d.cmd),"service end");
    return d.cmd;
   };
   {
    ldb_gpu::ReadScope scope(&dev);
    if(service.issue(api,&dev,7,key,200+3*i,&surface,commands)!=S_OK)
     throw std::runtime_error(std::string("service rejected: ")+err);
    assert(service.issue(api,&dev,7,key,200+3*i,&surface,commands)==D3DERR_WASSTILLDRAWING);
   }
   assert(session.poll()==Result::Busy&&service.poll(api,&dev,7,2)==Result::Busy);
   auto pollStream=[&](){return service.poll(api,&dev,7,1);};
#else
   vkcheck(vkEndCommandBuffer(d.cmd),"end");
   VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
   submit.commandBufferCount=1;submit.pCommandBuffers=&d.cmd;
   assert(vkGetFenceStatus(d.device,fence)==VK_NOT_READY);
   auto submitted=vkQueueSubmit(d.queue,1,&submit,fence);
   if(session.submitted(token,fence,submitted)!=Result::Ok)throw std::runtime_error("queue submit");
   auto pollStream=[&](){return session.poll();};
#endif
   assert(!session.release(prior)&&record()==Result::Busy);
   if(i%2==0)assert(session.release(token)&&!session.release(token));
   // The CI consumer needs host pixels. Runtime poll itself does not spin or wait.
   auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
   while(session.phase()==Step::Pending){
    if(pollStream()==Result::Lost||std::chrono::steady_clock::now()>deadline)
      throw std::runtime_error("GPU timeout/lost");
    std::this_thread::sleep_for(std::chrono::microseconds(100));
   }
   if(i%2)assert(session.phase()==Step::Retained&&record()==Result::Busy&&session.release(token));
   assert(session.phase()==Step::Idle&&!session.release(token));
   prior=token;
#ifdef LDGF_C51_SERVICE
   ldb_gpu::poll();assert(surface.refs==1&&f.color==VK_NULL_HANDLE);
#else
   vkcheck(vkResetFences(d.device,1,&fence),"reset");
#endif
   auto* v=static_cast<const float*>(mv.mapped);
   for(unsigned y=0;y<H;++y)for(unsigned x=0;x<W;++x){
    unsigned k=y*W+x;
    bool ok=sample(p,tri,x,y,e,[&](bool last,unsigned u,unsigned row){return z[2*(row*W+u)+last];},s);
    dynamic+=ok;
    if(std::abs(v[2*k]-(ok?s.x:1.))>.001||std::abs(v[2*k+1]-(ok?s.y:.7))>.001)
      throw std::runtime_error("motion disagreement at "+std::to_string(k)+" frame="+std::to_string(i));
    for(unsigned c=0;c<3;c++){
     int expected=hud[4*k+c]+(source[4*k+c]*(255-hud[4*k+3])+127)/255;
     assert(std::abs(int(dest[4*k+c])-expected)<=1);
     signature=signature*131+source[4*k+c];
    }
#ifdef LDGF_C51_SERVICE
    auto* q=static_cast<const unsigned char*>(workerPixels.mapped)+4*k;
    assert(q[0]==dest[4*k+2]&&q[1]==dest[4*k+1]&&q[2]==dest[4*k]&&q[3]==dest[4*k+3]);
#endif
    assert(dest[4*k+3]==255);++checked;
    varied+=source[4*k]!=source[4*k+1];
   }
   if(i==62||i==63){
    // Offline transfer only. Capture after final-use proof and every CPU check.
    std::ofstream file(i==62?"prior.rgba":"c52.rgba",std::ios::binary|std::ios::trunc);
    file.write(reinterpret_cast<const char*>(dest),4*W*H);
    file.close();
    if(!file)throw std::runtime_error("output fixture write failed");
   }
  }
  assert(dynamic&&occluded&&varied);
  session.deviceLost();assert(session.poll()==Result::Lost);
#ifdef LDGF_C51_SERVICE
  assert(flushes==64&&locks==64&&dev.refs==1&&tex.refs==1);
  std::puts("C53_SDK_BLIT_PASS real_sdk=1 bgra_target_pixels=3932160 synthetic_target=1 wsi=0");
  std::puts("C51_SERVICE_STREAM_PASS host_tokens=64 real_vulkan=1 d3d_mock=1 no_repeats=1");
#else
  vkDestroyFence(d.device,fence,nullptr);
#endif
  legacy->destroy(ctx);ctx=nullptr;
  std::cout<<"C51_OUTPUT "<<signature<<"\n";
  std::cout<<"C51_PRIVATE_PASS frames=64 reset_gap=1 dynamic_pixels="<<dynamic
           <<" ui_pixels="<<checked<<" synthetic_sources=1 final_fences=64 generated_present=0\n";
 }
 if(dlclose(lib))throw std::runtime_error("SDK unload");
}
}
int main(int argc,char** argv){
 if(argc!=4)return 2;
 try{run(argv[1],argv[2],argv[3]);}
 catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
 return validationErrors.load()?1:0;
}
