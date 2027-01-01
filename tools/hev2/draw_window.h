// SPDX-License-Identifier: MIT
#pragma once
#include <ldb_render.h>
#include <atomic>
#include <cstddef>
namespace ldgf::hev2 {
// One bounded window. Arm / observe / seal on the D3D frontend thread.
// The CS sees only a scalar operation ID, never borrowed D3D pointers.
// Keep alive until both subscriptions drain. A successful bracket does not
// establish that the selected draw was UI or a visible dynamic model.
class DrawWindow {
 uint64_t generation{},render{};
 bool armed{},after{},bad{};
 std::atomic<uint64_t> selected{};
public:
 bool arm(uint64_t g,uint64_t r)noexcept{
  if(!g||!r||generation)return false;
  generation=g;render=r;armed=true;return true;
 }
 void observe(const LdbRenderEvent* e)noexcept{
  if(!armed)return;
  if(!e||e->size<offsetof(LdbRenderEvent,targets)+sizeof(void*)||e->after>1||
     e->kind<LDB_R_DRAW||e->kind>LDB_R_INDEXED_UP||!e->operation||e->generation!=generation||!e->targets[0]){
   bad=true;return;
  }
  if(!e->after){
   if(selected.load())bad=true;
   else selected.store(e->operation);
  }else if(after||selected.load()!=e->operation||e->result!=0)bad=true;
  else after=true;
 }
 bool select(uint64_t op)const noexcept{
  return armed&&!bad&&!after&&op&&selected.load()==op;
 }
 bool matches(uint64_t op)const noexcept{return op&&op==selected.load();}
 bool seal(uint64_t g,uint64_t r)noexcept{
  bool ok=armed&&generation==g&&render==r&&after&&!bad;
  armed=false;return ok;
 }
};
}
