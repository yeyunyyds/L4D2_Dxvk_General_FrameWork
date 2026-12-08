#include "../tools/host_extension/fsr_trial_receipt.h"
#include <cassert>
using namespace ldgf_fsr_receipt;
int main() {
  Tracker t;
  t.reset(1);
  t.camera(1,4,8,1920,1200,2,1,1);
  t.before(12);
  Receipt ok=t.after(12,true);
  assert(ok.candidate&&ok.generation==1&&ok.view==4&&ok.cameraUid==8&&ok.presentUid==12);
  // One camera marker cannot authorize two Presents.
  t.before(13);
  assert(!t.after(13,true).candidate);
  t.camera(1,5,14,1920,1200,0,1,1); // wrong phase
  t.before(15);
  assert(!t.after(15,true).candidate);
  t.camera(1,6,16,1920,1200,2,1,1);
  t.before(17);
  assert(!t.after(17,false).candidate);
  t.camera(1,7,18,1920,1200,2,1,1);
  t.before(19);
  assert(!t.after(20,true).candidate); // mismatched Present ticket
  t.camera(1,8,21,1920,1200,2,1,1);
  t.before(22);
  assert(t.after(22,true).candidate);
  t.reset(2);
  t.camera(1,9,24,1920,1200,2,1,1); // stale generation
  t.before(25);
  assert(!t.after(25,true).candidate);
  t.camera(2,1,26,1920,1200,2,1,1);
  t.before(27);
  assert(t.after(27,true).candidate);
  t.camera(2,2,28,1920,1200,2,1,8); // wrong phase flags
  t.before(29);
  assert(!t.after(29,true).candidate);
  // An invalid extent must not result in a new receipt.
  t.camera(2,3,30,0,1200,2,1,1);
  t.before(31);
  assert(!t.after(31,true).candidate);
  return 0;
}
