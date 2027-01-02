// Included inside observer private namespace. No new detours, GPU readback,
// texture copies, Reset, Present or render-state writes. COM surfaces are
// released immediately on the render thread. Addresses are diagnostics only.
std::atomic<DWORD> nativeEngine{0};
std::atomic<DWORD> nativeDevice{0},nativeDeviceThread{0},nativeDeviceEpoch{0},nativeDxvk{0};
std::atomic<ldgf_native::Mark> nativeMark{nullptr};
std::atomic<DWORD> bridgeMode{0},bridgeSent{0},bridgeFailed{0};
void noteNativeDevice(void* d,bool dxvk) noexcept {
 nativeMark.store(nullptr,std::memory_order_release);
 bridgeMode.store(0,std::memory_order_release);
 // Discover the single explicit export once at device creation, even if
 // L4N renamed the actual backend module. Never scan each draw.
 if(d&&dxvk){
  HANDLE h=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,GetCurrentProcessId());
  if(h!=INVALID_HANDLE_VALUE){
   MODULEENTRY32W entry{};entry.dwSize=sizeof(entry);ldgf_native::Mark found=nullptr;unsigned count=0;
   if(Module32FirstW(h,&entry))do{
    auto mark=reinterpret_cast<ldgf_native::Mark>(GetProcAddress(entry.hModule,"LdgfNativeMarkV1"));
    if(mark){found=mark;++count;}
   }while(Module32NextW(h,&entry));
   CloseHandle(h);
   if(count==1)nativeMark.store(found,std::memory_order_release);
  }
 }
 nativeDevice.store(0,std::memory_order_release);
 nativeDeviceThread.store(GetCurrentThreadId(),std::memory_order_relaxed);
 nativeDxvk.store(dxvk?1u:0u,std::memory_order_relaxed);
 nativeDeviceEpoch.fetch_add(1,std::memory_order_relaxed);
 nativeDevice.store(reinterpret_cast<DWORD>(d),std::memory_order_release);
}
struct NativeScene {
 std::atomic<bool> ready{false};bool emitted=false;
 DWORD view=0,kind=0,call=0,flags=0,tid=0,tick=0,cameraStatus=0,deviceStatus=0,device=0,epoch=0,dxvk=0;
 int width=0,height=0;
 float clip[16]{},viewMatrix[16]{};
 DWORD depthId=0,targetId=0;
 HRESULT depthHr=E_FAIL,targetHr=E_FAIL,viewportHr=E_FAIL,viewHr=E_FAIL,projHr=E_FAIL;
 D3DSURFACE_DESC depth{},target{};D3DVIEWPORT9 viewport{};
 D3DMATRIX fixedView{},fixedProjection{};
 DWORD depthTexture=0,vertexShader=0,swapChain=0,presentCount=0;
 HRESULT containerHr=E_FAIL,shaderHr=E_FAIL,constantsHr=E_FAIL,swapHr=E_FAIL,presentCountHr=E_FAIL;
 float constants[32*4]{};
 ldgf_native::Info ldgf{};DWORD ldgfResult=0;
};
bool nativeExecutable(DWORD address) noexcept {
 MEMORY_BASIC_INFORMATION mi{};
 if(!address||!VirtualQuery(reinterpret_cast<void*>(address),&mi,sizeof(mi))||mi.State!=MEM_COMMIT||mi.Protect&(PAGE_GUARD|PAGE_NOACCESS))return false;
 DWORD x=mi.Protect&0xff;
 return x==PAGE_EXECUTE||x==PAGE_EXECUTE_READ||x==PAGE_EXECUTE_READWRITE||x==PAGE_EXECUTE_WRITECOPY;
}
bool nativeMatrix(const float* m) noexcept {
 bool nonzero=false;
 for(unsigned i=0;i<16;++i){if(!std::isfinite(m[i])||std::abs(m[i])>1e8f)return false;nonzero|=m[i]!=0;}
 return nonzero;
}
void nativeCamera(NativeScene& n) noexcept {
 const DWORD engine=nativeEngine.load(std::memory_order_acquire);if(!engine)return;
 // Existing Visual's verified VEngineClient013 slots, and exact engine SHA
 // from the installed binary. Refuse modified vtable dispatch targets.
 using Factory=void*(__cdecl*)(const char*,int*);
 using Bool=bool(__thiscall*)(void*);
 using Size=void(__thiscall*)(void*,int&,int&);
 using Matrix=const float*(__thiscall*)(void*);
 auto factory=reinterpret_cast<Factory>(GetProcAddress(reinterpret_cast<HMODULE>(engine),"CreateInterface"));
 if(!factory||!nativeExecutable(reinterpret_cast<DWORD>(factory)))return;
 void* object=factory("VEngineClient013",nullptr);DWORD table=0;
 std::array<DWORD,39> slots{};
 if(!readBounded(reinterpret_cast<DWORD>(object),&table,4)||!readBounded(table,slots.data(),sizeof(slots)))return;
 constexpr unsigned ids[]={5,26,28,37,38};constexpr DWORD rvas[]={0x60680,0x5f1a0,0x5d350,0x5d620,0x5d630};
 for(unsigned i=0;i<5;++i)if(slots[ids[i]]!=engine+rvas[i]||!nativeExecutable(slots[ids[i]])){n.cameraStatus=1;return;}
 if(!reinterpret_cast<Bool>(slots[26])(object)||reinterpret_cast<Bool>(slots[28])(object)){n.cameraStatus=2;return;}
 reinterpret_cast<Size>(slots[5])(object,n.width,n.height);
 auto clip=reinterpret_cast<Matrix>(slots[37])(object);auto view=reinterpret_cast<Matrix>(slots[38])(object);
 if(n.width<=0||n.width>16384||n.height<=0||n.height>16384||
    !readBounded(reinterpret_cast<DWORD>(clip),n.clip,64)||!readBounded(reinterpret_cast<DWORD>(view),n.viewMatrix,64)||
    !nativeMatrix(n.clip)||!nativeMatrix(n.viewMatrix)){n.cameraStatus=3;return;}
 n.cameraStatus=4;
}
bool nativeDeviceSlots(DWORD address) noexcept {
 DWORD table=0;std::array<DWORD,96> slots{};
 if(!readBounded(address,&table,4)||!readBounded(table,slots.data(),sizeof(slots)))return false;
 // IUnknown Release, GetRenderTarget, GetDepthStencilSurface,
 // GetTransform and GetViewport. No calls through an unreadable vtable.
 constexpr unsigned required[]={2,14,38,40,45,48,93,95};
 for(auto i:required)if(!nativeExecutable(slots[i]))return false;
 return true;
}
void nativeSurface(IDirect3DSurface9* s,DWORD& id,D3DSURFACE_DESC& desc,HRESULT& hr) noexcept {
 if(!s)return;
 id=reinterpret_cast<DWORD>(s);
 hr=s->GetDesc(&desc);s->Release();
}
void nativeDepth(NativeScene& n) noexcept {
 DWORD d=nativeDevice.load(std::memory_order_acquire);if(!d)return;
 n.device=d;n.epoch=nativeDeviceEpoch.load();n.dxvk=nativeDxvk.load();
 // L4N supplies a borrowed device pointer, not a lifetime lease. Only call
 // during active Studio submission on the device creation thread. Refuse
 // cross-thread devices rather than forcing synchronization or AddRef lifetime.
 if(nativeDeviceThread.load()!=n.tid){n.deviceStatus=1;return;}
 if(nativeDevice.load(std::memory_order_acquire)!=d||!nativeDeviceSlots(d)){n.deviceStatus=2;return;}
 auto device=reinterpret_cast<IDirect3DDevice9*>(d);
 IDirect3DSurface9* depth=nullptr;IDirect3DSurface9* target=nullptr;
 n.depthHr=device->GetDepthStencilSurface(&depth);
 n.targetHr=device->GetRenderTarget(0,&target);
 if(SUCCEEDED(n.depthHr)&&depth){
  // Is the bound depth surface actually backed by a D3D9 texture? No
  // assumption that texture format is sampleable, and no retained reference.
  IDirect3DTexture9* tex=nullptr;
  n.containerHr=depth->GetContainer(IID_IDirect3DTexture9,reinterpret_cast<void**>(&tex));
  if(SUCCEEDED(n.containerHr)&&tex){n.depthTexture=reinterpret_cast<DWORD>(tex);tex->Release();}
  nativeSurface(depth,n.depthId,n.depth,n.depthHr);
 }
 if(SUCCEEDED(n.targetHr))nativeSurface(target,n.targetId,n.target,n.targetHr);
 n.viewportHr=device->GetViewport(&n.viewport);
 n.viewHr=device->GetTransform(D3DTS_VIEW,&n.fixedView);
 n.projHr=device->GetTransform(D3DTS_PROJECTION,&n.fixedProjection);
 IDirect3DVertexShader9* vs=nullptr;
 n.shaderHr=device->GetVertexShader(&vs);
 if(SUCCEEDED(n.shaderHr)&&vs){n.vertexShader=reinterpret_cast<DWORD>(vs);vs->Release();}
 n.constantsHr=device->GetVertexShaderConstantF(0,n.constants,32);
 IDirect3DSwapChain9* chain=nullptr;
 n.swapHr=device->GetSwapChain(0,&chain);
 if(SUCCEEDED(n.swapHr)&&chain){
  n.swapChain=reinterpret_cast<DWORD>(chain);
  IDirect3DSwapChain9Ex* ex=nullptr;
  if(SUCCEEDED(chain->QueryInterface(IID_IDirect3DSwapChain9Ex,reinterpret_cast<void**>(&ex)))&&ex){
   UINT count=0;n.presentCountHr=ex->GetLastPresentCount(&count);n.presentCount=count;ex->Release();
  }
  chain->Release();
 }
 n.deviceStatus=3;
}
// Included inside Studio observer's private namespace.
// Same-thread bounded diagnostic submissions only; release COM on every call.
// No persistent device/stream reference and no new hook.
struct BridgeLease {
 ldb_extension::IStream* stream=nullptr;
 ~BridgeLease(){if(stream)stream->Release();}
 bool open(DWORD device,DWORD tid) {
  if(!device||nativeDeviceThread.load()!=tid||nativeDevice.load(std::memory_order_acquire)!=device)return false;
  if(bridgeMode.load()==2||bridgeMode.load()==3)return false;
  if(!nativeDeviceSlots(device))return false;
  auto d=reinterpret_cast<IDirect3DDevice9*>(device);
  HRESULT hr=d->QueryInterface(ldb_extension::StreamGuid,reinterpret_cast<void**>(&stream));
  if(FAILED(hr)||!stream){bridgeMode.store(2);return false;}
  hr=stream->Activate(ldb_extension::Version);
  if(hr!=S_OK){bridgeMode.store(3);++bridgeFailed;return false;}
  bridgeMode.store(1);return true;
 }
 bool send(uint32_t type,const void* data,uint32_t bytes) {
  if(!stream)return false;
  if(stream->Submit(ldgf_bridge::Channel,type,data,bytes)==S_OK){++bridgeSent;return true;}
  ++bridgeFailed;bridgeMode.store(3);return false;
 }
};
bool bridgeCamera(NativeScene& n){
 BridgeLease lease;
 if(!lease.open(n.device,n.tid))return false;
 ldgf_bridge::Camera c{};c.view=n.view;c.kind=n.kind;c.width=n.width;c.height=n.height;c.call=n.call;c.flags=n.flags;
 std::memcpy(c.clip,n.clip,64);std::memcpy(c.worldView,n.viewMatrix,64);
 if(!lease.send(ldgf_bridge::CameraType,&c,sizeof(c)))return false;
#ifdef LDGF_C32_STREAM_ONLY
 c48_stamp::remember(c);
#endif
 // Diagnostic view ordinal only. This is not the native Present frame and
 // cannot attest the scene-depth or HUD boundary.
 static std::atomic<uint64_t> nextObservation{0};
 ldgf_bridge::FrameEnvelope e{};
 e.kind=ldgf_bridge::FrameObservedView;
 e.generation=n.epoch;e.frame=n.view;e.view=n.view;
 e.sequence=nextObservation.fetch_add(1,std::memory_order_relaxed)+1;
 e.producer=(uint64_t(n.epoch)<<32)|uint64_t(n.tid);
 e.width=n.width;e.height=n.height;e.flags=1;
 return lease.send(ldgf_bridge::FrameEnvelopeType,&e,sizeof(e));
}
bool bridgePose(const RecordSample& s,DWORD view,ldgf_bridge::StudioDraw* bracket=nullptr){
 if(bridgeMode.load()!=1||s.status!=5||!s.entity||!s.checksum||(s.kind!=0&&s.kind!=2)||!s.bones||s.bones>ldgf_bridge::MaxBones)return false;
 BridgeLease lease;if(!lease.open(nativeDevice.load(),GetCurrentThreadId()))return false;
 // Only one message per existing pose. A verified producer-side EHANDLE
 // witness selects Type3; unsupported objects retain diagnostic Type2.
 if(s.handleStatus==static_cast<DWORD>(studio_probe::ClientHandleStatus::FieldObserved)
    &&ldgf_bridge::validRefEHandle(s.observedRefHandle)){
  ldgf_bridge::VerifiedPose p{};
  auto& h=p.h;h.view=view;h.kind=s.kind;h.refEHandle=s.observedRefHandle;
  h.checksum=s.checksum;h.lod=s.lod;h.body=s.body;h.skin=s.skin;
  h.bones=s.bones;h.flags=s.flags;
  std::memcpy(h.modelName,s.modelName.data(),64);
  std::memcpy(p.matrices,s.matrices.data(),s.bones*48u);
  // Type6 preserves the SAME synchronous Studio-call candidate that yielded
  // this EHANDLE and palette. Caller identity is already checked by the
  // pinned Studio whitelist, but remains observational, not world authority.
  const DWORD studioCaller=s.caller;
  if(studioCaller<studioBase||studioCaller-studioBase>=imageSize)return false;
  ldgf_bridge::StudioDraw draw{};
  draw.view=view;draw.kind=s.kind;draw.refEHandle=s.observedRefHandle;
  draw.checksum=s.checksum;draw.lod=s.lod;draw.body=s.body;draw.skin=s.skin;
  draw.bones=s.bones;draw.studioFlags=s.flags;
  draw.callerRva=studioCaller-studioBase;
  draw.clientClass=s.clientClass;draw.handleStatus=s.handleStatus;
  std::memcpy(draw.modelName,s.modelName.data(),64);
  ldgf_bridge::StudioDraw validated{};
  if(!ldgf_bridge::studioDraw(&draw,sizeof(draw),validated)||
     !lease.send(ldgf_bridge::StudioDrawType,&validated,sizeof(validated)))return false;
  if(!lease.send(ldgf_bridge::VerifiedPoseType,&p,sizeof(h)+s.bones*48u))return false;
  if(bracket&&validated.kind==0)*bracket=validated;
  return true;
 }
 ldgf_bridge::Pose p{};auto& h=p.h;h.view=view;h.kind=s.kind;
 h.identity=ldgf_bridge::identity(s.entity,s.instanceWord,s.checksum);
 h.checksum=s.checksum;h.lod=s.lod;h.body=s.body;h.skin=s.skin;h.bones=s.bones;h.flags=s.flags;
 std::memcpy(h.modelName,s.modelName.data(),64);
 std::memcpy(p.matrices,s.matrices.data(),s.bones*48u);
 return lease.send(ldgf_bridge::PoseType,&p,sizeof(h)+s.bones*48u);
}

