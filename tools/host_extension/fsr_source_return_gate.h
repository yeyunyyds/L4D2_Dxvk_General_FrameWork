// SPDX-License-Identifier: MIT
#pragma once
// Two separate retirement proofs for an opt-in DXVK source copy:
// (1) the private Vulkan submission is fenced, AND
// (2) DXVK confirms BOTH original source layout returns are complete.
// A signaled Vulkan fence alone cannot release native D3D9 COM owners.
namespace ldgf_fsr_return {
class Gate {
 bool borrowed_=false,restored_=false;
public:
 void beginBorrow()noexcept{borrowed_=true;restored_=false;}
 void confirmedReturn(bool color,bool depthOrNotUsed)noexcept{
  if(borrowed_&&color&&depthOrNotUsed)restored_=true;
 }
 bool returnOutstanding()const noexcept{return borrowed_&&!restored_;}
 bool canRetire(bool privateGpuPending)const noexcept{
  return !privateGpuPending&&!returnOutstanding();
 }
 bool borrowed()const noexcept{return borrowed_;}
 bool restored()const noexcept{return restored_;}
};
} // namespace ldgf_fsr_return
