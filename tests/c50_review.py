# SPDX-License-Identifier: MIT
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'scripts'))
from c50_review import check
key=' generation=1 epoch=2 serial=5 uid=19 acquire=9 '
raw=[
 'LDGF_C49_CONFIG enabled=1 submit=0 budget=8',
 'LDGF_C50_CONFIG enabled=1 sdk=0 submit=0 budget=8',
 'LDGF_C50_MARK generation=1 epoch=2 serial=5 post=16 copied=1 replay=0',
 'LDGF_C49_QUEUE'+key+'queued=1 same_after=1 attempt=1 cpu_us=311 borrowed=0 submit=0',
 'LDGF_C48_WINDOW'+key+'open=1 exact=1 bound=1 event_scope=1 event=1 gate=8 submit=0',
 'LDGF_C50_DRAW'+key+'stage=10 candidate=14 post=16 sampled=576 first=10 tail=4 both=2 undone=1 alpha=4 independent_ui=0 submit=0',
 'LDGF_C50_RIGID'+key+'camera=1 scene=320 projected=319 expected=315 matched=250 zero=65 unexpected=0 model=0',
 'LDGF_C50_PAIR'+key+'route=2 producer=0 reader=1 wait=1 final_fence=1 camera=1 early_moving=250 late_moving=250 finite=576 color_diff=0 depth_diff=0 motion_diff=0 original_ok=1 same_after=1 sdk=0 submit=0',
 'LDGF_C49_DONE'+key+'polls=2 original_ok=1 same_after=1 copy_return=1 read_fence=1 reference=1 sampled=576 mismatch=0 invalid=0 changed=11 alpha=0 finite=576 moving=250 hud_certified=0 submit=0']
def review(rows):return check(rows)['observed']
assert review(raw)['draw_brackets']==review(raw)['separate_family']==1
assert review(raw)['matched']==250
for i,tag in [(3,'attempt=1'),(4,'open=1'),(7,'route=2'),(7,'final_fence=1'),(7,'motion_diff=0'),
              (7,'wait=1'),(7,'acquire=9'),(7,'late_moving=250'),(7,'sdk=0'),(8,'serial=5'),(8,'original_ok=1')]:
    trial=raw.copy();trial[i]=trial[i].replace(tag,tag.split('=')[0]+'=99')
    assert not review(trial).get('private_pair')
for tag in ('first=10','independent_ui=0','post=16','stage=10','candidate=14','acquire=9'):
    trial=raw.copy();trial[5]=trial[5].replace(tag,tag.split('=')[0]+'=99')
    assert review(trial)['private_pair']==1 and not review(trial).get('draw_brackets')
assert not review(raw+[raw[7]]).get('private_pair')
assert not review(raw[:-1]).get('private_pair')
assert not review(raw[1:]).get('private_pair')
trial=raw.copy();trial[7]=trial[7].replace('route=2','route=1').replace('reader=1','reader=0')
assert review(trial)['same_queue']==1 and not review(trial).get('separate_family')
src='LDGF_C50_SOURCE generation=1 epoch=2 serial=5 stage=10 candidate=14 sampler0=2 independent_ui=0 fetch_proven=0'
assert review([src]+raw)['distinct_image_at_slot0']==1
assert not review([src.replace('stage=10','stage=19')]+raw).get('distinct_image_at_slot0')
cost='LDGF_C50_COST generation=1 epoch=1 serial=512 n=256 over10=1 over16=1 capture_over1=0 sum_stage=220000 sum_capture=51200 sum_before=5200 sum_present=2560 sum_after=2560 peak_us=20000 peak_stage=18000 peak_capture=500 peak_before=500 peak_present=500 peak_after=500'
assert check(raw+[cost])['timing']['mean_us']['capture']==200
print("C50_REVIEW_PASS synthetic=1")