void captureNative(NativeScene& n,DWORD view,DWORD kind,DWORD call,DWORD flags) noexcept {
 if(n.ready.load(std::memory_order_relaxed))return;
 n.view=view;n.kind=kind;n.call=call;n.flags=flags;n.tid=GetCurrentThreadId();n.tick=GetTickCount();
 nativeCamera(n);
 n.device=nativeDevice.load(std::memory_order_acquire);n.epoch=nativeDeviceEpoch.load();n.dxvk=nativeDxvk.load();
 if(n.cameraStatus==4&&bridgeCamera(n))n.deviceStatus=4; // Host owns GPU resources
#ifndef LDGF_C32_STREAM_ONLY
 else if(bridgeMode.load()!=1&&bridgeMode.load()!=3)nativeDepth(n);
#endif
 static thread_local DWORD markedView=0;
 if(n.deviceStatus==3&&n.cameraStatus==4&&n.view!=markedView){
  if(auto mark=nativeMark.load(std::memory_order_acquire)){
   markedView=n.view;
   n.ldgfResult=mark(reinterpret_cast<void*>(n.device),n.view,&n.ldgf);
  }
 }
 n.ready.store(true,std::memory_order_release);
}
void dumpNative(FILE* f,NativeScene& n){
 if(!n.ready.load(std::memory_order_acquire)||n.emitted)return;
 n.emitted=true;
 std::fprintf(f,"NATIVE_SCENE view=%lu kind=%lu call=%lu flags=%08lx thread=%lu tick=%lu camera=%lu device_status=%lu device=%08lx epoch=%lu dxvk=%lu screen=%d,%d clip=",n.view,n.kind,n.call,n.flags,n.tid,n.tick,n.cameraStatus,n.deviceStatus,n.device,n.epoch,n.dxvk,n.width,n.height);
 for(float x:n.clip)std::fprintf(f,"%.9g,",double(x));std::fprintf(f," world_view=");
 for(float x:n.viewMatrix)std::fprintf(f,"%.9g,",double(x));
 std::fprintf(f," depth_hr=%08lx depth=%08lx depth_desc=%u,%u,%u,%u,%u,%lu target_hr=%08lx target=%08lx target_desc=%u,%u,%u,%u,%u,%lu viewport_hr=%08lx viewport=%lu,%lu,%lu,%lu,%.9g,%.9g fixed_view_hr=%08lx fixed_proj_hr=%08lx fixed_view=",
 DWORD(n.depthHr),n.depthId,n.depth.Width,n.depth.Height,unsigned(n.depth.Format),unsigned(n.depth.MultiSampleType),unsigned(n.depth.MultiSampleQuality),n.depth.Usage,
 DWORD(n.targetHr),n.targetId,n.target.Width,n.target.Height,unsigned(n.target.Format),unsigned(n.target.MultiSampleType),unsigned(n.target.MultiSampleQuality),n.target.Usage,
 DWORD(n.viewportHr),n.viewport.X,n.viewport.Y,n.viewport.Width,n.viewport.Height,double(n.viewport.MinZ),double(n.viewport.MaxZ),DWORD(n.viewHr),DWORD(n.projHr));
 for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j)std::fprintf(f,"%.9g,",double(n.fixedView.m[i][j]));
 std::fprintf(f," fixed_proj=");
 for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j)std::fprintf(f,"%.9g,",double(n.fixedProjection.m[i][j]));
 std::fprintf(f," depth_container_hr=%08lx depth_texture=%08lx shader_hr=%08lx vertex_shader=%08lx constants_hr=%08lx swap_hr=%08lx swapchain=%08lx present_count_hr=%08lx present_count=%lu vs_constants=",
 DWORD(n.containerHr),n.depthTexture,DWORD(n.shaderHr),n.vertexShader,DWORD(n.constantsHr),DWORD(n.swapHr),n.swapChain,DWORD(n.presentCountHr),n.presentCount);
 if(SUCCEEDED(n.constantsHr))for(float x:n.constants)std::fprintf(f,"%.9g,",double(x));
 std::fprintf(f," ldgf_result=%lu ldgf_status=%u ldgf_generation=%u ldgf_markers=%u ldgf_present_queued=%u ldgf_present_at_marker=%u ldgf_extent=%u,%u ldgf_format=%u ldgf_samples=%u ldgf_sampled=%u\n",
 n.ldgfResult,n.ldgf.status,n.ldgf.generation,n.ldgf.markers,n.ldgf.presentQueued,n.ldgf.presentAtMarker,n.ldgf.width,n.ldgf.height,n.ldgf.format,n.ldgf.samples,n.ldgf.sampled);
}
