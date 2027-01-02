// SPDX-License-Identifier: MIT
// Isolated Windows DXVK device + pinned HEV2 Host manager, no game/Steam.
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include "m129_host.h"
#include "hev2_route.h"
#include "../tools/hev2/session.h"
#include "../tools/hev2/read.h"
#include "../tools/hev2/worker_blit.h"
#include "../tools/hev2/output_read.h"
#include <cassert>
#include <algorithm>
#include "../tools/core/held_pair.h"
#include "../tools/core/source_clock.h"
#include "../tools/core/submit_budget.h"
#include "../tools/hev2/idle_clock.h"
#include "../tools/core/deferred.h"
#include "../tools/hev2/display.h"
#include "../tools/hev2/draw_window.h"
#include <cstdio>
#include <cstdlib>
#include <thread>
#include "c52_output.h"
using namespace ldb_host;
using namespace ldgf::hev2;
namespace {
void check(bool ok,const char* what){
 if(!ok){std::fprintf(stderr,"FAILED %s\n",what);std::exit(2);}
}
#define OK(call) do{auto rc=(call);if(rc!=0){std::fprintf(stderr,"%s -> %08x\n",#call,unsigned(rc));std::exit(3);}}while(0)
constexpr uint64_t publisher=0x5133;
const LDBExchangeV2* ex;
const LDBGpuApi* api;
IDirect3DTexture9* texture;
IDirect3DSurface9* depthTarget;
unsigned depthFormat;
IDirect3DSurface9* drawDepth{};
constexpr unsigned depthBytes=64*64*4;
IDirect3DResource9* published(){
 if(depthTarget)return depthTarget;
 return texture;
}
ReadSlot slot;
uint64_t rendered,gen;
unsigned consumed;
bool closePass=false;
ldgf::hev2::Display displayProbe;
std::atomic<uint64_t> expectedRenderIds[49]{};
std::atomic<uint64_t> seen{};
std::atomic<unsigned> unmatchedOrigins{},extra{};
std::atomic<unsigned> switched{};
bool burst75=false,eligible75=false,current107=false;
bool compose104{};
IDirect3DSurface9* ui104{};
bool overlay93{},occlusion95{},visible106{};
unsigned rows106{},saved106{},cold106{};
unsigned visible95{},occluded95{},distractor95{};
uint64_t sealed93{};
bool recover129{};
unsigned breaks129{},continuations129{};
unsigned lead128{};
bool spin134{},hold135{};
unsigned workers140=2;
unsigned held138=3,blocked138{};
bool flow139{};
unsigned native134[9]{},bank134[4]{},retired134{},reused134{},busy134{},cuts134{},verified134{};
bool stop134{};

unsigned offset123{},latePairs123{};
bool rolling91{},skip91{},paced119{};
unsigned first134(){return 13+offset123-lead128;}
uint64_t starts119[9]{},ready119[8]{},deadline119[8]{};
std::atomic<uint64_t> wsi119[8]{};
std::atomic<unsigned> offered119{},shown119{};
unsigned attempts119{},drove119{},pre119{},pending121{},polled121{},published121{};
uint64_t expected121[8]{},origin121[8]{};
bool reject74=false,idleTest70=false,noIdle71=false,late72=false;
std::atomic<bool> sent72{};
std::atomic<unsigned> order70{};
std::atomic<uint64_t> queue73[3]{};
uint64_t start73{},native73{},proof73{},stop73{};
unsigned fps73{};
struct Budget78 {
 uint64_t begin{},issue{},record{},recordEnd{},issued{},beforeEnd{},copies{},copied{},native{},returned{};
} trace78;
struct Submit80{
 uint64_t before[48]{},inside[48]{},after[48]{},enter{},record{},leave{};
 unsigned n{};
 void finish(){
  auto end=idleNs();
  assert(n<48&&enter&&enter<=record&&record<=leave&&leave<=end);
  before[n]=record-enter;inside[n]=leave-record;after[n]=end-leave;++n;
 }
 void report(){
  if(!n)return;
  auto mid=(n-1)/2;
  for(auto* v:{before,inside,after})std::sort(v,v+n);
  std::printf("C80_NS n=%u pre50=%llu record50=%llu post50=%llu premax=%llu recordmax=%llu postmax=%llu\n",
    n,before[mid],inside[mid],after[mid],before[n-1],inside[n-1],after[n-1]);
 }
} phases80;
bool overlap100{},saved103{},early105{};
uint64_t stamp105{},middle105{};
ldgf::core::Source bridge105{};
struct Snapshot100 {
 ldgf::core::Snapshot lease;
 ldgf::core::SavedInput active{};
 LDBGpuIdentity ids[2]{};
 unsigned copied{},replayed{},discarded{},busy{};
} snap100;
bool rate77{},guard83{},measured94{},delayed96{},adjacent96{},complete96{};
ldgf::core::SourceClock clock94;
unsigned noDelta94{},first94{};
ldgf::core::SubmitBudget budget83;
void verify83(){
 ldgf::core::SubmitBudget b;
 assert(!b.admit(0,1,4000000)&&!b.admit(1,2000001,4000000));
 for(unsigned n:{2u,4u,8u,8u}){
  assert(b.admit(1,2,4000000));b.submitted(1000002);
  for(unsigned i=0;i<n;++i)assert(!b.admit(1,2,4000000));
 }
 for(unsigned i=0;i<9;++i){assert(b.admit(1,2,4000000));b.submitted(22);}
 assert(b.admit(1,2,4000000));b.submitted(1000002);
 assert(!b.admit(1,2,4000000)&&!b.admit(1,2,4000000)&&b.admit(1,2,4000000));
 assert(b.blocked==24&&b.over==5&&b.late==2);
}
unsigned control79{}; // 0 FFX, 1 native endpoints only, 2 capture only
uint64_t periods79[47]{},host79[48]{};
struct Stage99{uint64_t before,after,native,returned;} stages99[48]{};
uint64_t period77{},arrival77{},first77{},last77{};
unsigned overruns77{};

HANDLE timer76{};
uint64_t begin76{},wake76{};
bool ready76{};
int peek76(uint32_t ms){
 begin76=idleNs();
 if(timer76){
  LARGE_INTEGER due{};due.QuadPart=-10000LL*ms;
  assert(SetWaitableTimer(timer76,&due,0,nullptr,nullptr,FALSE));
  assert(WaitForSingleObject(timer76,1000)==WAIT_OBJECT_0);
 }else Sleep(ms);
 wake76=idleNs();return 0;
}
bool workerTest=false,bound55=false;
IDirect3DSurface9* activeRT{};
void observe(const ldb::DisplayIdentity& id){
 const auto& o=id.origin;
 if(paced119&&o.presentId>=first134()+1){
  if(o.presentId>16+offset123||o.mode<1||o.mode>2||o.revision||o.deviceId!=7||
     o.deviceGeneration!=gen||o.commandUid!=o.presentId||!id.acquireId||!id.source.outputFrameId||
     o.renderFrameId!=expectedRenderIds[o.presentId].load()){
   ++unmatchedOrigins;return;
  }
  if(o.mode==2){
   unsigned j=unsigned(o.presentId-1-first134()),bit=1u<<j;
   if(j>=2+lead128||!(offered119.load()&bit)||!(seen.load()&(1ull<<o.presentId))||
      (seen.load()&(2ull<<o.presentId))||(shown119.fetch_or(bit)&bit)){++unmatchedOrigins;return;}
   wsi119[j]=idleNs();++extra;return;
  }
 }else if(rolling91&&o.presentId>=14+offset123-lead128){
  unsigned n=order70.fetch_add(1);
  if(skip91&&n)++n;
  if(n>4+2*lead128||o.presentId!=14-lead128+n/2||o.mode!=1+n%2||o.revision||o.deviceId!=7||
     o.deviceGeneration!=gen||o.commandUid!=o.presentId||!id.acquireId||!id.source.outputFrameId||
     o.renderFrameId!=expectedRenderIds[o.presentId].load())++unmatchedOrigins;
  if(o.mode==2){++extra;return;}
 }else if(idleTest70&&o.presentId>=15+offset123){
  unsigned order=order70.fetch_add(1);
  if((noIdle71||(late72&&o.presentId==16&&order==1))&&order)++order; // A -> B without an idle output
  if(order<3)queue73[order]=idleNs();
  if(o.deviceId!=7||o.deviceGeneration!=gen||order>2||o.presentId!=(order==2?16:15)||
     o.commandUid!=o.presentId||o.mode!=(order==1?2:1)||o.revision||
     o.renderFrameId!=expectedRenderIds[o.presentId].load()||!id.acquireId||!id.source.outputFrameId)
   ++unmatchedOrigins;
  if(o.mode==2){++extra;return;}
 }
 if(workerTest&&o.mode==3&&o.deviceId==7&&o.deviceGeneration==gen&&o.presentId==15&&o.commandUid==15&&o.renderFrameId==expectedRenderIds[15].load()&&id.acquireId&&id.source.outputFrameId){
  if(o.revision==2)++switched;
  else if(o.revision||switched)++unmatchedOrigins;
  ++extra;return;
 }
 if(!o.presentId||o.presentId>16+offset123||o.commandUid!=o.presentId||o.deviceId!=7||o.mode!=1||
    !o.deviceGeneration||o.deviceGeneration!=gen||!o.renderFrameId||
    expectedRenderIds[o.presentId].load()!=o.renderFrameId||!id.acquireId||!id.source.outputFrameId){
  ++unmatchedOrigins;return;
 }
 uint64_t bit=1ull<<o.presentId;
 if(seen.fetch_or(bit)&bit)++unmatchedOrigins;
}
// Test-only control for DXVK 2.6.1 at 2b1a284. In that version transformImage
// calls spillRenderPass(false) before testing layout equality. An equal-layout
// marker is NOT a portable or guaranteed synchronization contract.
void materialize(IDirect3DDevice9* d){
 ldb_gpu::Ref<ldb_gpu::Device> dev;
 ldb_gpu::Ref<ldb_gpu::Texture> tex;
 OK(dev.query(d,ldb_gpu::deviceId));
 OK(tex.query(texture,ldb_gpu::textureId));
 uint32_t layout=0;
 OK(tex.p->image(nullptr,&layout,nullptr));assert(layout!=0);
 VkImageSubresourceRange only{VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
 dev.p->transition(tex.p,&only,layout,layout);
}
using Motion89=BOOL(WINAPI*)(uint64_t,unsigned,unsigned,PoseHistory::Anchor*);
Motion89 preview89{};
unsigned projected89{};
bool pinned87{};
const LDBGpuPinApi* pin87{};
LDBGpuIdentity ids87[2]{};
unsigned count87{};
BOOL WINAPI producerStart(const LDBHostV2* h){
 ex=static_cast<const LDBExchangeV2*>(h->queryInterface(LDB_EXCHANGE_V2,1));
 return ex!=nullptr;
}
void WINAPI produce(const Event* e){
 if(e->kind==BeforePresent){
  if(drawDepth)assert(ex->publish(10,drawDepth));
  if(closePass)materialize(e->device);
  assert(ex->publish(9,published())&&!ex->publish(9,published()));
  assert(!ex->read(publisher,9));
 }
}
BOOL WINAPI describe(uint32_t,Api* a){
 *a={sizeof(Api),2,publisher,LDB_CAP_EXCHANGE,0,LDB_EVENT_BIT(LDB_BEFORE_PRESENT),
     producerStart,produce,nullptr,nullptr};return TRUE;
}
// All Vulkan calls are obtained from the actual borrowed context. Resources
// owned by the test live across reads, input image handles never do.
struct Scratch58 {
VkCommandPool pool{};
VkCommandBuffer cmd{};
VkDeviceMemory memory{};
VkBuffer dst{};
uint32_t* pixel{};
 ReadSlot token;
 uint64_t render{};
 unsigned serial{},format{};
} main58,second58;
auto& pixel=main58.pixel;
bool dual58=false;
unsigned verified58=0,pairs58=0,last58=0;
#define VK(name) auto name=reinterpret_cast<PFN_##name>(lookup(instance,#name));assert(name)
#include "c53_private.h"
#include "c54_depth.h"
#include "c53_sdk.h"
// C60 repeated handoff. Second capture is immutable until SDK retirement.
PrivateImage53 saved59;
// Fixed gap control from the C62 trace. The DXVK device still presents every tick.
bool split65=false,stable65=false;
bool take65(unsigned i){return i%5==1||i%5==2;}
bool steady63=false,pair59=false,useSaved59=false;
unsigned retired59=0;
// One horizontal row across both silhouette edges, test harness only.
constexpr unsigned row61=depthBytes+8+320*192*12;
constexpr unsigned scd66=row61+320*8;
constexpr unsigned capacity61=scd66+4;
constexpr unsigned offset104=(capacity61+255)&~255u,before104=offset104+depthBytes;
Depth54 layer104[2];
unsigned uiSerial113{};
uint32_t reference104[2][320*192]{};
// The timed runs never inspect converted depth and motion on the CPU.
// Keep the raw depth input and one color row. Full verification stays in controls.
unsigned row81(){return burst75?depthBytes+8:row61;}
unsigned capacity81(){return compose104?before104+sizeof(reference104[0]):burst75?row81()+320*4+(visible106?3*320*8:offset123?320*4:0):capacity61;}
unsigned cuts66{},clear66{},cutMid66{},clearMid66{};
unsigned rows61{},different61{},newPixels61{},changed61{},mixed61{};
uint32_t previous61[320]{},priorInput61[320]{};
unsigned inputSerial61{};
uint32_t workerRows68[9][320]{};
unsigned interior62{},endpoint62{},outside62{};
// Fixture G is 85 behind the object and 255 inside. Integrate occupancy
// on each edge separately, including partially mixed pixels.
void edges62(const uint32_t* prev,const uint32_t* curr,const uint32_t* out,unsigned serial){
 auto left=5*(serial-1),right=left+50;
 auto green=[](uint32_t c){return int((c>>8)&255);};
 int lead=0,trail=0;
 for(unsigned x=0;x<320;++x){
  assert(green(prev[x])==(x>=left&&x<right?255:85));
  assert(green(curr[x])==(x>=left+5&&x<right+5?255:85));
  if(x>=left&&x<left+5)trail+=255-green(out[x]);
  if(x>=right&&x<right+5)lead+=green(out[x])-85;
 }
 // 850 = 5 pixels * 170 channel levels. Allow +/- one pixel around halfway.
 if(std::abs(lead-425)<=170&&std::abs(trail-425)<=170)++interior62;
 else if((std::abs(lead)<=85&&std::abs(trail)<=85)||
         (std::abs(lead-850)<=85&&std::abs(trail-850)<=85))++endpoint62;
 else ++outside62;
 std::printf("C62_EDGE serial=%u lead=%d trail=%d half=425 scale=170\n",serial,lead,trail);
}
ldgf::core::Deferred deferred60;
ldgf::core::Source prior60{},bound90{};
bool reading60=false,join69=false;
unsigned serial69[2]{},workerMid69{};
uint32_t inputs69[2][2][320]{};
#include "c52_final_probe.h"
DrawWindow window92;
FinalProbe taps92[2];
#include "c114_mesh.h"
void* WINAPI record(void* scratch,const LDBGpuContext* ctx,const LDBGpuImage* a,uint32_t count){
 if(late72)phases80.record=idleNs();
 if(late72&&sourceTick==15)trace78.record=phases80.record;
 auto& bank=scratch==&second58?second58:main58;
 auto& pool=bank.pool;auto& cmd=bank.cmd;auto& memory=bank.memory;
 auto& dst=bank.dst;auto& pixel=bank.pixel;
 auto instance=(VkInstance)ctx->instance;auto device=(VkDevice)ctx->device;
 auto lookup=reinterpret_cast<PFN_vkGetInstanceProcAddr>(ctx->getInstanceProcAddr);
 if(!pool)std::printf("borrow format=%u layout=%u usage=%u samples=%u\n",a->format,a->layout,a->usage,a->samples);
 if(depthTarget)depthFormat=a->format;
 const bool blend=compose104&&(sourceTick==13||sourceTick==14);
 if(drawDepth){
  if(count!=(blend?3u:2u)||a[1].samples!=1||a[1].width!=64||a[1].height!=64||a[1].image==a->image||
    !(a[1].usage&VK_IMAGE_USAGE_TRANSFER_SRC_BIT)||a[1].layers!=1||a[1].mipLevels!=1||
    (a[1].format!=VK_FORMAT_D24_UNORM_S8_UINT&&a[1].format!=VK_FORMAT_D32_SFLOAT_S8_UINT))return nullptr;
  depthFormat=a[1].format;
 }
 if(blend&&(a[2].format!=VK_FORMAT_B8G8R8A8_UNORM||a[2].width!=64||a[2].height!=64||a[2].samples!=1||a[2].layers!=1||a[2].mipLevels!=1||!a[2].layout||!(a[2].usage&VK_IMAGE_USAGE_TRANSFER_SRC_BIT)||!a[2].image||a[2].image==a[0].image||a[2].image==a[1].image))return nullptr;
 if(count!=(blend?3u:drawDepth?2u:1u)||a->samples!=1||a->width!=64||a->height!=64||a->layers!=1||a->mipLevels!=1||
    !(a->usage&VK_IMAGE_USAGE_TRANSFER_SRC_BIT)||
    (depthTarget?(a->format!=VK_FORMAT_D24_UNORM_S8_UINT&&a->format!=VK_FORMAT_D32_SFLOAT_S8_UINT):a->format!=VK_FORMAT_B8G8R8A8_UNORM))return nullptr;
 if(!pool){
  VK(vkCreateCommandPool);VK(vkAllocateCommandBuffers);VK(vkCreateBuffer);VK(vkGetBufferMemoryRequirements);
  VK(vkGetPhysicalDeviceMemoryProperties);VK(vkAllocateMemory);VK(vkBindBufferMemory);VK(vkMapMemory);
  VkCommandPoolCreateInfo pi{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pi.queueFamilyIndex=ctx->queueFamily;OK(vkCreateCommandPool(device,&pi,nullptr,&pool));
  VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ai.commandPool=pool;ai.commandBufferCount=1;ai.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  OK(vkAllocateCommandBuffers(device,&ai,&cmd));
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.size=capacity81();bi.usage=VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;OK(vkCreateBuffer(device,&bi,nullptr,&dst));
  VkMemoryRequirements req{};vkGetBufferMemoryRequirements(device,dst,&req);
  VkPhysicalDeviceMemoryProperties props{};vkGetPhysicalDeviceMemoryProperties((VkPhysicalDevice)ctx->physicalDevice,&props);
  VkMemoryAllocateInfo ma{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  ma.allocationSize=req.size;
  constexpr auto flags=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
  for(;ma.memoryTypeIndex<props.memoryTypeCount;++ma.memoryTypeIndex)
   if((req.memoryTypeBits&(1u<<ma.memoryTypeIndex))&&
      (props.memoryTypes[ma.memoryTypeIndex].propertyFlags&flags)==flags)break;
  assert(ma.memoryTypeIndex<props.memoryTypeCount);
  OK(vkAllocateMemory(device,&ma,nullptr,&memory));OK(vkBindBufferMemory(device,dst,memory,0));
  void* ptr=nullptr;OK(vkMapMemory(device,memory,0,capacity81(),0,&ptr));pixel=static_cast<uint32_t*>(ptr);
 }
 VK(vkResetCommandPool);VK(vkBeginCommandBuffer);VK(vkEndCommandBuffer);
 VK(vkCmdPipelineBarrier);VK(vkCmdCopyImageToBuffer);
 OK(vkResetCommandPool(device,pool,0));
 VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
 OK(vkBeginCommandBuffer(cmd,&begin));
 VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
 b.image=(VkImage)a->image;b.subresourceRange={VkImageAspectFlags(depthTarget?VK_IMAGE_ASPECT_DEPTH_BIT|VK_IMAGE_ASPECT_STENCIL_BIT:VK_IMAGE_ASPECT_COLOR_BIT),0,1,0,1};
 b.srcQueueFamilyIndex=b.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED;
 b.oldLayout=VkImageLayout(a->layout);b.newLayout=VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
 b.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT;b.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
 vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&b);
 VkBufferImageCopy region{};region.imageSubresource={VkImageAspectFlags(depthTarget?VK_IMAGE_ASPECT_DEPTH_BIT:VK_IMAGE_ASPECT_COLOR_BIT),0,0,1};
 if(drawDepth){
  VkImageMemoryBarrier z=b;
  z.image=(VkImage)a[1].image;z.oldLayout=VkImageLayout(a[1].layout);
  z.subresourceRange.aspectMask=VK_IMAGE_ASPECT_DEPTH_BIT|VK_IMAGE_ASPECT_STENCIL_BIT;
  vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&z);
  VkBufferImageCopy depthCopy{};depthCopy.imageSubresource={VK_IMAGE_ASPECT_DEPTH_BIT,0,0,1};
  depthCopy.imageExtent={64,64,1};
  if(useSaved59){
   VK(vkCmdCopyBuffer);
   VkMemoryBarrier sync59{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
   sync59.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;sync59.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
   vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,1,&sync59,0,nullptr,0,nullptr);
   VkBufferCopy copy{0,0,depthBytes};
   vkCmdCopyBuffer(cmd,second58.dst,dst,1,&copy);
  }else vkCmdCopyImageToBuffer(cmd,z.image,z.newLayout,dst,1,&depthCopy);
  std::swap(z.oldLayout,z.newLayout);z.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
  z.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;
  vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,nullptr,0,nullptr,1,&z);
  region.bufferOffset=depthBytes;
 }
 VkImage source59=b.image;
 if((pair59||overlap100)&&scratch==&second58)saved59.produce(cmd,b.image);
 if(useSaved59){
  assert(saved59.recorded&&scratch==&slot&&depthFormat==second58.format);
  VkImageMemoryBarrier old=b;old.image=source59=saved59.image;
  old.oldLayout=VK_IMAGE_LAYOUT_GENERAL;
  vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&old);
 }
 if(sdkMode&&scratch!=&second58){
  if(drawDepth&&!unpack54.bound)unpack54.bind(*ctx,dst);
  auto* retain69=join69&&useSaved59&&retired59<2?&privateImages[retired59]:nullptr;
  sdk53.run(cmd,source59,useSaved59?second58.serial:sourceTick,retain69);
  if(blend){
   unsigned k=sourceTick-13;
   assert(privateImages[k].recorded&&uiSerial113==sourceTick&&(k||sealed93==rendered));
   if(!layer104[k].bound)layer104[k].bind(*ctx,dst,offset104);
   VkImageMemoryBarrier u=b;u.image=(VkImage)a[2].image;u.oldLayout=VkImageLayout(a[2].layout);
   vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&u);
   VkBufferImageCopy ui{};ui.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
   ui.imageExtent={64,64,1};ui.bufferOffset=offset104;
   vkCmdCopyImageToBuffer(cmd,u.image,u.newLayout,dst,1,&ui);
   std::swap(u.oldLayout,u.newLayout);u.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;u.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;
   vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,nullptr,0,nullptr,1,&u);
   VkMemoryBarrier sync{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
   sync.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT;sync.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
   vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,1,&sync,0,nullptr,0,nullptr);
   ui.imageExtent={320,192,1};ui.bufferOffset=before104;
   vkCmdCopyImageToBuffer(cmd,privateImages[k].image,VK_IMAGE_LAYOUT_GENERAL,dst,1,&ui);
   sync.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT|VK_ACCESS_MEMORY_READ_BIT;
   sync.dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT;
   vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&sync,0,nullptr,0,nullptr);
   layer104[k].dispatch(cmd,64,0.f);
  }
  if(drawDepth){
   VkMemoryBarrier readDepth{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
   readDepth.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT;readDepth.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
   vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,1,&readDepth,0,nullptr,0,nullptr);
   VkBufferImageCopy r{};r.bufferOffset=depthBytes+4;
   r.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};r.imageExtent={320,192,1};
   if(!burst75){
   vkCmdCopyImageToBuffer(cmd,sdk53.depth.image,VK_IMAGE_LAYOUT_GENERAL,dst,1,&r);
   r.bufferOffset+=320*192*4+4; // RG32F requires an 8-byte texel offset
   vkCmdCopyImageToBuffer(cmd,sdk53.motion.image,VK_IMAGE_LAYOUT_GENERAL,dst,1,&r);
   }
   if(visible106){
    for(unsigned k=0;k<3;++k){
     VkBufferImageCopy sample=r;
     sample.bufferOffset=row81()+320*4+k*320*8;
     sample.imageOffset={0,k==0?36:k==1?60:132,0};sample.imageExtent={320,1,1};
     vkCmdCopyImageToBuffer(cmd,sdk53.motion.image,VK_IMAGE_LAYOUT_GENERAL,dst,1,&sample);
    }
   }
   if(overlap100||pair59||steady63||(sdk54&&workerTest&&sourceTick>=sdk53.firstOutput-1&&sourceTick<=sdk53.firstOutput+1+lead128)){
    // The legacy worker control starts SDK numbering at 2. Only
    // source-numbered modes participate in the scene-change comparison.
    if((steady63||pair59)&&sdk53.copyScd)
     assert(sdk53.copyScd(sdk53.handle,cmd,sdk53.lastSerial,dst,scd66));
    VkImageMemoryBarrier src=b;src.image=sdk53.color.image;
    src.oldLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    src.srcAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&src);
    r.bufferOffset=burst75?row81():row61+320*4;r.imageOffset={0,36,0};r.imageExtent={320,1,1};
    vkCmdCopyImageToBuffer(cmd,src.image,src.newLayout,dst,1,&r);
    std::swap(src.oldLayout,src.newLayout);std::swap(src.srcAccessMask,src.dstAccessMask);
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,nullptr,0,nullptr,1,&src);
   }
   if(offset123&&sdk53.pending127){
    VkBufferImageCopy test{};
    test.bufferOffset=row81()+320*4;
    test.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1};
    test.imageOffset={0,36,0};test.imageExtent={320,1,1};
    vkCmdCopyImageToBuffer(cmd,privateImages[sdk53.bank127].image,VK_IMAGE_LAYOUT_GENERAL,dst,1,&test);
   }
   if((useSaved59&&!burst75)||steady63){
    r.bufferOffset=row61;r.imageOffset={0,36,0};r.imageExtent={320,1,1};
    vkCmdCopyImageToBuffer(cmd,retain69?retain69->image:sdk53.result.image,VK_IMAGE_LAYOUT_GENERAL,dst,1,&r);
   }
  }
 }
 if(!sdk54&&gpuRoute&&sourceTick>=13&&sourceTick<=14)privateImages[sourceTick-13].produce(cmd,b.image);
 region.imageOffset={32,32,0};region.imageExtent={1,1,1};
 vkCmdCopyImageToBuffer(cmd,source59,b.newLayout,dst,1,&region);
 std::swap(b.oldLayout,b.newLayout);b.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;
 b.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;
 VkMemoryBarrier cpu{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
 cpu.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;cpu.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
 vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT|VK_PIPELINE_STAGE_HOST_BIT,
   0,1,&cpu,0,nullptr,1,&b);
 OK(vkEndCommandBuffer(cmd));
 if(late72)phases80.leave=idleNs();
 if(late72&&sourceTick==15)trace78.recordEnd=phases80.leave;
 return cmd;
}
// C56: single-slot backpressure. Only the harness drain may wait.
bool paced56=false;
uint64_t heldRender56{};
unsigned heldSerial56{},skipped56{},finished56{},busy56{};
void compare63(unsigned serial){
  auto* row=pixel+row61/4;
  if(rows61&&std::memcmp(row,previous61,sizeof(previous61)))++changed61;
  std::memcpy(previous61,row,sizeof(previous61));
  assert(inputSerial61+1==serial);
  auto before66=interior62;
  edges62(priorInput61,row+320,row,serial);
  if(sdk53.copyScd){
   auto mask=pixel[scd66/4]&15u;
   if(mask){++cuts66;cutMid66+=interior62-before66;}
   else {++clear66;clearMid66+=interior62-before66;}
   std::printf("C66_SCD serial=%u mask=%u midpoint=%u\n",serial,mask,interior62-before66);
  }
  unsigned a=0,b=0,novel=0;
  for(unsigned x=0;x<320;++x){
   auto actual=row[x]&0xffffffu;
   bool da=actual!=(priorInput61[x]&0xffffffu),db=actual!=(row[320+x]&0xffffffu);
   a+=da;b+=db;novel+=da&&db;
  }
  ++rows61;different61+=a&&b;newPixels61+=novel;
  mixed61+=novel>0;
}
bool finish56(IDirect3DDevice9* d){
 auto state=slot.poll(*api,d,7,gen);
 if(state==ReadState::Busy)return false;
 assert(slot.consume(7,gen,heldRender56)&&pixel&&heldSerial56);
 assert(pixel[4096]==0xff0055aeu+0x00090000u*(stable65?1u:heldSerial56));
 float z=0;
 if(depthFormat==VK_FORMAT_D24_UNORM_S8_UINT)z=float(pixel[0]&0xffffffu)/16777215.f;
 else std::memcpy(&z,pixel,4);
 assert(std::abs(z-(pacedSdk57?.875f:heldSerial56/32.f))<.00000015f);
 if(pacedSdk57){
  assert(sdk53.lastSerial==heldSerial56);
  const unsigned j=8*3*320+5*heldSerial56;
  float v,mv[2];std::memcpy(&v,pixel+4097+j,4);
  std::memcpy(mv,pixel+4098+320*192+2*j,8);
  if(stable65){
   // A constant background cannot encode frame identity. Verify the entire
   // foreground span on the captured source and its converted depth instead.
   for(unsigned x=0;x<320;++x){
    float depth;std::memcpy(&depth,pixel+4097+36*320+x,4);
    const bool fg=x>=5*heldSerial56&&x<5*(heldSerial56+10);
    assert(std::abs(depth-(fg?.75f:.875f))<.00000015f);
    assert(((pixel[row61/4+320+x]>>8)&255)==(fg?255u:85u));
   }
  }
  assert(v==.75f&&mv[0]==(sdk53.contiguous?-5.f:0.f)&&mv[1]==0);
 }
 if(reading60){
  assert(sdk53.contiguous&&deferred60.retireAfterRead(7,gen,heldRender56,heldSerial56));
  compare63(heldSerial56);
  if(join69&&retired59<2){
   auto& source=privateImages[retired59];assert(source.recorded&&!source.ready.load());
   serial69[retired59]=heldSerial56;
   std::memcpy(inputs69[retired59][0],priorInput61,sizeof(priorInput61));
   std::memcpy(inputs69[retired59][1],pixel+row61/4+320,sizeof(priorInput61));
   source.ready=true;
  }
  reading60=false;saved59.recorded=false;
  ++retired59;
 }
 if(pair59){
  std::memcpy(priorInput61,pixel+row61/4+320,sizeof(priorInput61));
  inputSerial61=heldSerial56;
 }
 ++finished56;heldSerial56=0;return true;
}
// Two independent capture slots. No concurrent use of FFX scratch.
// Retire oldest first so completion order never changes source order.
bool collect58(IDirect3DDevice9* d){
 for(unsigned n=0;n<2;++n){
  auto& b=(!main58.serial||(second58.serial&&second58.serial<main58.serial))?second58:main58;
  if(!b.serial)return true;
  if(b.token.poll(*api,d,7,gen)==ReadState::Busy)return false;
  assert(b.token.consume(7,gen,b.render)&&b.serial>last58);
  assert(b.pixel[4096]==0xff0055aeu+0x00090000u*b.serial);
  for(unsigned j=0;j<4096;j+=257){
   float z{};
   if(b.format==VK_FORMAT_D24_UNORM_S8_UINT)z=float(b.pixel[j]&0xffffffu)/16777215.f;
   else std::memcpy(&z,b.pixel+j,4);
   assert(std::abs(z-b.serial/32.f)<.00000015f);
  }
  pairs58+=last58&&b.serial==last58+1;last58=b.serial;
  ++verified58;b.serial=0;
 }
 return true;
}
// Reject crossed metadata before touching the actual HEV2 consumer.
// The positive control must still return exactly the two current surfaces.
void verifyBinding64(const Event& e,const LDBGpuApi& svc){
 Inputs in{};
 auto& a=in.camera;auto& b=in.stage;
 a.status=ldgf_bridge::F7EngineCameraReady;
 a.width=b.width=a.height=b.height=64;a.thread=b.thread=7;
 a.epoch=b.epoch=1;a.serial=b.serial=1;
 a.worldToView[0]=a.worldToScreen[0]=1.f;
 static unsigned hits=0;
 auto check=[](const Event&,const LDBGpuApi&,const ldgf::core::Source& k,
               IDirect3DSurface9* rt,IDirect3DSurface9* ds){
  assert(rt==activeRT&&ds==drawDepth&&k.serial==1);++hits;
 };
 assert(readBound(e,svc,in,check));
 ++a.serial;assert(!readBound(e,svc,in,check));--a.serial;
 ++a.thread;assert(!readBound(e,svc,in,check));--a.thread;
 ++a.epoch;assert(!readBound(e,svc,in,check));--a.epoch;
 ++a.width;assert(!readBound(e,svc,in,check));++b.width;
 assert(!readBound(e,svc,in,check));--a.width;--b.width;
 in.bad=true;assert(!readBound(e,svc,in,check));in.bad=false;
 assert(readBound(e,svc,in,check)&&hits==2);
 std::puts("C64_BIND_PASS rejected=6 valid=2 real_surfaces=1 fixture_metadata=1");
}
using Probe72=bool (*)(void*,uint64_t,uint64_t,uint64_t);
unsigned polls72{};
uint64_t submitted72{},inflight75{};
unsigned serial75{},finished75{};
bool fast108{},direct108{},fresh110{},near112{};
uint64_t captured110{};
unsigned dropped110{};
uint64_t source108{},reader108{};
bool proof72(void* device,uint64_t generation,uint64_t serial,uint64_t render){
 assert(!polls72++&&serial==(early105?13u:saved103?14u:15u)&&serial==sdk53.lastSerial&&generation==gen&&render==submitted72);
 if(direct108)assert(!reading60&&reader108==inflight75&&reader108<render);
 else if(saved103)assert(reading60&&snap100.active.source.serial==serial&&inflight75==(early105?middle105:render)&&snap100.active.render<inflight75);
 const bool done=slot.poll(*api,static_cast<IDirect3DDevice9*>(device),7,gen)==ReadState::Complete;
 proof73=idleNs();ready76=done;
 if(!done)return false;
 auto& src=privateImages[1];
 assert(src.recorded&&src.lease.publish({7,gen,render,15,0}));
 src.ready=true;return true;
}
bool collect75(IDirect3DDevice9* d){
 if(!serial75)return true;
 if(slot.poll(*api,d,7,gen)==ReadState::Busy)return false;
 assert(slot.consume(7,gen,inflight75)&&(control79||serial75==sdk53.lastSerial));
 if(offset123&&serial75<sdk53.firstOutput)sdk53.finish127(serial75,pixel+row81()/4+320);
 if(offset123&&serial75>24&&sdk53.contiguous)++latePairs123;
 if(paced119&&serial75>=first134()-1&&serial75<=14+offset123){
  std::memcpy(workerRows68[serial75+1-first134()],pixel+row81()/4,sizeof(workerRows68[0]));
  if(serial75>=first134()&&sdk53.contiguous)ready119[serial75-first134()]=idleNs();
 }
 if(!control79&&serial75>=sdk53.firstOutput&&serial75<=sdk53.firstOutput+1)std::memcpy(workerRows68[serial75-sdk53.firstOutput+1],pixel+row81()/4,sizeof(workerRows68[0]));
 if(visible106){
  // Visible strip, nearer occluder, unrelated surface at matching depth.
  for(unsigned k=0;k<3;++k)for(unsigned col=0;col<320;++col){
   float v[2];std::memcpy(v,pixel+row81()/4+320+2*(320*k+col),8);
   bool moving=sdk53.contiguous&&!k&&col/5>=serial75&&col/5<serial75+10;
   assert(v[0]==(moving?-5.f:0.f)&&v[1]==0.f);
  }
  rows106+=3;saved106+=reading60;
 }
 if(overlap100&&reading60){
  assert(sdk53.contiguous&&snap100.lease.retire(7,gen,inflight75,serial75));
  for(unsigned x=0;x<64;++x){
   auto raw=pixel[12*64+x];
   float z{};
   if(depthFormat==VK_FORMAT_D24_UNORM_S8_UINT)z=float(raw&0xffffffu)/16777215.f;
   else std::memcpy(&z,&raw,4);
   bool fg=x>=serial75&&x<serial75+10;
   assert(std::abs(z-(fg?.75f:.875f))<.00000015f);
   for(unsigned j=0;j<5;++j)assert(((pixel[row81()/4+5*x+j]>>8)&255)==(fg?255u:85u));
  }
  assert(sdk53.dx==snap100.active.dx*320.f/snap100.active.source.width);
  snap100.active={};
  ++snap100.replayed;reading60=false;saved59.recorded=false;
 }
 ++finished75;serial75=0;return true;
}
bool probe121(void* device,uint64_t generation,uint64_t serial,uint64_t render){
 if(generation!=gen||serial<first134()||serial>14+offset123||serial75!=serial||!sdk53.contiguous)return false;
 unsigned j=unsigned(serial-first134()),bit=1u<<j;
 if((polled121&bit)||render!=expected121[j]||origin121[j]!=(reading60?snap100.active.render:inflight75))return false;
 polled121|=bit;
 if(!collect75(static_cast<IDirect3DDevice9*>(device))||!ready119[j]||idleNs()>=deadline119[j])return false;
 auto& image=privateImages[j%workers140];
 assert(image.recorded&&image.lease.publish({7,gen,render,first134()+1+j,0}));
 image.ready=true;published121|=bit;
 return true;
}
void consumeBound(const Event& e,const LDBGpuApi& svc,const ldgf::core::Source& key,
                  IDirect3DSurface9* rt,IDirect3DSurface9* ds){
 assert(rt==activeRT&&ds==drawDepth&&key.serial==sourceTick&&key.generation==gen);
 if(sourceTick==1&&!paced56&&!sdkMode&&!control79)verifyBinding64(e,svc);
 bound90=key;
 if(mesh114&&sourceTick>=10&&sourceTick<=14)submit114(e.device,gen,e.renderFrameId);
 rendered=e.renderFrameId;api=&svc;
 if(control79==1){++skipped56;return;}
 if(paced119&&sourceTick>=first134()-1&&sourceTick<=14+offset123)starts119[sourceTick+1-first134()]=arrival77;
 if(paced119&&sourceTick==15+offset123){collect75(e.device);++skipped56;return;}
 if(near112&&sourceTick==14)source108=arrival77;
 if(fast108&&sourceTick==13)source108=arrival77;
 if(direct108&&sourceTick==15){++skipped56;return;}
 if(delayed96&&sourceTick==15){
  // No new submission in the target slot. Poll the original token once.
  adjacent96=serial75==14&&sdk53.contiguous&&sdk53.lastSerial==14;
  complete96=collect75(e.device)&&adjacent96;
  ++skipped56;return;
 }
 if(late72&&sourceTick==16+offset123){++skipped56;return;}
 if(burst75){
  if(measured94){
   sdk53.elapsed94=clock94.sample(key,arrival77);
   if(!sdk53.elapsed94){
    ++noDelta94;++skipped56;collect75(e.device);return;
   }
  }
  auto now83=guard83?idleNs():0;
  bool allow=!guard83||budget83.admit(sourceTick==1?now83:arrival77,now83,period77);
  // Separate stress profile. Leave two FIFO opportunities before A for
  // retiring older work. Collect without blocking. Preserve both originals.
  if(early105&&sourceTick==15){++skipped56;return;}
  if(early105&&sourceTick==12)stamp105=arrival77;
  const unsigned target=sdk53.firstOutput+1;
  if(saved103&&!fresh110&&sourceTick>=target-3&&sourceTick<target-1){
   collect75(e.device);++skipped56;return;
  }
  const bool captureB=saved103&&sourceTick==target&&serial75==target-1&&deferred60.empty()&&snap100.lease.empty();
  // Prefer the original B slot when A's GPU use is already retired.
  const bool free=(!captureB||fast108)&&collect75(e.device);
  // Always service in-flight tokens first. Under native pressure keep a
  // useful second half, but avoid immediately starting an unrelated pair.
  if(recover129&&sourceTick>2&&!second58.serial&&sdk53.lastSerial){
   const bool next=sdk53.lastSerial+1==sourceTick&&key.follows(prior60);
   const bool over=host79[sourceTick-2]>period77||idleNs()-arrival77>=period77/2;
   if(over&&!next&&free){++breaks129;++skipped56;return;}
   if(over&&next)++continuations129;
  }
  if(fast108&&captureB&&free&&allow&&key.follows(prior60)&&sdk53.lastSerial==target-1){
   direct108=true;reader108=rendered;
  }
  if(overlap100&&!free&&(sourceTick<=target-4||(fresh110&&sourceTick<target-unsigned(near112))||(saved103&&sourceTick==target)||(!saved103&&sourceTick<=12))&&serial75&&serial75+1==sourceTick&&
     key.follows(prior60)&&snap100.lease.empty()){
   if(!allow||(guard83&&!finished75)){
    if(!finished75)++cold106;
    ++skipped56;return;
   }
   // Snapshot B while A owns the only FFX context. Preserve B's own
   // pose and clock. The spare bank never records an FFX dispatch.
   PoseHistory::Anchor anchor{};
   assert(preview89(rendered,4097,1,&anchor)&&anchor.dy==0);

   auto& b=second58;

   phases80.enter=idleNs();
   OK(b.token.issue(svc,e.device,7,gen,rendered,rt,record,&b,ds,pin87,snap100.ids));
   phases80.finish();
   assert(snap100.ids[0].imageId&&snap100.ids[1].imageId&&
    snap100.ids[0].imageId!=snap100.ids[1].imageId&&
    snap100.ids[0].deviceGeneration==gen&&snap100.ids[1].deviceGeneration==gen);
   b.serial=sourceTick;b.render=rendered;b.format=depthFormat;
   auto& c=snap100.ids[0];auto& z=snap100.ids[1];
   assert(snap100.lease.bind(prior60,{key,7,rendered,c.imageId,c.storageGeneration,z.imageId,z.storageGeneration,
     anchor.entity,anchor.bone,anchor.x,anchor.y,anchor.dx,anchor.dy,sdk53.elapsed94}));
   if(guard83)budget83.submitted(idleNs());
   captured110=arrival77;
   ++snap100.copied;++skipped56;return;
  }
  if(!free||!allow){++skipped56;if(overlap100)++snap100.busy;return;}
  if(overlap100&&second58.serial){
   auto& b=second58;
   if(b.token.poll(svc,e.device,7,gen)==ReadState::Busy){++skipped56;++snap100.busy;return;}
   assert(b.token.consume(7,gen,b.render));
   assert(snap100.lease.completeCopy(7,gen,b.render));
   auto now110=idleNs();
   if(fresh110&&(sourceTick!=b.serial+1||!captured110||now110<captured110||
                 now110-captured110>=2*period77)){
    // The copy is complete and no reader owns it. Prefer the current
    // source and let SDK discontinuity handling invalidate old history.
    assert(snap100.lease.discard(7,gen,b.render));
    saved59.recorded=false;b.serial=0;++snap100.discarded;++dropped110;
   }else{
   assert(snap100.lease.borrow(7,rendered,key,sdk53.lastSerial,snap100.active));
   assert(snap100.active.source.serial==b.serial&&snap100.active.render==b.render);
   useSaved59=reading60=true;
   sdk53.elapsed94=snap100.active.ms;
   }
  }
  if(spin134){
   unsigned serial=useSaved59?second58.serial:sourceTick;
   if(serial>=first134()){
    unsigned bank=(serial-first134())%workers140;
    if(privateImages[bank].recorded){
     assert(!useSaved59);
     ++busy134;++skipped56;return;
    }
    bank134[bank]=serial;
   }
  }
  if(saved103&&!direct108&&sourceTick>=target&&!useSaved59){++skipped56;return;}
  if(overlap100&&!useSaved59)prior60=key;
  if(!first94)first94=sourceTick;
  inflight75=rendered;serial75=useSaved59?second58.serial:sourceTick;
 }
 if(split65&&!take65(sourceTick)){++skipped56;return;}
 if(dual58){
  if(sourceTick!=2)collect58(e.device);
  if(main58.serial&&second58.serial){++skipped56;return;}
  auto& b=main58.serial?second58:main58;
  OK(b.token.issue(svc,e.device,7,gen,rendered,rt,record,&b,ds));
  b.serial=sourceTick;b.render=rendered;b.format=depthFormat;++consumed;
  return;
 }
 if(paced56){
  if(pair59&&sourceTick<=12&&heldSerial56&&key.follows(prior60)&&deferred60.empty()){
   auto& b=second58;
   assert(heldSerial56==prior60.serial&&deferred60.begin(prior60,key,e.deviceId,rendered));
   OK(b.token.issue(svc,e.device,7,gen,rendered,rt,record,&b,ds));
   b.serial=sourceTick;b.render=rendered;b.format=depthFormat;
   ++skipped56;return;
  }
  // Deliberately withhold one poll to exercise native fallback deterministically.
  if(heldSerial56&&(sourceTick==2||!finish56(e.device))){
   ++skipped56;if(sourceTick!=2)++busy56;return;
  }
  if(second58.serial){
   auto& b=second58;
   if(b.token.poll(svc,e.device,7,gen)==ReadState::Busy){++skipped56;++busy56;return;}
   assert(b.token.consume(7,gen,b.render)&&sourceTick>b.serial);
   ldgf::core::Source original{};
   assert(deferred60.borrowAfterCopy(e.deviceId,b.render,rendered,key,original)&&original.serial==b.serial);
   reading60=true;
   useSaved59=true;
  }
  if(pair59&&!useSaved59)prior60=key;
  heldRender56=rendered;heldSerial56=useSaved59?second58.serial:sourceTick;
 }
 if(late72)phases80.enter=idleNs();
 if(late72&&sourceTick==15)trace78.issue=phases80.enter;
 if(pinned87){
  if(useSaved59){
   assert(overlap100&&snap100.active.entity==4097&&snap100.active.bone==1);
   if(visible106){
    auto& a=snap100.active;
    assert(a.x>=5&&a.x<60&&a.y>=8&&a.y<=56);
    unpack54.x95=unsigned(a.x)-5;unpack54.y95=unsigned(a.y)-8;
   }
   sdk53.dx=snap100.active.dx*320.f/snap100.active.source.width;assert(sdk53.dx==-5.f);++projected89;
  }else if(sdk54){
   PoseHistory::Anchor anchor{};
   assert(!preview89(rendered+1,4097,1,&anchor));
   bool valid=preview89(rendered,4097,1,&anchor)!=0;
   assert(valid==(sourceTick>1));
   sdk53.dx=valid?anchor.dx*320.f/key.width:0.f;
   assert(!valid||(anchor.dy==0&&sdk53.dx==-5.f));
   if((occlusion95||visible106)&&valid){
    // Only this fixture supplies a known rigid mesh and an orthographic
    // camera. A lone bone position does not identify game triangles.
    assert(anchor.x>=5&&anchor.x<60&&anchor.y>=8&&anchor.y<=56);
    unpack54.x95=unsigned(anchor.x)-5;unpack54.y95=unsigned(anchor.y)-8;
   }
   projected89+=valid;
  }
  LDBGpuIdentity current[2]{};
  if(!count87){
   assert(slot.issue(svc,e.device,7,gen+1,rendered,rt,record,&slot,ds,pin87,current)==E_INVALIDARG);
   assert(slot.phase()==ReadState::Free&&!current[0].imageId&&!current[1].imageId);
  }
  if(compose104&&(sourceTick==13||sourceTick==14)){
   LDBGpuIdentity ui{};
   OK(slot.issue(svc,e.device,7,gen,rendered,rt,record,&slot,ds,pin87,current,ui104,&ui));
   assert(ui.deviceGeneration==gen&&ui.imageId&&ui.imageId!=current[0].imageId&&ui.imageId!=current[1].imageId);
  }else OK(slot.issue(svc,e.device,7,gen,rendered,rt,record,&slot,ds,pin87,current));
  assert(current[0].imageId!=current[1].imageId);
  for(unsigned j=0;j<2;++j){
   auto& x=current[j];
   assert(x.deviceGeneration==gen&&x.imageId);
   if(count87)assert(ids87[j].imageId==x.imageId);
   ids87[j]=x;
  }
  ++count87;
 }else OK(slot.issue(svc,e.device,7,gen,rendered,rt,record,&slot,ds));
 ++consumed;
 if(guard83)budget83.submitted(idleNs());
 if(late72)phases80.finish();
 if(late72&&sourceTick==15)trace78.issued=idleNs();
 if(useSaved59){useSaved59=false;second58.serial=0;}
}
void consume(const Event& e,const LDBGpuApi& service,IDirect3DResource9* input){
 assert(input==published()&&gen==e.deviceGeneration);
 rendered=e.renderFrameId;api=&service;
 auto* other=drawDepth?ex->read(publisher,10):nullptr;
 assert(other==drawDepth);
 OK(slot.issue(service,e.device,7,gen,rendered,input,record,&slot,other));++consumed;
}
void closeResources(IDirect3DDevice9* d,Scratch58& b=main58){
 auto pool=b.pool;auto dst=b.dst;auto memory=b.memory;
 assert(pool&&!b.serial);
 LDBGpuContext c{};OK(api->context(d,&c));
 auto instance=(VkInstance)c.instance;auto device=(VkDevice)c.device;
 auto lookup=reinterpret_cast<PFN_vkGetInstanceProcAddr>(c.getInstanceProcAddr);
 VK(vkDestroyCommandPool);VK(vkUnmapMemory);VK(vkDestroyBuffer);VK(vkFreeMemory);
 vkDestroyCommandPool(device,pool,nullptr);vkUnmapMemory(device,memory);
 vkDestroyBuffer(device,dst,nullptr);vkFreeMemory(device,memory,nullptr);
}
}
int main(int argc,char** argv){
 bool replay=argc>3&&!std::strcmp(argv[3],"replay");
 sdk54=argc>3&&!std::strcmp(argv[3],"sdk54");
 join69=sdk54&&argc==4&&!std::strcmp(argv[2],"handoff");
 const bool fixed67=join69||sdk54&&argc==4&&!std::strcmp(argv[2],"recover-fixed");
 pair59=fixed67||sdk54&&argc==4&&!std::strcmp(argv[2],"recover");
 split65=sdk54&&argc==4&&!std::strcmp(argv[2],"split");
 stable65=fixed67||sdk54&&argc==4&&!std::strcmp(argv[2],"stable");
 steady63=(stable65&&!fixed67)||split65||sdk54&&argc==4&&!std::strcmp(argv[2],"steady");
 pacedSdk57=steady63||pair59||sdk54&&argc==4&&!std::strcmp(argv[2],"paced");
 gpuRoute=join69||(sdk54&&!pacedSdk57)||argc>3&&!std::strcmp(argv[3],"gpu");
 noIdle71=sdk54&&argc==4&&!std::strcmp(argv[2],"no-idle");
 if(sdk54&&argc==4)fps73=!std::strcmp(argv[2],"budget220")?220:!std::strcmp(argv[2],"budget160")?160:0;
 if(sdk54&&argc==4){
  control79=!std::strcmp(argv[2],"native160")?1:!std::strcmp(argv[2],"capture160")?2:0;
  if(control79){fps73=160;rate77=true;period77=6250000;}
  for(unsigned hz:{30u,45u,60u,160u,220u}){
   char name[24];std::snprintf(name,sizeof(name),"saved%u",hz);
   if(!std::strcmp(argv[2],name)){saved103=overlap100=measured94=true;fps73=hz;rate77=true;period77=1000000000ull/hz;}
   std::snprintf(name,sizeof(name),"recover%u",hz);
   if(!std::strcmp(argv[2],name))recover129=true;
   else{
    std::snprintf(name,sizeof(name),"hold%u",hz);
    if(!std::strcmp(argv[2],name))hold135=true;
    else{
     std::snprintf(name,sizeof(name),"ring%u",hz);
     if(!std::strcmp(argv[2],name))workers140=4;
     else std::snprintf(name,sizeof(name),"flow%u",hz);
     if(!std::strcmp(argv[2],name))flow139=true;
     else std::snprintf(name,sizeof(name),"wide%u",hz);
     if(!std::strcmp(argv[2],name))held138=5;
     else std::snprintf(name,sizeof(name),"spin%u",hz);
    }
    if(!std::strcmp(argv[2],name)){spin134=true;lead128=6;}
    else std::snprintf(name,sizeof(name),"long%u",hz);
   }
   if(!std::strcmp(argv[2],name))offset123=32;
   if(std::strcmp(argv[2],name))std::snprintf(name,sizeof(name),"dual%u",hz);
   if(!std::strcmp(argv[2],name)){paced119=fresh110=overlap100=measured94=true;fps73=hz;rate77=true;period77=1000000000ull/hz;}
   std::snprintf(name,sizeof(name),"near%u",hz);
   if(!std::strcmp(argv[2],name)){near112=fresh110=visible106=overlap100=measured94=true;fps73=hz;rate77=true;period77=1000000000ull/hz;}
   std::snprintf(name,sizeof(name),"fresh%u",hz);
   if(!std::strcmp(argv[2],name)){fresh110=fast108=saved103=visible106=overlap100=measured94=true;fps73=hz;rate77=true;period77=1000000000ull/hz;}
   std::snprintf(name,sizeof(name),"fast%u",hz);
   if(!std::strcmp(argv[2],name)){fast108=saved103=overlap100=measured94=true;fps73=hz;rate77=true;period77=1000000000ull/hz;}
   std::snprintf(name,sizeof(name),"visible%u",hz);
   if(!std::strcmp(argv[2],name)){visible106=overlap100=measured94=true;fps73=hz;rate77=true;period77=1000000000ull/hz;}
   std::snprintf(name,sizeof(name),"safe%u",hz);
   if(!std::strcmp(argv[2],name)){guard83=visible106=overlap100=measured94=true;fps73=hz;rate77=true;period77=1000000000ull/hz;}
   std::snprintf(name,sizeof(name),"early%u",hz);
   if(!std::strcmp(argv[2],name)){early105=saved103=overlap100=measured94=true;fps73=hz;rate77=true;period77=1000000000ull/hz;}
   std::snprintf(name,sizeof(name),"overlap%u",hz);
   if(!std::strcmp(argv[2],name)){overlap100=measured94=true;fps73=hz;rate77=true;period77=1000000000ull/hz;}
   std::snprintf(name,sizeof(name),"delayed%u",hz);
   if(!std::strcmp(argv[2],name)){delayed96=measured94=true;fps73=hz;rate77=true;period77=1000000000ull/hz;}
   std::snprintf(name,sizeof(name),"measured%u",hz);
   if(!std::strcmp(argv[2],name)){measured94=true;fps73=hz;rate77=true;period77=1000000000ull/hz;}
   std::snprintf(name,sizeof(name),"guard%u",hz);
   if(!std::strcmp(argv[2],name)){guard83=true;verify83();fps73=hz;rate77=true;period77=1000000000ull/hz;}
   std::snprintf(name,sizeof(name),"rate%u",hz);
   if(!std::strcmp(argv[2],name)){fps73=hz;rate77=true;period77=1000000000ull/hz;}
  }
 }
 if(rate77||sdk54&&argc==4&&(!std::strcmp(argv[2],"timer220")||!std::strcmp(argv[2],"timer160"))){
  if(!rate77)fps73=!std::strcmp(argv[2],"timer220")?220:160;
  // Test-only replacement for the synthetic empty FIFO wait. No global timer changes.
  timer76=CreateWaitableTimerExW(nullptr,nullptr,0x2,TIMER_MODIFY_STATE|SYNCHRONIZE);
  assert(timer76);
 }
 burst75=rate77||sdk54&&argc==4&&!std::strcmp(argv[2],"burst");
 sdk53.burst=burst75;
 late72=burst75||fps73||sdk54&&argc==4&&!std::strcmp(argv[2],"probe");
 if(offset123)sdk53.firstOutput=first134();
  if(early105)sdk53.firstOutput=12;
 if(late72&&!delayed96&&!saved103&&!paced119)sdk53.firstOutput=14;
 reject74=sdk54&&argc==4&&!std::strcmp(argv[2],"reject");
 skip91=sdk54&&!std::strcmp(argv[2],"rolling-miss");
 bool joint115=sdk54&&!std::strcmp(argv[2],"joint");
 compose104=joint115||sdk54&&!std::strcmp(argv[2],"compose");
 overlay93=compose104||sdk54&&!std::strcmp(argv[2],"overlay");
 mesh114=joint115||sdk54&&!std::strcmp(argv[2],"mesh");
 occlusion95=mesh114||sdk54&&!std::strcmp(argv[2],"occlusion");
 if(sdk54&&!std::strcmp(argv[2],"cycle")){lead128=6;sdk53.firstOutput=7;}
 rolling91=lead128||paced119||occlusion95||overlay93||skip91||(sdk54&&!std::strcmp(argv[2],"rolling"));
 idleTest70=rolling91||reject74||late72||noIdle71||sdk54&&argc==4&&!std::strcmp(argv[2],"idle");
 workerTest=idleTest70||join69||argc>2&&!std::strcmp(argv[2],"output");
 if(workerTest&&sdk54)stable65=true;
 sdkMode=(sdk54&&!control79)||argc>2&&!std::strcmp(argv[2],"sdk");
 closePass=argc>2&&!workerTest&&!sdkMode;
 const char* mode=argc>1?argv[1]:"draw";
 const auto use=[&](const char* s){return !std::strcmp(mode,s);};
 setvbuf(stdout,nullptr,_IONBF,0);
 auto backend=LoadLibraryW(L".\\d3d9vk_x64.dll");check(backend!=nullptr,"backend");
 auto create=reinterpret_cast<decltype(&Direct3DCreate9)>(GetProcAddress(backend,"Direct3DCreate9"));assert(create);
 pinned87=use("pin");bound55=use("bound")||pinned87;
 dual58=bound55&&argc==3&&!std::strcmp(argv[2],"dual");
 paced56=pair59||dual58||bound55&&(argc==3||pacedSdk57)&&!std::strcmp(argv[2],"paced");
 Entry entry;if(!bound55)assert(parse("Producer.dll",entry)&&ldb_host::bind(entry,nullptr,describe));
 initialize(true,[](const char* s){std::puts(s);});
 auto plugin=GetModuleHandleW(L"LDGF51.dll");assert(plugin&&live==(bound55?1:2));
 auto inspect=reinterpret_cast<void(WINAPI*)(Stats*)>(GetProcAddress(plugin,"Inspect51"));
 auto subscribe=reinterpret_cast<void(WINAPI*)(uint64_t,unsigned,Session::Borrow)>(GetProcAddress(plugin,"Subscribe51"));
 assert(inspect&&subscribe);if(bound55){
  auto bindRead=reinterpret_cast<void(WINAPI*)(BoundRead)>(GetProcAddress(plugin,"Bound55"));
  assert(bindRead);bindRead(consumeBound);
  if(pinned87){
   auto pins=reinterpret_cast<const LDBGpuPinApi*(WINAPI*)()>(GetProcAddress(plugin,"Pins87"));
   assert(pins);pin87=pins();
   if(mesh114){
    auto svc=reinterpret_cast<const LDBGpuBufferApi*(WINAPI*)()>(GetProcAddress(plugin,"Mesh114"));
    assert(svc);slices114=svc();assert(slices114);
   }
   if(overlay93){
    using Hook=void (*)(uint64_t,uint64_t,uint64_t,bool);
    auto install=reinterpret_cast<void(WINAPI*)(Hook)>(GetProcAddress(plugin,"MarkerHook93"));
    assert(install);
    install([](uint64_t generation,uint64_t frame,uint64_t serial,bool post){
     assert(serial==13);
     if(!post)assert(window92.arm(generation,frame));
     else{assert(window92.seal(generation,frame));sealed93=frame;}
    });
   }
   preview89=reinterpret_cast<Motion89>(GetProcAddress(plugin,"Motion89"));assert(preview89);
  }
 }else subscribe(publisher,9,consume);
 #define RESOLVE(sym) reinterpret_cast<sym##Fn>(GetProcAddress(backend,#sym "V2"))
 auto attachW=RESOLVE(LdbHev2RegisterWsi);
 auto detachW=RESOLVE(LdbHev2ReleaseWsi);
 auto attachP=RESOLVE(LdbHev2RegisterPass);
 auto detachP=RESOLVE(LdbHev2ReleasePass);
 assert(attachW&&detachW&&attachP&&detachP);
 ldb_host::setOrigin=reinterpret_cast<ldb_host::SetOrigin>(GetProcAddress(backend,"LdbHev2SetOriginV2"));
 assert(ldb_host::setOrigin);
 displayProbe.observe=observe;
 auto wsi=displayProbe.provider();
 assert(attachW(publisher,&wsi)==1);
 auto factory=create(D3D_SDK_VERSION);assert(factory);
 HWND window=CreateWindowW(L"STATIC",L"C51",WS_OVERLAPPEDWINDOW,0,0,320,240,nullptr,nullptr,nullptr,nullptr);
 assert(window);ShowWindow(window,SW_SHOW);
 D3DPRESENT_PARAMETERS pp{};pp.Windowed=TRUE;pp.SwapEffect=D3DSWAPEFFECT_DISCARD;
 pp.hDeviceWindow=window;pp.BackBufferWidth=(sdk54||replay)?320:128;pp.BackBufferHeight=(sdk54||replay)?192:96;
 pp.BackBufferFormat=D3DFMT_A8R8G8B8;pp.PresentationInterval=D3DPRESENT_INTERVAL_IMMEDIATE;
 IDirect3DDevice9* d=nullptr;
 OK(factory->CreateDevice(0,D3DDEVTYPE_HAL,window,D3DCREATE_SOFTWARE_VERTEXPROCESSING|(workerTest?D3DCREATE_MULTITHREADED:0),&pp,&d));
 dispatch(DeviceCreated,7,d,1);Stats stats{};inspect(&stats);gen=stats.generation;
 std::printf("capabilities gpu=%u request=%u grant=%u\n",stats.gpu,stats.requested,stats.granted);
 assert(stats.gpu&&stats.requested&&!stats.nativeWSI&&gen);
 LDBGpuContext context{};OK(ldb_gpu::context(d,&context));
 auto device=VkDevice(context.device);
 if(sdkMode)sdk53.init(context);
 if(pair59||overlap100)saved59.init(context);
 auto pass=displayProbe.finalPass();
 if(workerTest){
  if(gpuRoute)for(unsigned n=0;n<workers140;++n)privateImages[n].init(context,sdk54?VK_FORMAT_R8G8B8A8_UNORM:VK_FORMAT_UNDEFINED);
  if(idleTest70)for(unsigned j=0;j<(spin134?9u:rolling91?3u:2u);++j){
   auto& p=native70[j];p.endpoint70=true;p.init(&context,320,192);
  }
  for(auto& p:captures)if(&p<captures+workers140&&((rolling91&&!skip91)||!idleTest70||(!noIdle71&& &p==&captures[1])))p.init(&context,pp.BackBufferWidth,pp.BackBufferHeight);
  pass.base.record=[](void*,const LdbPassFrameV2* f)->VkCommandBuffer{
   auto& linked=*reinterpret_cast<const LdbLinkedFrameV2*>(f);
   if(rolling91&&linked.output.pass.stage!=LDB_PASS_FINAL){
    const auto& draw=linked.output.pass;
    if(!window92.matches(draw.operation)||(draw.stage!=LDB_PASS_BEFORE_DRAW&&draw.stage!=LDB_PASS_AFTER_DRAW))return nullptr;
    return taps92[draw.stage==LDB_PASS_AFTER_DRAW].capture(f,0);
   }
   if(!displayProbe.tracker.link(linked))return nullptr;
   ++displayProbe.links;
   auto& o=linked.output.origin;
   if(rolling91){
    if(o.deviceId!=7||o.deviceGeneration!=gen||o.presentId<14+offset123-lead128||o.presentId>16+offset123||
       o.commandUid!=o.presentId||o.revision||o.renderFrameId!=expectedRenderIds[o.presentId].load())return nullptr;
    unsigned j=unsigned(o.presentId-14-offset123+lead128);
    if(o.mode==1)return native70[spin134?j:j%3].capture(f,0);
    if(o.mode!=2||j>=2+lead128||(skip91&&!j))return nullptr;
    auto& lease=privateImages[j%workers140].lease;
    if(!lease.claim({o.deviceId,o.deviceGeneration,o.renderFrameId,o.presentId,0},f->token))return nullptr;
    auto& probe=captures[j%workers140];
    if(lead128&&!spin134&&j>=2){
     auto stale=probe.previous.load();
     assert(stale&&stale!=f->token&&!lease.retire(stale,false));
    }
    auto cmd=probe.capture(f,j%workers140);
    if(!cmd)lease.retire(f->token,false);
    return cmd;
   }
   if(idleTest70){
    if(o.deviceId!=7||o.deviceGeneration!=gen||o.presentId<15||o.presentId>16+offset123||
       o.commandUid!=o.presentId||o.revision||o.renderFrameId!=expectedRenderIds[o.presentId].load())return nullptr;
    if(o.mode==1)return native70[o.presentId-15].capture(f,0);
    if(noIdle71||o.mode!=2||o.presentId!=15)return nullptr;
    sent72=true;
    auto& lease=privateImages[1].lease;
    // An incorrect revision may not overwrite the valid A surface.
    if(!lease.claim({o.deviceId,o.deviceGeneration,o.renderFrameId,o.presentId,reject74?1u:0u},f->token)){
     if(!reject74)return nullptr;
     captures[1].endpoint70=true;
     return captures[1].capture(f,0);
    }
    assert(!reject74);
    auto cmd=captures[1].capture(f,1);
    if(!cmd)lease.retire(f->token,false);
    return cmd;
   }
   if(o.mode!=3||o.presentId!=15||(o.revision!=0&&o.revision!=2))return nullptr;
   if(o.deviceId!=7||o.commandUid!=15||o.deviceGeneration!=gen||o.renderFrameId!=expectedRenderIds[15].load())return nullptr;
   auto& lease=privateImages[o.revision==2].lease;
   if(gpuRoute&&!lease.claim({o.deviceId,o.deviceGeneration,o.renderFrameId,o.presentId,o.revision},f->token))return nullptr;
   auto cmd=captures[o.revision==2].capture(f,o.revision==2);
   if(gpuRoute&&!cmd)lease.retire(f->token,false);
   return cmd;
  };
  pass.base.retired=[](void*,uint64_t token,uint32_t done){
   if(gpuRoute)for(auto& src:privateImages)src.lease.retire(token,done==1);
   if(rolling91)for(auto& p:taps92)if(token&&token==p.token.load())p.status=done==1?1:2;
   for(auto& p:native70)if(token&&token==p.token.load())p.status=done==1?1:2;
   for(auto& p:captures)if(token&&token==p.token.load())p.status=done==1?1:2;
  };
 }
 LdbFilteredPassV2 filter92{};
 auto release92=reinterpret_cast<LdbReleaseRenderFn>(GetProcAddress(backend,"LdbHev2ReleaseRenderV2"));
 if(rolling91){
  for(auto& t:taps92){t.draw92=true;t.init(&context,64,64);}
  auto subscribe92=reinterpret_cast<LdbRegisterRenderFn>(GetProcAddress(backend,"LdbHev2RegisterRenderV2"));
  LdbRenderSink sink{sizeof(LdbRenderSink),2,LDB_RENDER_BIT(LDB_R_UP)|(mesh114?LDB_RENDER_BIT(LDB_R_INDEXED):0u),0,gen,nullptr,
   [](void*,const LdbRenderEvent* e){observe115(e);window92.observe(e);}};
  assert(subscribe92&&release92&&subscribe92(publisher,d,&sink)==1);
  filter92.stages=pass;
  filter92.stages.base.size=sizeof(filter92);filter92.stages.base.version=6;
  filter92.stages.stages|=LDB_PASS_BEFORE_DRAW|LDB_PASS_AFTER_DRAW;
  filter92.select=[](void*,uint64_t op)->uint32_t{return window92.select(op);};
 }
 assert(attachP(publisher,device,rolling91?&filter92.stages.base:&pass.base)==1);
 OK(d->CreateTexture(64,64,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&texture,nullptr));
 IDirect3DSurface9* s=nullptr;
 if(pinned87){
  assert(pin87);
  OK(d->CreateRenderTarget(64,64,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&s,nullptr));
 }else OK(texture->GetSurfaceLevel(0,&s));
 IDirect3DSurface9* src=nullptr;
 OK(d->CreateRenderTarget(64,64,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&src,nullptr));
 IDirect3DSurface9* back=nullptr;
 OK(d->GetRenderTarget(0,&back));
 IDirect3DSurface9 *alternative=nullptr,*initial=nullptr;
 ldgf::core::HeldPair pair90;
 IDirect3DSurface9* held70[5]{};
 auto arm70=reinterpret_cast<BOOL(WINAPI*)(const ldgf::core::IdlePlan*,void*,Probe72)>(GetProcAddress(plugin,"Prepare70"));
 if(idleTest70)for(unsigned n=0;n<(rolling91?held138:2u);++n)OK(d->CreateRenderTarget(320,192,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&held70[n],nullptr));
 auto publishRT=reinterpret_cast<BOOL(WINAPI*)(uint64_t,uint64_t,void*)>(GetProcAddress(plugin,"Update52"));
 auto prepare=reinterpret_cast<void(WINAPI*)(IDirect3DSurface9*,uint64_t)>(GetProcAddress(plugin,"Prepare52"));
 if(workerTest){
  pinOutput=reinterpret_cast<PinOutput>(GetProcAddress(backend,"LdbHev2PinOutputV2"));
  dropOutput=[](void* image){static_cast<IDirect3DSurface9*>(image)->Release();};
  outputSurface=reinterpret_cast<LDBOutputSurfaceV2>(GetProcAddress(backend,"LdbHev2OutputSurfaceV2"));
  assert(prepare&&pinOutput&&outputSurface&&publishRT);
  if(!idleTest70){
  OK(d->CreateRenderTarget(pp.BackBufferWidth,pp.BackBufferHeight,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&initial,nullptr));
  OK(d->ColorFill(initial,nullptr,0xff753322));
  OK(d->CreateRenderTarget(pp.BackBufferWidth,pp.BackBufferHeight,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&alternative,nullptr));
  if(replay){
   check(fixture52::upload(d,initial,"previous.rgba")&&fixture52::upload(d,alternative,"verified.rgba"),"output staging mismatch");
   std::puts("C52_OUTPUT_RT verified_pixels=122880 distinct_surfaces=2 cpu_fixture=1 live_generation=0");
  }else OK(d->ColorFill(alternative,nullptr,0xff34cd87));
  }
 }
 if(bound55||use("pair"))OK(d->CreateDepthStencilSurface(64,64,D3DFMT_D24S8,D3DMULTISAMPLE_NONE,0,FALSE,&drawDepth,nullptr));
 if(compose104){
  OK(d->CreateRenderTarget(64,64,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&ui104,nullptr));
  for(unsigned j=0;j<2;++j)layer104[j].init(context,privateImages[j].image,sdk53.motion.image,true);
 }
 if(drawDepth&&sdkMode)unpack54.init(context,sdk53.depth.image,sdk53.motion.image);
 if(use("depth")){
  assert(!closePass);
  OK(d->CreateDepthStencilSurface(64,64,D3DFMT_D24S8,D3DMULTISAMPLE_NONE,0,FALSE,&depthTarget,nullptr));
 }
 unsigned calls=0,wrong=0,previous=0,zero=0;
 for(unsigned i=1;i<=16+offset123;++i){
  if(rate77){
   // The test producer controls arrivals independently of GPU completion.
   auto now=idleNs();
   if(arrival77&&now<arrival77+period77){
    LARGE_INTEGER due{};due.QuadPart=-LONGLONG((arrival77+period77-now+99)/100);
    assert(SetWaitableTimer(timer76,&due,0,nullptr,nullptr,FALSE));
    assert(WaitForSingleObject(timer76,1000)==WAIT_OBJECT_0);
   }else if(arrival77)++overruns77;
   arrival77=idleNs();
   if(i>1)periods79[i-2]=arrival77-last77;
   if(!first77)first77=arrival77;
   last77=arrival77;
   sdk53.fixtureMs=1000.f/fps73;
  }
  // Service only completed work. A missed offer remains isolated until
  // detach when no final pass retirement is available.
  if(spin134&&i>first134()+1){
   for(unsigned k=0;k<workers140;++k){
    auto old=bank134[k];
    if(!old||i<=old+1||serial75==old)continue;
    auto& image=privateImages[k];auto& probe=captures[k];
    unsigned j=old-first134();
    if(offered119.load()&(1u<<j)){
     if(!image.lease.completed()||probe.status!=1)continue;
     edges62(workerRows68[j],workerRows68[j+1],probe.pixel+36*320,old);
     probe.verify(context,k,false,true);
     assert(image.lease.recycleCompleted());
     verified134|=1u<<j;++retired134;
    }else assert(!image.ready.load()&&!probe.token.load());
    image.recorded=false;image.ready=false;bank134[k]=0;++reused134;
   }
  }
  sourceTick=i;bound90={};
  DWORD color=0xff0055aeu+0x00090000u*(stable65?1u:i);
  float z=sdk54?0.875f:i/32.0f;
  if(depthTarget){
   OK(d->SetRenderTarget(0,s));
   OK(d->SetDepthStencilSurface(depthTarget));
   OK(d->Clear(0,nullptr,D3DCLEAR_ZBUFFER|D3DCLEAR_STENCIL,0,z,128+i));
   OK(d->SetDepthStencilSurface(nullptr));
   OK(d->SetRenderTarget(0,back));
  }else if(use("stretch")){
   OK(d->ColorFill(src,nullptr,color));
   OK(d->StretchRect(src,nullptr,s,nullptr,D3DTEXF_NONE));
  }else if(use("partial")){
   RECT region{1,1,63,63};OK(d->ColorFill(s,&region,color));
  }else if(use("full")){
   OK(d->ColorFill(s,nullptr,color));
  }else{
   OK(d->SetRenderTarget(0,s));
   if(use("clear")){
    OK(d->Clear(0,nullptr,D3DCLEAR_TARGET,color,1,0));
   }else{
    assert(use("draw")||drawDepth);
    if(drawDepth){
     OK(d->SetDepthStencilSurface(drawDepth));
     OK(d->SetRenderState(D3DRS_ZENABLE,D3DZB_TRUE));
     OK(d->SetRenderState(D3DRS_ZWRITEENABLE,TRUE));
     OK(d->Clear(0,nullptr,D3DCLEAR_ZBUFFER,0,1.f,0));
    }
    struct V {float x,y,z,w;DWORD diffuse;};
    V quad[]={{0,0,z,1,color},{64,0,z,1,color},{0,64,z,1,color},{64,64,z,1,color}};
    OK(d->BeginScene());
    OK(d->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE));
    OK(d->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE));
    OK(d->SetRenderState(D3DRS_LIGHTING,FALSE));
    OK(d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,quad,sizeof(V)));
    if(sdk54){
     const float left=float(i),right=left+10;
     V moving[]={{left,8,.75f,1,0xff00ff00},{right,8,.75f,1,0xff00ff00},
                 {left,24,.75f,1,0xff00ff00},{right,24,.75f,1,0xff00ff00}};
     if(occlusion95||visible106){
      V nearer[]={{0,18,.5f,1,color},{32,18,.5f,1,color},{0,22,.5f,1,color},{32,22,.5f,1,color}};
      V unrelated[]={{40,40,.75f,1,color},{48,40,.75f,1,color},{40,48,.75f,1,color},{48,48,.75f,1,color}};
      OK(d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,nearer,sizeof(V)));
      OK(d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,unrelated,sizeof(V)));
     }
     if(rolling91&&!overlay93&&i==13)assert(window92.arm(gen,i));
     if(mesh114&&i>=10&&i<=14){static_assert(sizeof(V)==20);draw114(d,moving);}
     else OK(d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,moving,sizeof(V)));
     if(rolling91&&!overlay93&&i==13)assert(window92.seal(gen,i));
    }
    OK(d->EndScene());
    if(drawDepth&&!bound55)OK(d->SetDepthStencilSurface(nullptr));
   }
   if(!bound55)OK(d->SetRenderTarget(0,back));
  }
  if(bound55){
   activeRT=s;
   ldgf_bridge::F7StageWitness stage{};stage.width=stage.height=64;stage.epoch=1;stage.serial=i;stage.thread=7;
   ldgf_bridge::F7EngineCameraWitness camera{};camera.width=camera.height=64;camera.epoch=1;camera.serial=i;camera.thread=7;
   camera.status=ldgf_bridge::F7EngineCameraReady;camera.worldToScreen[0]=camera.worldToView[0]=1;
   if(pinned87&&sdk54){
    using namespace ldgf_bridge;
    camera.worldToScreen[5]=camera.worldToScreen[15]=1.f;
    StudioDraw actor{};actor.view=100+i;actor.refEHandle=4097;actor.bones=2;
    actor.checksum=7;actor.clientClass=8;actor.handleStatus=6;actor.callerRva=0x6a35d;
    VerifiedPose packet{};packet.h.view=actor.view;packet.h.refEHandle=actor.refEHandle;
    packet.h.checksum=7;packet.h.bones=2;
    for(unsigned j:{0u,12u})packet.matrices[j]=packet.matrices[j+5]=packet.matrices[j+10]=1;
    // Known center of the controlled 10x16 foreground in a 64x64 source.
    packet.matrices[15]=(float(i)+5.f)/32.f-1.f;packet.matrices[19]=.5f;
    dispatchMessage(7,d,i,ldgf_bridge::Channel,StudioDrawType,&actor,sizeof(actor));
    dispatchMessage(7,d,i,ldgf_bridge::Channel,VerifiedPoseType,&packet,sizeof(packet.h)+96);
   }
   dispatchMessage(7,d,i,ldgf_bridge::Channel,ldgf_bridge::F7EngineCameraType,&camera,sizeof(camera));
   dispatchMessage(7,d,i,ldgf_bridge::Channel,ldgf_bridge::F7StageType,&stage,sizeof(stage));
   if((overlay93&&i==13)||(compose104&&(i==12||i==14))){
    // Independent controlled UI layer on a separate composited RT. Keep
    // the original scene RT untouched for pinned FSR input.
    OK(d->SetDepthStencilSurface(nullptr));OK(d->SetRenderTarget(0,back));
    OK(d->StretchRect(s,nullptr,src,nullptr,D3DTEXF_NONE));OK(d->SetRenderTarget(0,src));
    OK(d->SetRenderState(D3DRS_ZENABLE,D3DZB_FALSE));
    OK(d->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE));
    OK(d->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA));
    OK(d->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA));
    OK(d->SetRenderState(D3DRS_SCISSORTESTENABLE,TRUE));
    LONG left113=LONG(i-12)*4;
    RECT clip{left113,28,left113+16,36};OK(d->SetScissorRect(&clip));
    struct UI {float x,y,z,w;DWORD rgba;};
    UI ui[]={{0,0,0,1,0x80ffffff},{64,0,0,1,0x80ffffff},{0,64,0,1,0x80ffffff},{64,64,0,1,0x80ffffff}};
    ldgf_bridge::F7PreHudWitness m{};m.epoch=1;m.thread=7;m.serial=i;m.width=m.height=64;m.format=21;m.drawKind=3;
    OK(d->BeginScene());
    if(i==13)dispatchMessage(7,d,i,ldgf_bridge::Channel,ldgf_bridge::F7PreHudType,&m,sizeof(m));
    OK(d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,ui,sizeof(UI)));
    if(i==13)dispatchMessage(7,d,i,ldgf_bridge::Channel,c50::postType,&m,sizeof(m));
    OK(d->EndScene());
    if(compose104){
     uiSerial113=i;
     OK(d->SetRenderTarget(0,ui104));
     OK(d->ColorFill(ui104,nullptr,0));
     OK(d->SetRenderState(D3DRS_ALPHABLENDENABLE,FALSE));
     OK(d->SetScissorRect(&clip));
     OK(d->BeginScene());OK(d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,ui,sizeof(UI)));OK(d->EndScene());
    }
    OK(d->SetRenderState(D3DRS_SCISSORTESTENABLE,FALSE));
    OK(d->SetRenderState(D3DRS_ALPHABLENDENABLE,FALSE));
    OK(d->SetRenderState(D3DRS_ZENABLE,D3DZB_TRUE));
    OK(d->SetRenderTarget(0,s));OK(d->SetDepthStencilSurface(drawDepth));
   }
  }
  if(mesh114&&(i==10||i==11))rewrite117(i);
  if(late72&&i==15+offset123)start73=rate77?arrival77:idleNs();
  const bool measured=late72&&i==15+offset123;
  auto& marks99=stages99[i-1];
  if(measured94)marks99.before=idleNs();
  if(measured)trace78.begin=idleNs();
  dispatch(BeforePresent,7,d,i);
  if(measured)trace78.beforeEnd=idleNs();
  if(measured94)marks99.after=idleNs();
  if(overlay93&&i==13)assert(sealed93&&sealed93==rendered);
  if(noIdle71&&i==16)assert(!ldb_host::idle.callback&&!captures[1].token.load());
  if(bound55){
   OK(d->SetDepthStencilSurface(nullptr));OK(d->SetRenderTarget(0,back));
  }
  assert(consumed+skipped56==i&&(bound55||!ex->read(publisher,9)));
  if(measured)trace78.copies=idleNs();
  if(rolling91){
   if(i>=14-lead128&&!paced119)OK(d->StretchRect(held70[(i+lead128-14)%3],nullptr,back,nullptr,D3DTEXF_NONE));
  }else if(idleTest70&&i>=sdk53.firstOutput){
   if(i<=sdk53.firstOutput+1+lead128){
    unsigned index=i-sdk53.firstOutput;
    auto copy=d->StretchRect(s,nullptr,held70[index],nullptr,D3DTEXF_POINT);
    assert(pair90.copy(index,7,rendered,bound90,copy==S_OK));
   }
   if(i>=15&&!measured94)OK(d->StretchRect(held70[i-15],nullptr,back,nullptr,D3DTEXF_NONE));
  }
  if(measured&&!measured94)trace78.copied=idleNs();
  if(rolling91){
   if(flow139&&i<=first134()){
    // Explicit two-source delay, including the warm prefix. Only the
    // first source repeats twice. All pre-window work is ordered D3D9.
    auto index=[](unsigned serial){return (serial+held138*10-(first134()-1))%held138;};
    if(i<first134()-1)
     OK(d->StretchRect(s,nullptr,held70[index(i)],nullptr,D3DTEXF_POINT));
    unsigned srcSerial=i>2?i-2:1;
    OK(d->StretchRect(held70[index(srcSerial)],nullptr,back,nullptr,D3DTEXF_NONE));
   }
   if(paced119&&i>=first134()+1){
    unsigned j=i-1-first134();
    if(stop134)current107=true;
    if(j<2+lead128){
     ++attempts119;
     auto now=idleNs(),end=arrival77+period77;
     auto ageLimit=starts119[j]+3*period77;
     if(end>ageLimit)end=ageLimit;
     deadline119[j]=end;
     ldgf::core::IdlePlan plan{};
     bool within=!current107&&now+1000000ull<end;
     bool ready=within&&ready119[j]&&pair90.plan(bound90,7,rendered,i,ready119[j],end,plan);
     bool waiting=within&&!ready119[j]&&serial75==first134()+j&&sdk53.contiguous&&
       pair90.probeSaved(bound90,7,rendered,i,end,plan)&&
       plan.savedRender==(reading60?snap100.active.render:inflight75);
     bool eligible=ready||waiting;
     if(ready)pre119|=1u<<j;
     if(waiting){expected121[j]=rendered;origin121[j]=plan.savedRender;pending121|=1u<<j;}
     if(!j&&!flow139)current107=!eligible;
     if(eligible){
      if(ready){
       auto& src=privateImages[j%workers140];
       assert(src.recorded&&src.lease.publish({7,gen,rendered,i,0}));
       src.ready=true;published121|=1u<<j;
      }
      offered119.fetch_or(1u<<j);
      assert(arm70&&arm70(&plan,held70[j%held138],waiting?probe121:nullptr));
     }
    }
    if(spin134){
     native134[j]=current107?i:i-2;
     if(j)assert(native134[j]>native134[j-1]);
    }
    OK(d->StretchRect(current107?s:held70[j%held138],nullptr,back,nullptr,current107?D3DTEXF_POINT:D3DTEXF_NONE));
   }else if(i>=14-lead128&&i<=15&&!paced119){
    unsigned j=i-14+lead128;
    auto& src=privateImages[j%workers140];assert(src.ready.load()&&src.lease.publish({7,gen,rendered,i,0}));
    auto now=idleNs();ldgf::core::IdlePlan plan{};
    assert(pair90.plan(bound90,7,rendered,i,now,now+1000000000ull,plan));
    assert(arm70&&arm70(&plan,held70[j%held138],nullptr));
   }
   if(spin134&&!stop134&&i+1>=first134()+held138&&i<=14+offset123){
    unsigned prev=i+1-first134()-held138;
    if((hold135&&prev==0)||native70[prev].status!=1||((offered119.load()&(1u<<prev))&&!(verified134&(1u<<prev)))){
     blocked138=1u*unsigned(native70[prev].status!=1)+2u*unsigned((offered119.load()&(1u<<prev))&&!(verified134&(1u<<prev)))+4u*unsigned(hold135);
     stop134=true;++cuts134;
    }
   }
   if(!stop134&&i>=12+offset123-lead128&&i<=14+offset123){
    if(i>=14+offset123-lead128)assert(pair90.advance());
    auto hr=d->StretchRect(compose104?src:s,nullptr,held70[(i+lead128-12-offset123)%held138],nullptr,D3DTEXF_POINT);
    assert(pair90.copy(i==12+offset123-lead128?0:1,7,rendered,bound90,hr==S_OK));
   }
  }else if(idleTest70&&i==15+offset123){
   if(!late72){auto& src=privateImages[1];assert(src.ready.load()&&src.lease.publish({7,gen,rendered,i,0}));}
   else submitted72=rendered;
   auto now=idleNs();
   stop73=fps73?start73+1000000000ull/fps73:now+1000000000ull;
   ldgf::core::IdlePlan plan{};
   if(near112){
    auto limit=source108+2*period77;
    if(stop73>limit)stop73=limit;
    eligible75=source108&&now+1000000ull<stop73&&serial75==15&&!reading60&&
      inflight75==rendered&&sdk53.contiguous&&pair90.plan(bound90,7,rendered,i,0,stop73,plan);
    if(eligible75)assert(arm70&&arm70(&plan,held70[0],proof72));
   }else if(fast108){
    auto limit=source108+3*period77;
    if(stop73>limit)stop73=limit;
    eligible75=source108&&now+1000000ull<stop73&&serial75==14&&sdk53.contiguous&&
     pair90.probeSaved(bound90,7,rendered,i,stop73,plan)&&
     (direct108?(!reading60&&inflight75==reader108&&plan.savedRender==reader108):
      (reading60&&inflight75==rendered&&plan.savedRender==snap100.active.render));
    if(eligible75)assert(arm70&&arm70(&plan,held70[0],proof72));
   }else if(early105){
    auto ageLimit=stamp105+4*period77;
    if(stop73>ageLimit)stop73=ageLimit;
    eligible75=stamp105&&now<stop73&&serial75==13&&reading60&&sdk53.contiguous&&
      inflight75==middle105&&pair90.probeEarly(bound90,7,rendered,i,stop73,bridge105,middle105,
       middle105!=0,plan)&&plan.savedRender==snap100.active.render;
    if(eligible75)assert(arm70&&arm70(&plan,held70[0],proof72));
   }else if(saved103){
    eligible75=serial75==14&&reading60&&sdk53.contiguous&&inflight75==rendered&&
     pair90.probeSaved(bound90,7,rendered,i,stop73,plan)&&plan.savedRender==snap100.active.render;
    if(eligible75)assert(arm70&&arm70(&plan,held70[0],proof72));
   }else if(delayed96){
    eligible75=complete96&&now<stop73&&pair90.plan(bound90,7,rendered,i,now,stop73,plan);
    if(eligible75){
     auto& src=privateImages[1];
     assert(src.recorded&&src.lease.publish({7,gen,rendered,i,0}));
     src.ready=true;
     assert(arm70&&arm70(&plan,held70[0],nullptr));
    }
   }else{
   assert(pair90.plan(bound90,7,rendered,i,late72?0:now,stop73,plan));
   eligible75=!control79&&(!burst75||(serial75==15&&sdk53.contiguous));
   if(eligible75)assert(arm70&&arm70(&plan,held70[0],late72?proof72:nullptr));
   }
  }else if(gpuRoute&&i==15){
   for(unsigned j=0;j<2;++j){
    auto& src=privateImages[j];
    assert(src.ready.load()&&src.lease.publish({7,gen,rendered,i,2u*j}));
   }
  }
  // A preflight miss must not replay stale originals. Once A has
  // entered Present, retain B even if the idle proof subsequently fails.
  if(measured94&&!paced119&&i>=15){
   if(i==15)current107=!eligible75;
   auto* original=current107?s:held70[i-15];
   OK(d->StretchRect(original,nullptr,back,nullptr,current107?D3DTEXF_POINT:D3DTEXF_NONE));
   if(i==15)trace78.copied=idleNs();
  }
  if(workerTest&&!idleTest70&&i==15+offset123)prepare(initial,i);
  expectedRenderIds[i]=rendered;auto hr=routePresent(presentHandler(7),7,i,d,nullptr,0,[&](){
   ++calls;if(measured)trace78.native=idleNs();
   if(measured94)marks99.native=idleNs();
   auto result=d->Present(nullptr,nullptr,nullptr,nullptr);
   if(measured94)marks99.returned=idleNs();
   if(measured)trace78.returned=idleNs();
   return result;
  },disablePresent);
  dispatch(AfterPresent,7,d,i,hr);
  if(early105&&i==14&&hr==S_OK){bridge105=bound90;middle105=rendered;}
  if(overlap100&&second58.serial==i)
   assert(snap100.lease.present(7,gen,rendered,hr==S_OK));
  if(rolling91?(!stop134&&i>=12+offset123-lead128&&i<=14+offset123):(idleTest70&&i>=sdk53.firstOutput&&i<=sdk53.firstOutput+1+lead128))
   assert(pair90.receipt(7,rendered,hr==S_OK));
  OK(hr);
  if(rate77)host79[i-1]=idleNs()-arrival77;
  if(paced119&&i>=first134()+1&&i<=15+offset123){
   unsigned j=i-1-first134();
   if((offered119.load()&(1u<<j))&&ldb_host::idle.callback&&idleNs()+1000000ull<deadline119[j]){
    ++drove119;
    ldb_host::idlePeek(1,peek76,[]{return GetTickCount64();},[]{return true;});
    ldb_host::tickIdle();assert(!ldb_host::idle.callback);
   }
  }else if(rolling91&&!paced119&&i>=14-lead128&&i<=15){
   assert(ldb_host::idle.callback);
   if(i==15||!skip91){
    ldb_host::idlePeek(1,peek76,[]{return GetTickCount64();},[]{return true;});
    ldb_host::tickIdle();assert(!ldb_host::idle.callback);
   }
  }else if(idleTest70&&i==15+offset123){
   native73=idleNs();
   assert(!workerArmed&&(!eligible75||ldb_host::idle.callback||(fps73&&native73>=stop73)));
   if(!noIdle71&&ldb_host::idle.callback&&(!rate77||native73+1000000ull<stop73)){
    ldb_host::idlePeek(1,peek76,[]{return GetTickCount64();},[]{return true;});
    ldb_host::tickIdle();assert(!ldb_host::idle.callback);
   }
  }else if(workerTest&&i==15+offset123){
   assert(workerArmed);
   auto limit=GetTickCount64()+5000;
   while(extra<3&&!unmatchedOrigins&&GetTickCount64()<limit)Sleep(1);
   std::printf("C52_WORKER observed=%u rejected=%u\n",extra.load(),unmatchedOrigins.load());
   assert(extra>=3&&!switched);
   std::thread producer([&]{
    assert(!publishRT(i+1,1,alternative));
    assert(!publishRT(i,1,back));
    assert(publishRT(i,2,alternative));
    assert(!publishRT(i,2,initial)&&!publishRT(i,1,initial));
   });
   producer.join();
   limit=GetTickCount64()+5000;
   while(switched<3&&!unmatchedOrigins&&GetTickCount64()<limit)Sleep(1);
   std::printf("C52_REVISION replacement=%u invalid=%u replay=%u\n",switched.load(),unmatchedOrigins.load(),unsigned(replay));
   assert(switched>=3&&!unmatchedOrigins);
  }
  if(noIdle71&&i==16)assert(!ldb_host::idle.callback);
  if(workerTest&&i==16+offset123)assert(!workerArmed&&!publishRT(15,3,initial));
  if(burst75||(late72&&i>=15))continue;
  if(paced56||(split65&&!take65(i)))continue;
  // Test driver waits outside callbacks. The adapter only polls once per call.
  auto deadline=GetTickCount64()+3000;
  while(slot.poll(*api,d,7,gen)==ReadState::Busy){assert(GetTickCount64()<deadline);Sleep(1);}
  assert(slot.consume(7,gen,rendered));assert(pixel);
  if(staging114.token.phase()==ReadState::Busy){
   // Offline verification only, after the later same-queue color token.
   auto& reader=staging114.token;
   assert(reader.poll(*api,d,7,gen+1)==ReadState::Busy&&reader.poll(*api,d,7,gen)==ReadState::Complete);
   assert(!reader.consume(7,gen,rendered+1)&&reader.consume(7,gen,rendered)&&!reader.consume(7,gen,rendered));
   bool sameVB=!std::memcmp(staging114.pixel,expected114,80);
   bool sameIB=!std::memcmp(staging114.pixel+20,expected114+80,12);
   if(!unchanged117||!sameVB||!sameIB){
    assert(!unchanged117&&((i==10&&!sameVB&&sameIB)||(i==11&&sameVB&&!sameIB)));
    ++rejected117;
   }else{
    assert(i>=12);++verified114;verify115(i,pixel);
   }
  }
  if(compose104&&(i==13||i==14))std::memcpy(reference104[i-13],pixel+before104/4,sizeof(reference104[0]));
  if(workerTest&&sdk54&&i>=sdk53.firstOutput-1&&i<=sdk53.firstOutput+1+lead128)
   std::memcpy(workerRows68[i+1-sdk53.firstOutput],pixel+row61/4+320,sizeof(workerRows68[0]));
  if(steady63){
   if(sdk53.contiguous)compare63(i);
   std::memcpy(priorInput61,pixel+row61/4+320,sizeof(priorInput61));
   inputSerial61=i;
  }
  if(gpuRoute&&i>=sdk53.firstOutput&&i<=sdk53.firstOutput+1+lead128){
   auto& image=privateImages[(i-sdk53.firstOutput)%2];assert(image.recorded);image.ready=true;
  }
  if(lead128&&i>=14-lead128&&i<14){
   // Structural fixture only. Never wait in a plugin or reuse based on WSI.
   auto j=i-(14-lead128),bank=j%workers140;
   auto& image=privateImages[bank];
   auto until=GetTickCount64()+4000;
   while(!image.lease.completed()||captures[bank].status!=1||native70[j%3].status!=1){
    assert(GetTickCount64()<until);Sleep(1);
   }
   auto& probe=captures[bank];
   edges62(workerRows68[j],workerRows68[j+1],probe.pixel+36*320,sdk53.firstOutput+j);
   probe.verify(context,bank,false,true);
   // The source surface may be staged again only after both the original
   // proof and the paired worker proof. Driver validation stays out of callbacks.
   native70[j%3].verify(context,j,false,true);
   assert(image.lease.recycleCompleted());
   image.ready=false;image.recorded=false;
  }
  if(depthTarget){
   float actual{};
   if(depthFormat==VK_FORMAT_D24_UNORM_S8_UINT)actual=float(*pixel&0xffffffu)/16777215.f;
   else std::memcpy(&actual,pixel,4);
   if(!(actual>=z-0.00000013f&&actual<=z+0.00000013f)){
    std::printf("C52_DEPTH_FAIL i=%u raw=%x decoded=%f expected=%f\n",i,*pixel,actual,z);++wrong;
   }
  }else if(drawDepth){
   assert(pixel[4096]==color);
   auto movingPixel=[&](unsigned x,unsigned y){return sdk54&&x>=i&&x<i+10&&y>=8&&y<24;};
   auto nearer95=[&](unsigned x,unsigned y){return occlusion95&&x<32&&y>=18&&y<22;};
   auto other95=[&](unsigned x,unsigned y){return occlusion95&&x>=40&&x<48&&y>=40&&y<48;};
   auto expected95=[&](unsigned x,unsigned y){
    return nearer95(x,y)?.5f:(other95(x,y)||movingPixel(x,y))?.75f:z;
   };
   if(sdkMode)for(unsigned j=0;j<320*192;++j){
    float v;std::memcpy(&v,pixel+4097+j,4);
    unsigned x=(j%320)/5,y=(j/320)/3;
    bool foreground=movingPixel(x,y)&&!nearer95(x,y);
    float expected=expected95(x,y);
    if(occlusion95&&sdk53.contiguous){
     visible95+=foreground;occluded95+=nearer95(x,y)&&movingPixel(x,y);distractor95+=other95(x,y);
    }
    if(!(v>=expected-0.00000015f&&v<=expected+0.00000015f))++wrong;
    float mv[2];std::memcpy(mv,pixel+4098+320*192+2*j,8);
    if(mv[0]!=(foreground&&sdk53.contiguous?-5.f:0.f)||mv[1]!=0)++wrong;
   }
   for(unsigned j=0;j<4096;++j){
    float value{};
    if(depthFormat==VK_FORMAT_D24_UNORM_S8_UINT)value=float(pixel[j]&0xffffffu)/16777215.f;
    else std::memcpy(&value,pixel+j,4);
    float expected=expected95(j%64,j/64);
    if(!(value>=expected-0.00000013f&&value<=expected+0.00000013f))++wrong;
   }
  }else if(*pixel!=color){
   previous+=i>1&&*pixel==color-0x00090000u;zero+=*pixel==0;
   ++wrong;if(wrong<=2)std::printf("C51_COMPARE sample=%u expected=%08x actual=%08x\n",i,unsigned(color),*pixel);
  }
 }
 if(dual58){
  auto limit58=GetTickCount64()+4000;
  while(!collect58(d)){assert(GetTickCount64()<limit58);Sleep(1);}
  assert(pairs58&&verified58==consumed&&verified58+skipped56==16);
  closeResources(d,second58);
 }else if(paced56){
  auto until=GetTickCount64()+3000;
  while(heldSerial56&&!finish56(d)){assert(GetTickCount64()<until);Sleep(1);}
  assert(finished56==consumed&&finished56>1&&skipped56&&finished56+skipped56==16);
 }
 if(burst75){
  auto until=GetTickCount64()+3000;
  while(!collect75(d)){assert(GetTickCount64()<until);Sleep(1);}
  if(overlap100&&second58.serial){
   auto& b=second58;
   while(b.token.poll(*api,d,7,gen)==ReadState::Busy){assert(GetTickCount64()<until);Sleep(1);}
   assert(b.token.consume(7,gen,b.render));snap100.lease.quarantine();b.serial=0;++snap100.discarded;
  }
  assert((control79||finished75==sdk53.recorded)&&finished75==consumed&&consumed+skipped56==16+offset123);
  assert(rate77?polls72<=unsigned(eligible75):polls72==unsigned(eligible75));
 }else if(late72){
  // Only teardown may drain. No second opportunity to publish an old image.
  auto limit=GetTickCount64()+3000;
  while(slot.poll(*api,d,7,gen)==ReadState::Busy){assert(GetTickCount64()<limit);Sleep(1);}
  assert(slot.consume(7,gen,submitted72)&&polls72<=1&&(fps73||polls72==1));
  std::memcpy(workerRows68[2],pixel+row61/4+320,sizeof(workerRows68[2]));
 }
 inspect(&stats);assert(calls==16+offset123&&stats.ok==16+offset123&&!stats.invalid);
 auto end=GetTickCount64()+4000;
 // Offline teardown only. Worker repeats can take the total over sixteen
 // while the last native output still needs the final-pass registration.
 // observe() sets seen before the WSI call, so also require its success.
 auto drained97=[]{
  if(seen.load()!=((1ull<<(17+offset123))-2))return false;
  const auto observed=extra.load();
  if(rolling91&&!paced119&&observed<(skip91?1u:2u+lead128))return false;
  if(!rolling91&&idleTest70&&!noIdle71&&!late72&&!observed)return false;
  return displayProbe.ok.load()>=16+offset123+observed;
 };
 while(!drained97()&&GetTickCount64()<end)Sleep(1);
 std::printf("C97_DRAIN mask=%llx success=%u repeats_and_mid=%u complete=%u\n",
   seen.load(),displayProbe.ok.load(),extra.load(),unsigned(drained97()));
 assert(drained97());
 auto drain=[](auto release){
  auto until=GetTickCount64()+4000;
  for(;;){auto r=release();if(r==1)return;assert(r==2&&GetTickCount64()<until);Sleep(1);}
 };
 bool live86=!rolling91&&idleTest70&&!reject74&&privateImages[1].lease.recycleCompleted();
 if(live86)std::puts("C86_LIVE_RETIRE_PASS proof=pass_retired before_detach=1");
 drain([&]{return detachP(publisher,device);});
 if(rolling91){
  drain([&]{return release92(publisher,d);});
  assert(taps92[0].status==1&&taps92[1].status==1&&taps92[0].token.load()!=taps92[1].token.load());
  unsigned changed=0;
  for(unsigned y=0;y<64;++y)for(unsigned x=0;x<64;++x){
   unsigned j=y*64+x;
   bool delta=taps92[0].pixel[j]!=taps92[1].pixel[j];
   if(overlay93){
    assert(delta==(x>=4&&x<20&&y>=28&&y<36));
    if(delta){
     ++changed;
     for(unsigned shift:{0u,8u,16u}){
      int before=(taps92[0].pixel[j]>>shift)&255,after=(taps92[1].pixel[j]>>shift)&255;
      assert(std::abs(after-(128+(before*127+127)/255))<=1);
     }
    }
    continue;
   }
   assert(delta==(x>=13&&x<23&&y>=8&&y<24&&!(occlusion95&&y>=18&&y<22)));
   if(delta){++changed;assert(taps92[1].pixel[j]==0xff00ff00u);}
  }
  assert(changed==(overlay93?128u:occlusion95?120u:160u));
  for(auto& t:taps92)t.close(context);
  if(overlay93)std::puts("C93_ALPHA_PASS paired=1 changed=128 untouched=3968 controlled=1 game_hud=0");
  else if(occlusion95){
   assert(!wrong&&visible95==27000&&occluded95==9000&&distractor95==14400);
   std::puts("C95_VISIBLE_PASS rt_delta=120 active=27000 hidden=9000 unrelated_equal_depth=14400 controlled=1");
  }
  else std::puts("C92_DRAW_PASS filtered=1 retired=2 changed=160 hud_certified=0 controlled=1");
 }
 if(depthTarget){
  std::printf("C52_DEPTH format=%u mismatches=%u samples=16\n",depthFormat,wrong);
  depthTarget->Release();
 }
 if(rolling91){
  if(paced119){
   assert(attempts119==2+lead128&&!unmatchedOrigins&&!(shown119.load()&~offered119.load()));
   unsigned count=0;for(unsigned mask=shown119.load();mask;mask>>=1)count+=mask&1u;
   assert(extra==count&&extra<=drove119);
   if(current107&&!cuts134)assert(!offered119.load()&&!extra);
  }else assert(order70==(skip91?4u:5u+2*lead128)&&extra==(skip91?1u:2u+lead128)&&!unmatchedOrigins);
  if(compose104)for(unsigned j=0;j<3;++j){
   assert(native70[j].status==1);
   for(unsigned x=0;x<320;++x){
    bool covered=x>=j*20&&x<j*20+80;
    int green=(native70[j].pixel[90*320+x]>>8)&255;
    assert(std::abs(green-(covered?170:85))<=1);
   }
  }
  for(unsigned j=0;j<(spin134?9u:3u);++j)native70[j].verify(context,spin134?j:j+lead128,false);
  for(unsigned k=0;k<held138;++k)held70[k]->Release();
  for(unsigned j=0;j<workers140;++j){
   auto& lease=privateImages[j].lease;
   if(spin134){
    auto old=bank134[j];
    if(lease.completed()){
     assert(old&&captures[j].status==1);
     auto index=old-first134();
     edges62(workerRows68[index],workerRows68[index+1],captures[j].pixel+36*320,old);
     captures[j].verify(context,j,false);assert(lease.recycleCompleted());
     verified134|=1u<<index;
    }else{
     assert(!captures[j].token.load());
     if(privateImages[j].ready.load())assert(lease.recycleAfterDrain());
     captures[j].close(context);
    }
   }else if(paced119&&!(shown119.load()&(1u<<j))){
    assert(!captures[j].token.load()&&!lease.completed());
    if(privateImages[j].ready.load())assert(lease.recycleAfterDrain());
    captures[j].close(context);
   }else if(!j&&skip91)assert(!lease.completed()&&lease.recycleAfterDrain());
   else{
    assert(lease.completed()&&captures[j].status==1);
    edges62(workerRows68[j+lead128],workerRows68[j+1+lead128],captures[j].pixel+36*320,13+j+offset123);
    if(compose104){
     unsigned covered=0;
     for(unsigned n=0;n<320*192;++n){
      unsigned x=(n%320)/5,y=(n/320)/3;
      bool on=x>=4+4*j&&x<20+4*j&&y>=28&&y<36;covered+=on;
      auto scene=reference104[j][n],actual=captures[j].pixel[n];
      for(unsigned ch=0;ch<3;++ch){
       int input=(scene>>(8*ch))&255,value=(actual>>(8*(2-ch)))&255;
       assert(on?std::abs(value-(128+(input*127+127)/255))<=1:value==input);
      }
      assert((actual>>24)==(scene>>24));
     }
     assert(covered==1920);
     std::puts("C104_UI_PASS pins=3 blended=1920 preserved=59520 final_blit=1 fixture=1");
    }
    captures[j].verify(context,j,false);assert(lease.recycleCompleted());
   }
   if(compose104){
    layer104[j].close(context);
    if(j){ui104->Release();std::puts("C113_UI_PASS native_rows=3 composed=2 shifted=1 stale=0 fixture=1 game_hud=0");}
   }
   privateImages[j].close(context);
  }
  assert(interior62==extra);
  if(paced119){
   if(offset123){
    std::printf("C129_POLICY hz=%u recover=%u deferred_starts=%u kept_opportunities=%u\n",fps73,unsigned(recover129),breaks129,continuations129);
    auto* counts=sdk53.cycles127;
    unsigned retained140=0;for(unsigned n=0;n<workers140;++n)retained140+=privateImages[n].recorded;
    assert(!sdk53.pending127&&counts[0]+counts[1]+reused134+retained140==finished75);
    assert(counts[0]>=2&&counts[1]>=2&&sdk53.changed127);
    std::printf("C127_ROTATE hz=%u bank0=%u bank1=%u row_changes=%u producer_and_transfer_complete=1 worker_loop=0\n",fps73,counts[0],counts[1],sdk53.changed127);
    uint64_t times[24],cost[24],swing=0;
    unsigned over=0;
    for(unsigned n=0;n<24;++n){
     auto dt=periods79[n+23],prev=periods79[n+22];
     times[n]=dt;cost[n]=host79[n+24];
     if(dt>period77+1000000ull)++over;
     auto diff=dt>prev?dt-prev:prev-dt;if(diff>swing)swing=diff;
    }
    std::sort(times,times+24);std::sort(cost,cost+24);
    std::printf("C123_TAIL hz=%u native=48 last=24 adjacent=%u dt50_ns=%llu dt95_ns=%llu host95_ns=%llu worst_ns=%llu swing_ns=%llu over1ms=%u\n",
     fps73,latePairs123,times[11],times[22],cost[22],cost[23],swing,over);
   }
   unsigned timely=0;
   for(unsigned j=0;j<2+lead128;++j)if(wsi119[j]&&wsi119[j]<deadline119[j])timely|=1u<<j;
   assert(!(shown119.load()&~published121)&&!(polled121&~pending121));
   std::printf("C121_WINDOW hz=%u pre=%u pending=%u probed=%u published=%u wsi=%u timely=%u peak_after_four_ns=%llu\n",
    fps73,pre119,pending121,polled121,published121,shown119.load(),timely,*std::max_element(host79+4+offset123,host79+16+offset123));
   if(spin134){
    assert(verified134==shown119.load());
    std::printf("C138_REUSE hz=%u held=%u stop_mask=%u writes_recycled=%u first_current=%u\n",fps73,held138,blocked138,reused134,unsigned(native134[0]==first134()+1));
    if(flow139){
     assert(native134[0]==first134()-1);
     std::printf("C139_FLOW hz=%u workers=%u delay=2 initial_repeats=2 later_offers=%u resumed=%u terminal_cut=%u\n",
      fps73,workers140,offered119.load()>>1,unsigned(!(offered119.load()&1)&&shown119.load()),cuts134);
    }
    if(hold135){
     assert(cuts134==1&&current107&&!(offered119.load()&~3u));
     for(unsigned j=2;j<9;++j)assert(native134[j]==first134()+1+j);
     std::puts("C135_HOLD withheld_native_proof=1 current_endpoints=7 verified=1");
    }
    std::printf("C134_SPIN row_bytes=2560 hz=%u native=48 windows=8 offers=%u shown=%u timely=%u live_retired=%u skips=%u cut=%u verified=%u gpu_waits=0 scanout=0\n",
     fps73,offered119.load(),shown119.load(),timely,retired134,busy134,cuts134,verified134);
   }else std::printf("C119_DUAL hz=%u ready_mask=%u offered_mask=%u wsi_mask=%u timely_mask=%u current=%u native=%u completed=%u adjacent=%u driver_gpu_waits=0 scanout=0\n",
    fps73,unsigned(!!ready119[0])+2*unsigned(!!ready119[1]),offered119.load(),shown119.load(),timely,unsigned(current107),16+offset123,finished75,finished75-1-sdk53.resets);
   if(timer76){CloseHandle(timer76);timer76=nullptr;}
  }else if(lead128)std::puts("C132_CYCLE_PASS held_rt=3 native_pools=3 native=16 midpoint=8 images=2 worker_pools=2 live_reuse=6 stale_pending=reject forced_idle=1 driver_waits=1 scanout=0");
  else std::printf("C91_ROLL_PASS order=%s native=16 mids=%u forced_idle=1 driver_waits=1 scanout=0\n",skip91?"A,B,BC,C":"A,AB,B,BC,C",interior62);
 }else if(idleTest70){
  bool missed=noIdle71||(late72&&!sent72.load());
  assert(order70==(missed?2u:3u)&&extra==(missed?0u:1u)&&!unmatchedOrigins);
  for(unsigned j=0;j<2;++j){native70[j].verify(context,j,false);held70[j]->Release();}
  if(measured94){
   assert(current107==!eligible75&&(!current107||(missed&&!polls72)));
   std::printf("C107_NATIVE hz=%u current=%u first=%u second=%u idle=%u verified_rows=2\n",
    fps73,unsigned(current107),current107?15u:sdk53.firstOutput,current107?16u:sdk53.firstOutput+1,unsigned(!missed));
  }
  if(missed){
   if(late72)captures[1].close(context);
   assert(!captures[1].token.load()&&!privateImages[1].lease.completed());
   if(privateImages[1].ready.load())assert(privateImages[1].lease.recycleAfterDrain());
   if(noIdle71)std::puts("C71_NO_IDLE_PASS order=A,B native=16 idle=0 missed=1 unused_after_drain=1");
  }else if(reject74){
   assert(captures[1].endpoint70&&captures[1].status==1);
   captures[1].verify(context,0,false);
   assert(!privateImages[1].lease.completed()&&privateImages[1].lease.recycleAfterDrain());
   std::puts("C74_REJECT_PASS order=A,A,B revision_mismatch=1 generated_reads=0 placeholder=0");
  }else{
  assert(captures[1].status==1);
  edges62(workerRows68[1],workerRows68[2],captures[1].pixel+36*320,sdk53.firstOutput+1);
  captures[1].verify(context,1,false);
  assert(interior62==1&&(live86||(privateImages[1].lease.completed()&&privateImages[1].lease.recycleAfterDrain())));
  }
  for(auto& image:privateImages)if(image.image)image.close(context);
  if(late72){
   auto q=queue73[1].load();
   phases80.report();
   auto& t=trace78;
   std::printf("C80_TARGET_NS pre=%llu post=%llu\n",t.record-t.issue,t.issued-t.recordEnd);
   assert(start73<=t.begin&&t.begin<=t.beforeEnd&&t.beforeEnd<=t.copies&&t.copies<=t.copied&&
          t.copied<=t.native&&t.native<=t.returned&&t.returned<=native73);
   if(t.issue)assert(t.issue>=t.begin&&t.record>=t.issue&&t.recordEnd>=t.record&&t.issued>=t.recordEnd&&t.beforeEnd>=t.issued);
   std::printf("C78_NS fps=%u rate=%u hi=%u draw=%llu callback=%llu submit_api=%llu record_inside=%llu copy_calls=%llu native_call=%llu glue=%llu\n",
    fps73,unsigned(rate77),unsigned(timer76!=nullptr),t.begin-start73,t.beforeEnd-t.begin,
    t.issued-t.issue,t.recordEnd-t.record,t.copied-t.copies,t.returned-t.native,
    (t.copies-t.beforeEnd)+(t.native-t.copied)+(native73-t.returned));
   std::printf("C76_TIMER fps=%u high_res=%u peek_ns=%llu wake_from_start_ns=%llu polled=%u ready=%u submitted=%u\n",
    fps73,unsigned(timer76!=nullptr),wake76-begin76,wake76?wake76-start73:0,polls72,unsigned(ready76),unsigned(!missed));
   if(timer76){CloseHandle(timer76);timer76=nullptr;}
   if(!missed)assert(q&&(delayed96?complete96:polls72==1&&proof73<stop73)&&queue73[0]<=q&&q<=queue73[2]);
   std::printf("C73_WINDOW fps=%u budget_ns=%llu native_return_ns=%llu poll_ns=%llu mid_wsi_ns=%llu admitted=%u before_deadline=%u\n",
    fps73,stop73>start73?stop73-start73:0,native73-start73,proof73?proof73-start73:0,q?q-start73:0,unsigned(!missed),unsigned(q&&q<stop73));
  }
  if(burst75&&sdkMode)std::printf("C81_TRIM full_depth_mv_readback=0 raw_depth_input=1 scratch_bytes=%u sdk=%u\n",capacity81(),unsigned(sdkMode));
  if(rate77){
   if(measured94){
    assert(first94>=2&&noDelta94&&sdk53.measuredRecords==finished75);
    unsigned worst=0;
    for(unsigned n=1;n<16;++n)if(host79[n]>host79[worst])worst=n;
    auto& m=stages99[worst];
    assert(m.before&&m.before<=m.after&&m.after<=m.native&&m.native<=m.returned);
    auto before=m.after-m.before,native=m.returned-m.native;
    assert(host79[worst]>=before+native);
    std::printf("C99_PEAK frame=%u host_ns=%llu before_ns=%llu present_ns=%llu other_ns=%llu\n",
     worst+1,host79[worst],before,native,host79[worst]-before-native);
    unsigned over=0,edges=0;uint64_t peak=0,turn=0;
    for(unsigned n=first94+1;n<15;++n){
     auto dt=periods79[n];
     if(dt>period77+1000000)++over;
     if(dt>peak)peak=dt;
     if(n==first94+1)continue; // no edge across the warmup boundary
     auto prev=periods79[n-1];
     auto change=dt>prev?dt-prev:prev-dt;
     if(change>turn)turn=change;
     ++edges;
    }
    std::printf("C94_CLOCK hz=%u actual=%u invalid=%u first_submit_host_ns=%llu post_start_edges=%u over_1ms=%u peak_ns=%llu swing_ns=%llu adjacent=%u hit=%u\n",
     fps73,sdk53.measuredRecords,noDelta94,host79[first94-1],edges,over,peak,turn,finished75-1-sdk53.resets,unsigned(!missed));
   }
   std::sort(periods79,periods79+15);std::sort(host79,host79+16);
   std::printf("C79_NS control=%u hz=%u median_interval=%llu max_interval=%llu median_host=%llu max_host=%llu reads=%u\n",
      control79,fps73,periods79[7],periods79[14],host79[7],host79[15],finished75);
  }
  if(guard83)std::printf("C83_BUDGET hz=%u cooldown=%u late=%u costly=%u completed=%u native=%u first_submit_measured=1\n",fps73,budget83.blocked,budget83.late,budget83.over,finished75,calls);
  if(rate77)std::printf("C77_RATE hz=%u mean_interval_ns=%llu overruns=%u completed=%u skipped=%u resets=%u eligible=%u hit=%u gpu_waits=0 timed_producer=1\n",fps73,(last77-first77)/15,overruns77,finished75,skipped56,sdk53.resets,unsigned(eligible75),unsigned(!missed));
  else if(burst75)std::printf("C75_BURST_PASS completed=%u skipped=%u resets=%u eligible=%u polls=%u hit=%u warmup_waits=0 native=16 forced_idle=%u scanout=0\n",finished75,skipped56,sdk53.resets,unsigned(eligible75),polls72,unsigned(!missed),unsigned(eligible75));
  else if(late72)std::printf("C72_PROBE_PASS hit=%u held=1 native=16 polls=%u warmup_waits=14 idle_request_ms=1 target_gpu_waits=0 scanout=0\n",unsigned(!missed),polls72);
  else if(!noIdle71&&!reject74)std::puts("C70_IDLE_GPU_PASS order=A,mid,B native=16 idle=1 held=2 forced_idle=1 driver_waits=1 scanout=0");
 }else if(workerTest){
  for(unsigned j=0;j<2;++j){
   std::printf("C52_BLIT index=%u state=%u token=%llu replay=%u\n",j,captures[j].status.load(),captures[j].token.load(),unsigned(replay));
   if(sdk54){
    // Read the retired BGRA worker target. G occupies byte 1 in both layouts.
    assert(captures[j].status==1&&captures[j].token&&captures[j].bytes==320*192*4);
    if(join69){
     assert(serial69[j]&&serial69[j]<15);
     auto was=interior62;
     edges62(inputs69[j][0],inputs69[j][1],captures[j].pixel+36*320,serial69[j]);
     assert(interior62==was+1);
     ++workerMid69;interior62=was; // separate worker and SDK samples
    }else edges62(workerRows68[j],workerRows68[j+1],captures[j].pixel+36*320,13+j+offset123);
   }
   captures[j].verify(context,j,replay);
  }
  if(gpuRoute){
   for(auto& image:privateImages)if(image.image){
    assert(image.lease.completed()&&image.lease.recycleAfterDrain());
    image.close(context);
   }
   if(join69){
    assert(workerMid69==2&&serial69[1]>serial69[0]);
    std::printf("C69_HANDOFF_PASS sources=%u,%u worker_midpoints=2 retired=2 test_target=15 revisions=0,2 scanout=0 worker_waits=1\n",serial69[0],serial69[1]);
   }else if(sdk54){
    assert(interior62==2);
    std::puts("C68_WORKER_EDGE_PASS midpoint_targets=2 sdk_source_serials=13,14 target_present=15 revisions=0,2 controlled=1 scanout=0");
   }
   if(sdk54){assert(captures[0].signature!=captures[1].signature);std::puts("C54_JOIN_PASS distinct_sdk_outputs=2 gpu_retired=2 cpu_upload=0 motion_control=1 scanout=0");}
   else std::puts("C53_GPU_PASS private_images=2 worker_writes=2 retired=2 cpu_upload=0 fsr=0");
  }
  std::puts("C52_BLIT_PASS source_pixels_match=2 gpu_retired=2 scanout=0");
 }
 if(drawDepth){
  if(!paced56&&!split65&&!late72)std::printf("C54_PAIR depth_format=%u paired=16 pixels=65536 wrong=%u\n",depthFormat,wrong);
  if(sdkMode){unpack54.close(context);if(!occlusion95&&!paced56&&!split65&&!late72)std::printf("C55_DEPTH_MOTION pixels=983040 moving=36000 control_geometry=1 errors=%u\n",wrong);}
  drawDepth->Release();
 }
 if(initial)initial->Release();
 if(alternative)alternative->Release();
 if(overlap100){
  if(visible106){
   assert(rows106==3*finished75&&saved106==snap100.replayed);
   std::printf("C106_ROWS hz=%u guard=%u rows=%u saved=%u cold_skips=%u checks=%u fixture=1\n",
    fps73,unsigned(guard83),rows106,saved106,cold106,rows106*320);
  }
  assert(!reading60&&snap100.copied==snap100.replayed+snap100.discarded);
  assert(snap100.replayed<=finished75-1-sdk53.resets);
  std::printf("C100_OVERLAP hz=%u copied=%u replayed=%u discarded=%u busy=%u adjacent=%u native=%u loop_waits=0\n",
   fps73,snap100.copied,snap100.replayed,snap100.discarded,snap100.busy,finished75-1-sdk53.resets,calls);
  saved59.close(context);if(second58.pool)closeResources(d,second58);
 }
 if(pair59){
  assert(retired59>=2&&deferred60.empty()&&!reading60);
  saved59.close(context);closeResources(d,second58);
 }
 if((pair59||steady63)&&sdk53.copyScd){
  assert(cuts66+clear66==rows61);
  std::printf("C66_SUMMARY stable=%u split=%u deferred=%u cut=%u clear=%u mid_cut=%u mid_clear=%u\n",
   unsigned(stable65),unsigned(split65),unsigned(pair59),cuts66,clear66,cutMid66,clearMid66);
 }
 if(sdkMode)sdk53.close(context);
 if(mesh114){
  assert(rejected117==2);
  std::puts("C117_REWRITE_PASS vertex=reject index=reject recovered=3 controlled_uploads=1");
  assert(closed115==5&&!op115&&moving115==240&&hidden115==80&&stationary115==7952);
  assert(!wrong);
  std::printf("C115_INDEX_PASS joint=%u operations=3 projected=240 occluded=80 stationary=7952 controlled=1\n",unsigned(joint115));
  assert(staging114.token.phase()==ReadState::Free&&verified114==3);closeResources(d,staging114);
  vb114->Release();ib114->Release();
  std::puts("C114_MESH_PASS pairs=3 indexed_draw=1 verified_bytes=276 controlled=1 game_owner=0");
 }
 if(control79!=1)closeResources(d);
 back->Release();src->Release();s->Release();texture->Release();
 dispatch(DeviceDestroy,7,d,33+offset123);d->Release();factory->Release();DestroyWindow(window);
 drain([&]{return detachW(publisher);});
 std::printf("C52_WSI mode=%s links=%u calls=%u success=%u miss=%u mask=%llx unmatchedOrigins=%u sdk_route=%u\n",
   mode,displayProbe.links.load(),displayProbe.calls.load(),displayProbe.ok.load(),displayProbe.miss.load(),seen.load(),unmatchedOrigins.load(),unsigned(sdk54&&sdkMode));
 assert(displayProbe.links==16+offset123+extra&&displayProbe.calls==16+offset123+extra&&displayProbe.ok==16+offset123+extra&&!displayProbe.miss&&seen==((1ull<<(17+offset123))-2)&&!unmatchedOrigins);
 if(!paced56&&!late72&&!split65)std::printf("C51_DXVK_COMPARE mode=%s marker=%u mismatches=%u previous=%u zero=%u total=16\n",mode,unsigned(closePass),wrong,previous,zero);
 if(wrong)return 4;
 if(paced119){assert(count87==finished75&&count87==projected89&&count87);}
 else if(pinned87&&measured94){
  assert(count87==finished75&&count87==projected89&&count87>0);
  auto mid=queue73[1].load();
  const char* reason=sent72.load()?(mid&&mid<stop73?"on_time":"late_wsi"):
    (delayed96?!adjacent96:!eligible75)?"no_pair":
    delayed96&&!complete96?"pending_before_native":
    native73>=stop73?"native_overrun":
    native73+1000000ull>=stop73?"idle_too_short":
    polls72&&!ready76?"pending_after_native":"missed_idle";
  if(fresh110)std::printf("C110_FRESH hz=%u drops=%u adjacent=%u replayed=%u hit=%u native=16 reserved_gaps=0\n",
    fps73,dropped110,finished75-1-sdk53.resets,snap100.replayed,unsigned(sent72.load()));
  if(near112)std::printf("C112_NEAR hz=%u age_ns=%llu pair=%u eligible=%u hit=%u reason=%s native=16\n",
    fps73,source108?start73-source108:0,unsigned(sdk53.lastSerial==15&&sdk53.contiguous),unsigned(eligible75),unsigned(sent72.load()),
    stop73<=start73?"expired":(!eligible75&&sdk53.lastSerial==15&&sdk53.contiguous)?"budget":reason);
  else if(fast108)std::printf("C108_FAST hz=%u direct=%u age_ns=%llu eligible=%u hit=%u reason=%s native=16\n",
    fps73,unsigned(direct108),source108?start73-source108:0,unsigned(eligible75),unsigned(sent72.load()),stop73<=start73?"expired":reason);
  else if(early105)std::printf("C105_EARLY hz=%u eligible=%u polls=%u hit=%u reason=%s age_at_start_ns=%llu native=16\n",
    fps73,unsigned(eligible75),polls72,unsigned(sent72.load()),stop73<=start73?"expired":reason,stamp105?start73-stamp105:0);
  else if(saved103)std::printf("C103_SAVED hz=%u eligible=%u polls=%u hit=%u reason=%s native=16\n",
    fps73,unsigned(eligible75),polls72,unsigned(sent72.load()),reason);
  std::printf("C96_PACED_PIN hz=%u delayed=%u pinned=%u posed=%u reason=%s native=16 frame_loop_gpu_waits=0 scanout=0\n",
    fps73,unsigned(delayed96),count87,projected89,reason);
 }else if(pinned87){
  assert(count87==16);
  if(sdk54){assert(projected89==15);std::puts("C89_POSE_SDK_PASS pairs=15 depth_mask=fixture game=0");}
  if(sdk54)std::puts("C88_PIN_SDK_PASS wrong_generation_rejected=1 native=16 test_only=1");
  std::puts("C87_PIN_PASS color_depth=16 distinct=1 completed=16 standalone=1");
 }
 if(bound55){
  assert(stats.stages==16+offset123&&stats.cameraPairs==16+offset123&&stats.badInputs==0);
  if(split65){
   assert(rows61==3&&sdk53.resets==3&&sdk53.recorded==7&&skipped56==9);
   std::printf("C65_FIXED_GAPS rows=%u near_half=%u endpoint=%u other=%u differs_both=%u waits_outside_callback=1 native=16 deferred=0\n",rows61,interior62,endpoint62,outside62,different61);
   return 0;
  }
  if(steady63){
   assert(rows61==15&&!sdk53.resets&&sdk53.recorded==16);
   std::printf("C63_STEADY stable=%u rows=%u near_half=%u endpoint=%u other=%u differs_both=%u novel_rows=%u waits_outside_callback=1 worker=0\n",unsigned(stable65),rows61,interior62,endpoint62,outside62,different61,mixed61);
   return 0;
  }
  if(dual58){
   std::printf("C58_DUAL_PASS completed=%u adjacent=%u skips=%u native=16 frame_loop_waits=0 sdk=0\n",verified58,pairs58,skipped56);
   return 0;
  }
  if(paced56){
   if(pair59){
    assert(finished56==sdk53.recorded);
    assert(rows61==retired59&&changed61);
    if(stable65){
     assert(interior62==retired59&&different61==retired59);
     std::printf("C67_FIXED_DEFERRED consecutive_pairs=%u midpoint=%u worker=%u scanout=0\n",retired59,interior62,unsigned(join69));
    }
    std::printf("C62_EDGE_COUNTS near_half=%u endpoint=%u other=%u\n",interior62,endpoint62,outside62);
    std::printf("C61_ROW rows=%u changes=%u differs_both=%u novel_rows=%u novel_rgb=%u sampled_y=36 scanout=0\n",rows61,changed61,different61,mixed61,newPixels61);
    std::printf("C60_PAIR_PASS completed=%u resets=%u adjacent=%u deferred=%u native=16 sdk_poll_waits=0 worker=%u\n",finished56,sdk53.resets,finished56-1-sdk53.resets,retired59,unsigned(join69));
    return 0;
   }
   if(pacedSdk57){
    assert(finished56==sdk53.recorded&&sdk53.resets>0);
    std::printf("C57_SDK_PACED_PASS completed=%u resets=%u skips=%u busy=%u native=16 worker=0 frame_loop_waits=0\n",finished56,sdk53.resets,skipped56,busy56);
    return 0;
   }
   std::printf("C56_PACED_PASS reads=%u skips=%u forced=1 busy=%u native=16 frame_loop_waits=0 sdk=0\n",finished56,skipped56,busy56);
   return 0;
  }
  if(late72)return 0;
  std::puts("C55_BOUND_PASS rt0_ds=16 injected_resources=0 simulated_metadata=1");return 0;
 }

 std::puts("C51_DXVK_PASS real_texture=1 exchanged=16 reads=16 pixel_match=16 original_present=16 game=0");
}
