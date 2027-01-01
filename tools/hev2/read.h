// SPDX-License-Identifier: MIT
#pragma once
#include <ldb_gpu.h>
#include "../core/frame.h"
namespace ldgf::hev2 {
// One recording and one token at a time per slot, on the Host thread.
// Never retain a borrowed COM, image or queue. The plugin owns its command pool
// and destination until Complete. An interrupted slot cannot be silently reused.
enum class ReadState { Free, Busy, Complete, Invalidated };
class ReadSlot {
 ReadState state=ReadState::Free;
 uint64_t token=0,gen=0,render=0;
 uint32_t id=0;
 bool drainOnly=false;
public:
 ReadSlot()=default;
 ReadSlot(const ReadSlot&)=delete;
 ReadSlot& operator=(const ReadSlot&)=delete;
 ReadState phase()const noexcept{return state;}
 // A failed buffer submit can still return a live token. Preserve it
 // until completion or Host teardown. Never expose partial bytes.
 HRESULT issueMesh(const LDBGpuBufferApi& buffers,IDirect3DDevice9* device,
                   uint32_t deviceId,uint64_t generation,uint64_t frame,
                   IDirect3DResource9* vertices,IDirect3DResource9* indices,
                   LDBGpuBufferRecord record,void* scratch)noexcept{
  if(state!=ReadState::Free)return D3DERR_WASSTILLDRAWING;
  if(!device||!deviceId||!generation||!frame||!vertices||!indices||vertices==indices||
     !record||!scratch||buffers.version!=2||buffers.size<sizeof(buffers)||!buffers.submit)
   return E_INVALIDARG;
  IDirect3DResource9* resources[]={vertices,indices};
  uint64_t t=0;
  auto hr=buffers.submit(device,resources,2,record,scratch,&t,generation);
  if(!t){
   if(hr==S_OK||hr==E_FAIL||hr==D3DERR_DEVICELOST)state=ReadState::Invalidated;
   return hr==S_OK?E_FAIL:hr;
  }
  token=t;id=deviceId;gen=generation;render=frame;drainOnly=hr!=S_OK;
  state=ReadState::Busy;return hr;
 }
 HRESULT issue(const LDBGpuApi& api,IDirect3DDevice9* device,uint32_t deviceId,
               uint64_t generation,uint64_t frame,IDirect3DResource9* resource,
               LDBGpuRecord record,void* scratch,IDirect3DResource9* second=nullptr,
               const LDBGpuPinApi* pin=nullptr,LDBGpuIdentity* pair=nullptr,
               IDirect3DResource9* overlay=nullptr,LDBGpuIdentity* ui=nullptr)noexcept{
  if(state!=ReadState::Free)return D3DERR_WASSTILLDRAWING;
  if(!device||!deviceId||!generation||!frame||!resource||!record||!scratch||
     api.version!=LDB_GPU_REVISION||api.size<sizeof(api)||
     !api.submitRead||!api.completion||!api.release)return E_INVALIDARG;
  uint64_t t=0;
  if(second==resource)return E_INVALIDARG;
  if(overlay?(!pin||!ui||overlay==resource||overlay==second):ui!=nullptr)return E_INVALIDARG;
  IDirect3DResource9* inputs[]={resource,second,overlay};
  LDBGpuIdentity ids[3]{};
  if(pin&&(!second||!pair||pin->size<sizeof(*pin)||pin->version!=1||!pin->submit))return E_INVALIDARG;
  if(pair&&!pin)return E_INVALIDARG;
  auto hr=pin?pin->submit(device,inputs,overlay?3u:2u,record,scratch,&t,generation,ids):
              api.submitRead(device,inputs,second?2u:1u,record,scratch,&t);
  if(hr!=S_OK){
   if(t||hr==D3DERR_DEVICELOST||hr==E_FAIL)state=ReadState::Invalidated;
   return hr;
  }
  if(!t){state=ReadState::Invalidated;return E_FAIL;}
  // Once accepted, even an unusable identity must drain normally. Identities
  // name allocations, never certify their contents or an earlier frame.
  if(pin){pair[0]=ids[0];pair[1]=ids[1];if(ui)*ui=ids[2];}
  token=t;id=deviceId;gen=generation;render=frame;state=ReadState::Busy;return hr;
 }
 ReadState poll(const LDBGpuApi& api,IDirect3DDevice9* device,uint32_t deviceId,uint64_t generation)noexcept{
  if(state!=ReadState::Busy)return state;
  if(!device||id!=deviceId||gen!=generation||api.version!=LDB_GPU_REVISION||
     api.size<sizeof(api)||!api.completion||!api.release)return state;
  auto hr=api.completion(device,token);
  if(hr==S_FALSE)return state;
  if(hr!=S_OK||api.release(device,token)!=S_OK)return state=ReadState::Invalidated;
  token=0;return state=drainOnly?ReadState::Invalidated:ReadState::Complete;
 }
 bool consume(uint32_t dev,uint64_t generation,uint64_t frame)noexcept{
  if(state!=ReadState::Complete||dev!=id||gen!=generation||render!=frame)return false;
  state=ReadState::Free;return true;
 }
 void retire()noexcept{token=0;state=ReadState::Invalidated;}
};
}
