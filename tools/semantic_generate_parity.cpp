// Compare complete legacy and source-specialized FG outputs on actual Vulkan.
// Synthetic color/depth fixture, no game process and no provider runtime.
#include "semantic_vulkan_fixture.h"
#include "frame_generate_spirv.h"
#include "semantic_generate_specialization.h"
#include <memory>
namespace {
struct Params{float rows[96]{};uint32_t flags[4]{};float thresholds[4]{.0002f,.16f,0,.1f};float directRows[32]{};};
static_assert(sizeof(Params)==544,"source FG uniform ABI");
static_assert(offsetof(Params,directRows)==416,"legacy prefix ABI");
std::vector<uint32_t> reference(float fallbackStart,uint32_t maskDilation){
    std::vector<uint32_t> fgShader(
        dxvk_capture::frameGenerateSpirv,
        dxvk_capture::frameGenerateSpirv + sizeof(dxvk_capture::frameGenerateSpirv) / sizeof(uint32_t));
    if (fgShader.size() <= 704 ||
        fgShader[755] != 0x0004002bu || fgShader[756] != 8u ||
        fgShader[757] != 765u || fgShader[758] != 0x3e8f5c29u ||
        fgShader[698] != 0x0007002cu || fgShader[699] != 488u ||
        fgShader[700] != 494u || fgShader[701] != 489u ||
        fgShader[702] != 491u || fgShader[703] != 492u ||
        fgShader[704] != 493u)
      throw std::runtime_error("FG shader parameter layout changed");
    if (fallbackStart != 0.28f) {
      uint32_t encoded = 0;
      static_assert(sizeof(encoded) == sizeof(fallbackStart),
                    "FG parameter float size");
      std::memcpy(&encoded, &fallbackStart, sizeof(encoded));
      fgShader[758] = encoded; // exclusive lower-screen boundary (0..1)
    }
    if (maskDilation == 0u) {
      // The original vec2[4] constant (ID 494) is shared by foregroundEdge,
      // temporalChange and providerDynamic after GLSL constant folding.
      // Never overwrite it: that would also weaken unrelated protection.
      // Create a new all-zero array and retarget only providerDynamic's
      // OpStore at the pinned instruction offset (31858).
      if (fgShader.size() <= 31860u || fgShader[3] != 0xaea0u ||
          fgShader[31858] != 0x0003003eu ||
          fgShader[31859] != 3049u ||
          fgShader[31860] != 494u)
        throw std::runtime_error("FG dynamic offset shader layout changed");
      const uint32_t zeroVector = fgShader[3];
      const uint32_t zeroArray = zeroVector + 1u;
      const std::array<uint32_t, 12> zeroDefinition{
          0x0005002cu, 16u, zeroVector, 378u, 378u,
          0x0007002cu, 488u, zeroArray,
          zeroVector, zeroVector, zeroVector, zeroVector};
      fgShader.insert(fgShader.begin() + 698, zeroDefinition.begin(),
                      zeroDefinition.end());
      fgShader[3] = zeroArray + 1u;
      fgShader[31858u + 12u + 2u] = zeroArray;
    }
 return fgShader;
}
struct Test {
 Driver d{true,true};VkSampler sampler{};VkDescriptorSetLayout sl{};VkDescriptorPool pool{};VkDescriptorSet set{};VkPipelineLayout layout{};
 std::array<std::unique_ptr<Image>,18> im{};
 std::array<std::unique_ptr<Buffer>,18> data{};
 Buffer uniform,quality;
 size_t pixels,groups;
 Test():uniform(d,sizeof(Params),VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT),
 quality(d,((W+7)/8)*((H+7)/8)*32,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT),
 pixels(size_t(W)*H),groups(size_t((W+7)/8)*((H+7)/8)){
  VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};si.magFilter=si.minFilter=VK_FILTER_NEAREST;si.mipmapMode=VK_SAMPLER_MIPMAP_MODE_NEAREST;
  si.addressModeU=si.addressModeV=si.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  vkcheck(vkCreateSampler(d.device,&si,nullptr,&sampler),"sampler");
  std::array<VkDescriptorSetLayoutBinding,18> bindings{};
  for(uint32_t n=0;n<18;++n){
   auto t=sampled(n)?VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:n==9?VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:n==15?VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
   bindings[n]={n,t,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr};
   if(n==9||n==15)continue;
   VkFormat f=n<4||n==16?VK_FORMAT_R32_SFLOAT:n==17?VK_FORMAT_R32G32_SFLOAT:VK_FORMAT_R8G8B8A8_UNORM;
   im[n]=std::make_unique<Image>(d,f,sampled(n)?VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT:VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
   data[n]=std::make_unique<Buffer>(d,pixels*(n==17?8:4));
  }
  VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};li.bindingCount=18;li.pBindings=bindings.data();
  vkcheck(vkCreateDescriptorSetLayout(d.device,&li,nullptr,&sl),"layout");
  VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,12},{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,4},{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,1},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1}};
  VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};pi.maxSets=1;pi.poolSizeCount=4;pi.pPoolSizes=sizes;
  vkcheck(vkCreateDescriptorPool(d.device,&pi,nullptr,&pool),"pool");
  VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};ai.descriptorPool=pool;ai.descriptorSetCount=1;ai.pSetLayouts=&sl;
  vkcheck(vkAllocateDescriptorSets(d.device,&ai,&set),"set");
  std::array<VkDescriptorImageInfo,18> infos{};std::array<VkWriteDescriptorSet,18>writes{};
  VkDescriptorBufferInfo u{uniform.buffer,0,sizeof(Params)},q{quality.buffer,0,groups*32};
  for(uint32_t n=0;n<18;++n){auto& w=writes[n];w.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;w.dstSet=set;w.dstBinding=n;w.descriptorCount=1;w.descriptorType=bindings[n].descriptorType;
   if(n==9)w.pBufferInfo=&u;else if(n==15)w.pBufferInfo=&q;else{
    infos[n]={sampled(n)?sampler:VK_NULL_HANDLE,im[n]->view,sampled(n)?VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:VK_IMAGE_LAYOUT_GENERAL};w.pImageInfo=&infos[n];}}
  vkUpdateDescriptorSets(d.device,18,writes.data(),0,nullptr);
  VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};pl.setLayoutCount=1;pl.pSetLayouts=&sl;
  vkcheck(vkCreatePipelineLayout(d.device,&pl,nullptr,&layout),"pipeline layout");
  for(uint32_t n=0;n<18;++n)if(sampled(n)){
   if(n<4){auto* z=static_cast<float*>(data[n]->mapped);for(size_t i=0;i<pixels;++i)z[i]=n>=2?(i%19==0?.05f:1.f):((i%23==0)?1.f:(n==1&&i%17==0?.65f:.5f));}
   else{auto* rgb=static_cast<uint8_t*>(data[n]->mapped);for(size_t i=0;i<pixels;++i){
    // Localized color changes with both weak/strong residuals and HUD/VM cases.
    uint8_t v=uint8_t(45+(i*7)%150);
    if(n==7&&i%13==0)v=uint8_t(v>200?v-35:v+35);
    if(n==7&&i%37==0)v=uint8_t(v>130?v-70:v+70);
    if((n==4||n==5)&&i%31==0)v=20;
    if((n==12||n==14)&&i%43==0)v=230;
    rgb[4*i]=v;rgb[4*i+1]=uint8_t(v/2);rgb[4*i+2]=uint8_t(255-v);rgb[4*i+3]=255;
   }}
  }
  d.begin();for(uint32_t n=0;n<18;++n)if(sampled(n))im[n]->upload(*data[n],true,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  for(uint32_t n:{8u,10u,16u,17u})im[n]->transition(VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,0,VK_ACCESS_SHADER_WRITE_BIT,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  d.submit();
 }
 static bool sampled(uint32_t n){return n<8||(n>=11&&n<15);}
 ~Test(){vkDestroyPipelineLayout(d.device,layout,nullptr);vkDestroyDescriptorPool(d.device,pool,nullptr);vkDestroyDescriptorSetLayout(d.device,sl,nullptr);vkDestroySampler(d.device,sampler,nullptr);}
 VkPipeline make(const uint32_t* words,size_t bytes,const VkSpecializationInfo* spec){
  VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};sm.codeSize=bytes;sm.pCode=words;VkShaderModule m{};
  vkcheck(vkCreateShaderModule(d.device,&sm,nullptr,&m),"shader");
  VkComputePipelineCreateInfo cp{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};cp.layout=layout;cp.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;cp.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;cp.stage.module=m;cp.stage.pName="main";cp.stage.pSpecializationInfo=spec;
  VkPipeline p{};auto r=vkCreateComputePipelines(d.device,VK_NULL_HANDLE,1,&cp,nullptr,&p);vkDestroyShaderModule(d.device,m,nullptr);vkcheck(r,"pipeline");return p;
 }
 std::vector<uint8_t> run(VkPipeline p,const Params& params){
  std::memcpy(uniform.mapped,&params,sizeof(params));
  d.begin();
  VkMemoryBarrier before{VK_STRUCTURE_TYPE_MEMORY_BARRIER};before.srcAccessMask=VK_ACCESS_HOST_WRITE_BIT|VK_ACCESS_SHADER_WRITE_BIT;before.dstAccessMask=VK_ACCESS_UNIFORM_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
  vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_HOST_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&before,0,nullptr,0,nullptr);
  vkCmdBindPipeline(d.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,p);vkCmdBindDescriptorSets(d.cmd,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&set,0,nullptr);
  vkCmdDispatch(d.cmd,(W+7)/8,(H+7)/8,1);
  for(uint32_t n:{8u,10u,16u,17u}){
   im[n]->transition(VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
   im[n]->read(*data[n]);
   im[n]->transition(VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,VK_IMAGE_LAYOUT_GENERAL,VK_ACCESS_TRANSFER_READ_BIT,VK_ACCESS_SHADER_WRITE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
  }
  VkMemoryBarrier after{VK_STRUCTURE_TYPE_MEMORY_BARRIER};after.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT|VK_ACCESS_SHADER_WRITE_BIT;after.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
  vkCmdPipelineBarrier(d.cmd,VK_PIPELINE_STAGE_TRANSFER_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&after,0,nullptr,0,nullptr);
  d.submit();std::vector<uint8_t> out;
  for(uint32_t n:{8u,10u,16u,17u}){auto* b=static_cast<const uint8_t*>(data[n]->mapped);out.insert(out.end(),b,b+pixels*(n==17?8:4));}
  auto* q=static_cast<const uint8_t*>(quality.mapped);out.insert(out.end(),q,q+groups*32);return out;
 }
};
std::vector<uint32_t> readWords(const std::filesystem::path& source){
 std::ifstream file(source,std::ios::binary|std::ios::ate);if(!file)throw std::runtime_error("source SPIR-V");auto bytes=file.tellg();if(bytes<20||bytes%4)throw std::runtime_error("SPIR-V size");std::vector<uint32_t> words(size_t(bytes)/4);file.seekg(0);file.read(reinterpret_cast<char*>(words.data()),bytes);if(!file)throw std::runtime_error("SPIR-V read");return words;
}
void test(const std::filesystem::path& source){
 W=37;H=19;Test t;auto words=readWords(source);
 unsigned cases=0;size_t checked=0;
 for(float fallback:{.28f,.8f,1.f})for(uint32_t dilation:{0u,1u}){
  auto old=reference(fallback,dilation);dxvk_capture::GenerateSpecialization spec(fallback,dilation);
  VkPipeline a=t.make(old.data(),old.size()*4,nullptr),b=t.make(words.data(),words.size()*4,&spec.info);
  for(bool provider:{false,true})for(uint32_t flags:{0u,1u|2u|8u|16u|32u}){
   Params p{};for(unsigned n=0;n<6;++n)for(unsigned i=0;i<4;++i)p.rows[n*16+i*5]=1;
   p.flags[0]=W;p.flags[1]=H;p.flags[2]=flags;p.flags[3]=flags;p.thresholds[2]=provider?1.f:0.f;
   auto x=t.run(a,p),y=t.run(b,p);
   if(x!=y){auto mismatch=std::mismatch(x.begin(),x.end(),y.begin());throw std::runtime_error("FG parity mismatch case "+std::to_string(cases)+" byte "+std::to_string(mismatch.first-x.begin()));}
   checked+=x.size();++cases;
   // Both identity directions exercise the fused branch; on provider export
   // the direct flag must never affect any output.
   for(unsigned n=0;n<2;++n)for(unsigned i=0;i<4;++i)p.directRows[n*16+i*5]=1;
   p.flags[2]|=64u;
   auto fused=t.run(b,p);
   if(fused!=y)throw std::runtime_error("identity direct-path output changed");
  }
  vkDestroyPipeline(t.d.device,a,nullptr);vkDestroyPipeline(t.d.device,b,nullptr);
 }
 if(validationErrors.load())throw std::runtime_error("Vulkan validation errors");
 std::cout<<"FG specialization parity: "<<cases<<" cases "<<checked<<" bytes equal, zero validation errors\n";
}
void directTest(const std::filesystem::path& source){
 W=32;H=32;Test t;auto words=readWords(source);
 dxvk_capture::GenerateSpecialization spec(.28f,1);
 auto pipe=t.make(words.data(),words.size()*4,&spec.info);
 size_t checked=0;
 for(bool prev:{false,true})for(auto shift:std::array<std::array<int,2>,3>{{{0,0},{4,-2},{-3,5}}})for(bool positiveW:{false,true}){
  Params p{};for(unsigned n=0;n<6;++n)for(unsigned i=0;i<4;++i)p.rows[n*16+i*5]=1;
  p.flags[0]=W;p.flags[1]=H;p.flags[3]=prev?64u:0u;
  // Deliberately distinct directions: verify correct matrix selection.
  for(unsigned n=0;n<2;++n){auto* m=p.directRows+n*16;m[0]=m[5]=m[10]=1;m[15]=positiveW?1.f:-1.f;
   m[3]=2.f*float(n?-shift[0]:shift[0])/W;m[7]=-2.f*float(n?-shift[1]:shift[1])/H;}
  auto out=t.run(pipe,p);
  const int dx=prev?-shift[0]:shift[0],dy=prev?-shift[1]:shift[1];
  const size_t motionOffset=t.pixels*12;
  for(size_t i=0;i<t.pixels;++i){
   int x=int(i%W),y=int(i/W),px=x+dx,py=y+dy;
   bool ok=positiveW&&i%23!=0&&px>=0&&py>=0&&px<int(W)&&py<int(H);
   float actual[2];std::memcpy(actual,out.data()+motionOffset+8*i,8);
   if(!std::isfinite(actual[0])||!std::isfinite(actual[1])||
      std::abs(actual[0]-(ok?float(dx):-999.f))>.001f||
      std::abs(actual[1]-(ok?float(dy):-999.f))>.001f)
    throw std::runtime_error("direct projection mismatch "+std::to_string(i));
   ++checked;
  }
 }
 vkDestroyPipeline(t.d.device,pipe,nullptr);
 if(validationErrors.load())throw std::runtime_error("Vulkan validation errors");
 std::cout<<"Direct camera helper: "<<checked<<" projections, zero mismatches, zero validation errors\n";
}
}
int main(int argc,char** argv){try{if(argc!=3)throw std::runtime_error("usage: semantic-generate-parity source.spv probe.spv");test(argv[1]);directTest(argv[2]);return 0;}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
