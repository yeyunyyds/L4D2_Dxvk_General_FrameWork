// SPDX-License-Identifier: MIT
#pragma once
#include <hev2.h>
#include <algorithm>
#include "../core/cadence.h"
namespace ldgf::hev2 {
// FIFO thread only. No file I/O, heap allocations or sorting on the live path.
// The previous attempt is published only after all AfterPresent callbacks.
struct HostTiming {
 struct Sample {uint64_t interval,callback,native;};
 core::Cadence cadence{};
 Sample rows[4096]{};
 unsigned next{},count{},total{},failed{},invalid{},breaks{};
 uint64_t previous{},lastFrame{};
 const LDBTelemetryV2* api{};
 void start(const LDBHostV2* h){
  if((h->granted&LDB_CAP_TELEMETRY)&&h->queryInterface){
   auto p=static_cast<const LDBTelemetryV2*>(h->queryInterface(LDB_TELEMETRY_V2,1));
   if(p&&p->version==1&&p->size>=sizeof(*p)&&p->latest)api=p;
  }
 }
 void cut(){cadence.gap();previous=lastFrame=0;}
 void take(uint32_t id,uint64_t gen,uint64_t expected){
  if(!api||!expected||expected==lastFrame)return;
  LDBFrameTimingV2 t{};t.size=sizeof(t);
  if(!api->latest(id,&t)||t.size<sizeof(t)||t.deviceId!=id||t.deviceGeneration!=gen||
     t.renderFrameId!=expected||!t.presentBeginNs||t.presentEndNs<t.presentBeginNs){
   cadence.gap();previous=0;++invalid;return;
  }
  lastFrame=expected;
  if(t.result!=S_OK){cadence.gap();previous=0;++failed;return;}
  if(previous&&t.presentBeginNs<=previous){cadence.gap();++invalid;previous=0;return;}
  if(previous){
   auto delta=t.presentBeginNs-previous;
   if(delta<=250000000){
    cadence.add(unsigned(delta/1000));
    rows[next]={delta,t.callbackNs,t.presentEndNs-t.presentBeginNs};
    next=(next+1)%4096;if(count<4096)++count;++total;
   }else {cadence.gap();++breaks;}
  }
  previous=t.presentBeginNs;
 }
 // Snapshot only from a quiescent driver. No claim of measured display cadence.
 uint64_t percentile(unsigned percent,uint64_t Sample::*field)const{
  if(!count||!percent||percent>100)return 0;
  uint64_t temp[4096];
  for(unsigned i=0;i<count;++i)temp[i]=rows[i].*field;
  auto k=(count*percent+99)/100-1;
  std::nth_element(temp,temp+k,temp+count);return temp[k];
 }
};
}
