// Independent x86 Studio consumer observer. Local offline diagnostic only.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <MinHook.h>
#include <intrin.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <array>
#include <iterator>
#include <cwchar>
#include <atomic>

static_assert(sizeof(void*)==4,"Requires x86 game");
namespace {
constexpr char expectedHash[]="a7efe8304d0e0bb5cfa87193d234670ea59ead1323d43a10da60b2fbd6f65d14";
constexpr DWORD preferredBase=0x10000000;
constexpr DWORD imageSize=0x453000;
struct Entry {DWORD rva; const char* hex; std::array<int,2> reloc;};
constexpr Entry entries[]={
 {0x63080,"558bec51a1ec200b1083783000568bf10f851a0200008b4d",{5,-1}},
 {0x647a0,"558bec83ec40a170cf081033c58945fca1f4e007105333db",{7,17}},
 {0x64a60,"558bec83ec14a170cf081033c58945fc8b450c5356578bf9",{7,-1}},
};
struct Bucket {std::atomic<DWORD> id{0}; std::atomic<DWORD> calls{0};};
struct Counters {
 std::atomic<DWORD> calls{0}, instances{0}, suspicious{0}, direct{0}, knownQueued{0}, other{0};
 std::atomic<DWORD> strideMin{0xffffffffu}, strideMax{0}, countMax{0}, flagsOr{0}, overflow{0};
 std::array<Bucket,16> threads{}, callers{};
};
Counters stats[3];
std::atomic<bool> observing{false};
DWORD studioBase=0;
HMODULE self=nullptr;
std::atomic<bool> started{false};
using Single=void(__thiscall*)(void*,DWORD,DWORD,DWORD,DWORD,DWORD);
using Array=void(__thiscall*)(void*,DWORD,DWORD,DWORD,DWORD,DWORD,DWORD);
Single originalSingle=nullptr;
Array originalArray=nullptr, originalArray2=nullptr;
void maxValue(std::atomic<DWORD>& a,DWORD v) noexcept {
 DWORD old=a.load(std::memory_order_relaxed);
 while(old<v&&!a.compare_exchange_weak(old,v,std::memory_order_relaxed)){}
}
void minValue(std::atomic<DWORD>& a,DWORD v) noexcept {
 DWORD old=a.load(std::memory_order_relaxed);
 while(old>v&&!a.compare_exchange_weak(old,v,std::memory_order_relaxed)){}
}
void addBucket(std::array<Bucket,16>& buckets,DWORD id,Counters& c) noexcept {
 if(!id)id=0xffffffffu;
 for(auto& b:buckets){
  DWORD old=b.id.load(std::memory_order_relaxed);
  if(old==id||(old==0&&b.id.compare_exchange_strong(old,id,std::memory_order_relaxed))||old==id){
   b.calls.fetch_add(1,std::memory_order_relaxed);return;
  }
 }
 c.overflow.fetch_add(1,std::memory_order_relaxed);
}
void observe(unsigned kind,DWORD count,DWORD stride,DWORD flags,void* caller) noexcept {
 if(!observing.load(std::memory_order_relaxed))return;
 auto& c=stats[kind];
 c.calls.fetch_add(1,std::memory_order_relaxed);
 if(count>0&&count<=65536){c.instances.fetch_add(count,std::memory_order_relaxed);maxValue(c.countMax,count);}
 else c.suspicious.fetch_add(1,std::memory_order_relaxed);
 if(kind){
  if(stride>0&&stride<=65536){minValue(c.strideMin,stride);maxValue(c.strideMax,stride);}
  else c.suspicious.fetch_add(1,std::memory_order_relaxed);
 }
 c.flagsOr.fetch_or(flags,std::memory_order_relaxed);
 DWORD addr=reinterpret_cast<DWORD>(caller);
 DWORD rva=addr>=studioBase&&addr-studioBase<imageSize?addr-studioBase:0xffffffffu;
 constexpr DWORD direct[]={0x6a35d,0x6a5d1,0x6a7a1};
 if(rva==direct[kind])c.direct.fetch_add(1,std::memory_order_relaxed);
 else if(kind==2&&rva==0x681ce)c.knownQueued.fetch_add(1,std::memory_order_relaxed);
 else c.other.fetch_add(1,std::memory_order_relaxed);
 addBucket(c.threads,GetCurrentThreadId(),c);
 addBucket(c.callers,rva,c);
}
void __fastcall single(void* s,void*,DWORD a,DWORD b,DWORD c,DWORD d,DWORD e){
 observe(0,1,0,e,_ReturnAddress());originalSingle(s,a,b,c,d,e);
}
void __fastcall array1(void* s,void*,DWORD a,DWORD b,DWORD c,DWORD d,DWORD e,DWORD f){
 observe(1,c,e,f,_ReturnAddress());originalArray(s,a,b,c,d,e,f);
}
void __fastcall array2(void* s,void*,DWORD a,DWORD b,DWORD c,DWORD d,DWORD e,DWORD f){
 observe(2,c,e,f,_ReturnAddress());originalArray2(s,a,b,c,d,e,f);
}
int digit(char c){return c>='0'&&c<='9'?c-'0':c-'a'+10;}
bool checkFile(HMODULE mod){
 wchar_t path[32768]{};
 DWORD len=GetModuleFileNameW(mod,path,static_cast<DWORD>(std::size(path)));
 if(!len||len>=std::size(path))return false;
 HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(file==INVALID_HANDLE_VALUE)return false;
 BCRYPT_ALG_HANDLE alg=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;
 std::array<unsigned char,32> digest{};
 bool ok=BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)==0;
 if(ok)ok=BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0)==0;
 unsigned char buf[16384];DWORD n=0;
 if(ok)for(;;){
  if(!ReadFile(file,buf,sizeof(buf),&n,nullptr)){ok=false;break;}
  if(!n)break;
  if(BCryptHashData(hash,buf,n,0)!=0){ok=false;break;}
 }
 if(ok)ok=BCryptFinishHash(hash,digest.data(),static_cast<ULONG>(digest.size()),0)==0;
 if(hash)BCryptDestroyHash(hash);if(alg)BCryptCloseAlgorithmProvider(alg,0);CloseHandle(file);
 if(!ok)return false;
 for(size_t i=0;i<digest.size();++i)if(digest[i]!=(digit(expectedHash[2*i])*16+digit(expectedHash[2*i+1])))return false;
 return true;
}
bool checkEntry(const Entry& e){
 constexpr size_t n=24;
 // 24-byte exact comparison, including HIGHLOW relocated words.
 unsigned char expected[n]{},actual[n]{};
 if(std::strlen(e.hex)!=2*n)return false;
 for(size_t i=0;i<n;++i)expected[i]=static_cast<unsigned char>(digit(e.hex[2*i])*16+digit(e.hex[2*i+1]));
 for(int at:e.reloc)if(at>=0){
  DWORD v;std::memcpy(&v,expected+at,4);v+=studioBase-preferredBase;std::memcpy(expected+at,&v,4);
 }
 SIZE_T got=0;
 void* addr=reinterpret_cast<void*>(studioBase+e.rva);
 MEMORY_BASIC_INFORMATION info{};
 if(!VirtualQuery(addr,&info,sizeof(info))||info.State!=MEM_COMMIT||
    info.AllocationBase!=reinterpret_cast<void*>(studioBase)||info.Protect&PAGE_GUARD)return false;
 DWORD access=info.Protect&0xff;
 if(access!=PAGE_EXECUTE_READ&&access!=PAGE_EXECUTE_READWRITE&&access!=PAGE_EXECUTE_WRITECOPY)return false;
 return ReadProcessMemory(GetCurrentProcess(),addr,actual,n,&got)&&got==n&&std::memcmp(expected,actual,n)==0;
}
void report(FILE* f,unsigned second){
 for(unsigned i=0;i<3;++i){
  auto& c=stats[i];
  std::fprintf(f,"t=%u kind=%u calls=%lu instances=%lu invalid=%lu direct=%lu queued_known=%lu other=%lu stride_min=%lu stride_max=%lu count_max=%lu flags_or=%08lx overflow=%lu threads=",second,i,c.calls.load(),c.instances.load(),c.suspicious.load(),c.direct.load(),c.knownQueued.load(),c.other.load(),c.strideMin.load(),c.strideMax.load(),c.countMax.load(),c.flagsOr.load(),c.overflow.load());
  for(auto& v:c.threads)if(auto id=v.id.load())std::fprintf(f,"%lu:%lu,",id,v.calls.load());
  std::fprintf(f," callers=");
  for(auto& v:c.callers)if(auto id=v.id.load())std::fprintf(f,"%08lx:%lu,",id,v.calls.load());
  std::fprintf(f,"\n");
 }
 std::fflush(f);
}
DWORD WINAPI worker(void*){
 // Pin the observer for the process lifetime; no mid-game unload or detour removal.
 HMODULE pinned=nullptr;
 if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
                        reinterpret_cast<LPCWSTR>(&worker),&pinned))return 0;
 wchar_t path[32768]{};
 DWORD len=GetModuleFileNameW(self,path,static_cast<DWORD>(std::size(path)));
 if(!len||len>=std::size(path))return 0;
 wchar_t* tail=wcsrchr(path,L'\\');if(!tail)return 0;
 const size_t remaining=std::size(path)-static_cast<size_t>(tail+1-path);
 if(wcscpy_s(tail+1,remaining,L"LDGF-Studio-Observer.log"))return 0;
 FILE* f=nullptr;if(_wfopen_s(&f,path,L"w")||!f)return 0;
 std::fprintf(f,"LDGF_STUDIO_OBSERVER schema=1 x86 observer_only=1 loader=l4n\n");std::fflush(f);
 HMODULE studio=nullptr;
 for(unsigned n=0;n<120&&!studio;++n){studio=GetModuleHandleW(L"studiorender.dll");if(!studio)Sleep(500);}
 if(!studio||!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN,L"studiorender.dll",&studio)||!checkFile(studio)){
  std::fprintf(f,"REFUSED module_missing_or_sha_mismatch\n");std::fclose(f);return 0;
 }
 studioBase=reinterpret_cast<DWORD>(studio);
 for(const auto& e:entries)if(!checkEntry(e)){
  std::fprintf(f,"REFUSED entry_mismatch rva=%08lx\n",e.rva);std::fclose(f);return 0;
 }
 auto mh=MH_Initialize();
 if(mh!=MH_OK){std::fprintf(f,"REFUSED init=%d\n",int(mh));std::fclose(f);return 0;}
 void* hooks[]={reinterpret_cast<void*>(&single),reinterpret_cast<void*>(&array1),reinterpret_cast<void*>(&array2)};
 void** originals[]={reinterpret_cast<void**>(&originalSingle),reinterpret_cast<void**>(&originalArray),reinterpret_cast<void**>(&originalArray2)};
 unsigned created=0;
 for(unsigned i=0;i<3;++i){
  mh=MH_CreateHook(reinterpret_cast<void*>(studioBase+entries[i].rva),hooks[i],originals[i]);
  if(mh!=MH_OK)break;
  ++created;
 }
 if(created==3)for(const auto& e:entries)if((mh=MH_QueueEnableHook(reinterpret_cast<void*>(studioBase+e.rva)))!=MH_OK)break;
 // Recheck immediately before applying, to avoid chaining an already patched entry.
 bool unchanged=true;for(const auto& e:entries)unchanged&=checkEntry(e);
 if(created!=3||mh!=MH_OK||!unchanged){
  std::fprintf(f,"REFUSED prepare=%d created=%u unchanged=%d\n",int(mh),created,int(unchanged));
  MH_Uninitialize();std::fclose(f);return 0;
 }
 mh=MH_ApplyQueued();
 if(mh!=MH_OK){
  // ApplyQueued can partially succeed; leave pinned trampolines valid, observation off.
  std::fprintf(f,"REFUSED enable=%d observation_off=1 restart_required=1\n",int(mh));std::fclose(f);return 0;
 }
 std::fprintf(f,"READY all_three_consumers=1 observe_seconds=180\n");std::fflush(f);
 observing.store(true,std::memory_order_release);
 for(unsigned i=1;i<=180;++i){Sleep(1000);if(i%5==0||i==1)report(f,i);}
 observing.store(false,std::memory_order_release);
 report(f,180);std::fprintf(f,"DONE restart_to_remove=1\n");std::fclose(f);return 0;
}
}
namespace {
// MSVC x86 L4N interface v2: matches Visual's nine-slot layout.
class PluginV1 {
public:
 virtual ~PluginV1()=default;
 virtual unsigned int GetInterfaceVersion(){return 2;}
 virtual const char* GetName(){return "LDGFStudioObserver";}
 virtual const char* GetVersion(){return "0.1.1";}
 virtual void OnModuleLoaded(const char*,std::uintptr_t){}
 virtual void OnGameLaunch(){}
 virtual void OnD3DCreated(void*){}
 virtual void OnD3DDeviceCreated(void*,bool){}
};
class Plugin final:public PluginV1 {
public:
 virtual const char* RequestHudMenu(bool){return nullptr;}
 void OnGameLaunch() override { start(); }
 void OnModuleLoaded(const char* name,std::uintptr_t) override {
  if(name&&(!_stricmp(name,"studiorender")||!_stricmp(name,"studiorender.dll")))start();
 }
 static void start() noexcept {
  if(started.exchange(true))return;
  // Pin before returning to host, then do all initialization on worker.
  HMODULE pinned=nullptr;
  if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_PIN,
     reinterpret_cast<LPCWSTR>(&worker),&pinned)){started.store(false);return;}
  self=pinned;
  if(HANDLE t=CreateThread(nullptr,0,worker,nullptr,0,nullptr))CloseHandle(t);
  else started.store(false);
 }
};
}
extern "C" __declspec(dllexport) PluginV1* GetL4NPluginInstance(){
 static Plugin plugin;
 // L4N may discover the plugin after modules are already loaded.
 Plugin::start();
 return &plugin;
}
BOOL WINAPI DllMain(HINSTANCE instance,DWORD reason,LPVOID){
 if(reason==DLL_PROCESS_ATTACH)DisableThreadLibraryCalls(instance);
 return TRUE;
}
