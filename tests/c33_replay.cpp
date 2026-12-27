// SPDX-License-Identifier: MIT
#include "semantic_vulkan_fixture.h"
#include "host_extension/fsr_c03_blackwhite_gpu.h"
#include <cassert>
namespace bw=ldgf_c03_blackwhite_gpu;
static void check(Driver& d,VkFormat fmt,const std::vector<uint32_t>& words){
 constexpr auto usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
 Image black(d,fmt,usage),white(d,fmt,usage),pre(d,fmt,usage),final(d,fmt,usage);
 const auto n=W*H;
 Buffer b(d,4*n),w(d,4*n),p(d,4*n),f(d,4*n),ui(d,8*n),composite(d,4*n),mask(d,n);
 auto data=[](Buffer& v){return static_cast<unsigned char*>(v.mapped);};
 for(unsigned i=0;i<n;++i){
  const unsigned k=i%6;
  const unsigned t=k==0?255:k==1?0:127;
  for(unsigned j=0;j<4;++j){
   const unsigned q=i*4+j;
   const unsigned c=fmt==VK_FORMAT_B8G8R8A8_UNORM&&j<3?2-j:j;
   unsigned v=c==0?255-t:0;
   data(b)[q]=v;data(w)[q]=v+t;data(p)[q]=40+c*20;
   data(f)[q]=v+(t*data(p)[q]+127)/255;
   if(k==3&&c==1)data(f)[q]=200;
   if(k==4&&c==2)data(w)[q]=180;
   if(k==5&&c==0)data(w)[q]=0;
  }
 }
 d.begin();
 black.upload(b,true,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
 white.upload(w,true,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
 pre.upload(p,true,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
 final.upload(f,true,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);d.submit();
 bw::Source s{};
 s.device=d.device;s.physical=d.physical;s.queue=d.queue;s.family=d.family;
 s.width=W;s.height=H;s.format=fmt;s.generation=s.epoch=s.serial=1;
 s.black=black.image;s.white=white.image;s.generated=pre.image;s.observedFinal=final.image;
 s.blackLayout=s.whiteLayout=s.generatedLayout=s.finalLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
 s.blackFenced=s.whiteFenced=s.generatedFenced=s.finalFenced=s.privateOwnersHeld=true;
 s.researchOnlyUnproven=s.thirdIsOriginalPreHud=s.nativeShadowDrawsIssued=true;
 auto& r=s.witness;
 r.thread=r.generation=r.epoch=r.serial=r.stageUid=1;
 r.firstAlphaUid=r.lastDrawUid=2;r.presentUid=3;r.width=W;r.height=H;
 r.originalPresentSucceeded=r.feedbackRead=true;
 r.drawCount=r.blackDraws=r.whiteDraws=r.originalDrawHash=r.blackDrawHash=r.whiteDrawHash=1;
 assert(s.privateResearchValid()&&!s.valid());
 auto bad=s;bad.observedFinal=s.black;assert(!bad.privateResearchValid());
 bad=s;bad.finalFenced=false;assert(!bad.privateResearchValid());
 bad=s;bad.finalLayout=VK_IMAGE_LAYOUT_GENERAL;assert(!bad.privateResearchValid());
 VkPhysicalDeviceMemoryProperties mem{};vkGetPhysicalDeviceMemoryProperties(d.physical,&mem);
 bw::Converter conv;conv.init(s,bw::Ops::load(d.device,vkGetDeviceProcAddr),mem,words.data(),words.size());
 uint32_t slot=0;
 assert(conv.submit(s,.01f,.004f,nullptr,nullptr,nullptr,slot)==bw::Result::Submitted);
 vkcheck(vkQueueWaitIdle(d.queue),"test only");
 assert(conv.poll(slot,s));bw::Output out{};
 assert(conv.inspect(slot,out)&&out.researchPreviewOnly&&!out.alphaAuthorized&&!out.nativeLayerSubmitted);
 d.begin();
 auto read=[&](VkImage image,Buffer& dst){
  VkImageMemoryBarrier bar{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
  bar.image=image;bar.srcQueueFamilyIndex=bar.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
  bar.oldLayout=bar.newLayout=VK_IMAGE_LAYOUT_GENERAL;
  bar.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;bar.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
  bar.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&bar);
  VkBufferImageCopy c{};c.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};c.imageExtent={W,H,1};
  vkCmdCopyImageToBuffer(d.cmd,image,VK_IMAGE_LAYOUT_GENERAL,dst.buffer,1,&c);
 };
 read(out.premultipliedUi,ui);read(out.composite,composite);read(out.validMask,mask);d.submit();
 for(unsigned i=0;i<n;++i){
  const unsigned k=i%6,t=k==1?0:k==2?127:255;
  assert(data(mask)[i]==(k<3?255:0));
  const auto* half=static_cast<const uint16_t*>(ui.mapped)+4*i;
  assert(half[0]==half[3]&&!half[1]&&!half[2]);
  assert(t==255?half[3]==0:t==0?half[3]==0x3c00:(half[3]>=0x3803&&half[3]<=0x3805));
  for(unsigned c=0;c<3;++c)
   assert(data(composite)[4*i+c]==(c==0?255-t:0)+(t*(40+c*20)+127)/255);
 }
 assert(conv.retire(slot,s)&&conv.closeOnLiveDevice(true));
 std::cout<<"C33_REPLAY format="<<fmt<<" pixels="<<n<<" rejected="<<n/2<<" synthetic=1 hud_authorized=0\n";
}
int main(int argc,char** argv){
 assert(argc==2);W=130;H=99;
 std::ifstream in(argv[1],std::ios::binary|std::ios::ate);assert(in);
 std::vector<uint32_t> words(size_t(in.tellg())/4);in.seekg(0);in.read((char*)words.data(),words.size()*4);assert(in);
 {Driver d(true,true);check(d,VK_FORMAT_B8G8R8A8_UNORM,words);check(d,VK_FORMAT_R8G8B8A8_UNORM,words);}
 return validationErrors.load()?1:0;
}
