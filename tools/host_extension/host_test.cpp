#include "../../integration/host_extension/host_extension_api.h"
#include "../../integration/host_extension/diagnostic_wire.h"
#include <cstdio>
#include <limits>
int main(int argc,char** argv){
 if(argc!=2)return 1;
 HMODULE mod=LoadLibraryA(argv[1]);if(!mod)return 2;
 auto query=reinterpret_cast<ldb_host::Query>(GetProcAddress(mod,"LDBHostExtensionGetApiV1"));
 auto message=reinterpret_cast<ldb_host::OnMessage>(GetProcAddress(mod,"LDBHostExtensionOnMessageV1"));
 if(!query||!message)return 3;
 ldb_host::Api api{};if(query(99,&api)||!query(1,&api)||!api.onEvent)return 4;
 // No D3D calls in these lifecycle paths. Fake non-null pointer is never
 // dereferenced; no camera/BeforePresent swapchain branch in this fixture.
 ldb_host::Event e{};e.deviceId=1;e.device=reinterpret_cast<IDirect3DDevice9*>(1);
 e.kind=ldb_host::DeviceCreated;api.onEvent(&e);
 ldb_host::Message m{};m.device=e.device;m.deviceId=1;m.channel=ldgf_bridge::Channel;m.type=ldgf_bridge::PoseType;
 ldgf_bridge::Pose p{};p.h.view=1;p.h.checksum=1;p.h.identity=1;p.h.bones=2;
 ldgf_bridge::Pose parsed{};
 m.data=&p;m.bytes=sizeof(p.h)+96;
 if(!ldgf_bridge::pose(m.data,m.bytes,parsed)||ldgf_bridge::pose(m.data,m.bytes-1,parsed))return 5;
 p.matrices[0]=std::numeric_limits<float>::infinity();if(ldgf_bridge::pose(m.data,m.bytes,parsed))return 6;
 message(&m); // reject invalid payload without D3D access
 e.kind=ldb_host::BeforeReset;api.onEvent(&e);e.kind=ldb_host::AfterReset;api.onEvent(&e);
 e.kind=ldb_host::DeviceDestroy;api.onEvent(&e);
 std::puts("HOST_EXTENSION_PASS ABI, malformed wire, lifecycle");return 0;
}
