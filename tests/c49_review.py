# SPDX-License-Identifier: MIT
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'scripts'))
from c49_review import review
k=" generation=2 epoch=3 serial=4 uid=5 acquire=6 "
config="LDGF_C49_CONFIG enabled=1 budget=8 submit=0"
q="LDGF_C49_QUEUE"+k+"queued=1 same_after=1 borrowed=0 attempt=1 cpu_us=15 submit=0"
w="LDGF_C48_WINDOW"+k+"open=1 exact=1 bound=1 event_scope=1 event=1 gate=8 submit=0"
d="LDGF_C49_DONE"+k+"polls=2 original_ok=1 same_after=1 copy_return=1 read_fence=1 reference=1 sampled=576 mismatch=0 invalid=0 finite=576 changed=16 alpha=0 moving=1 hud_certified=0 submit=0"
def accepted(*rows):
    return review([config,*rows])['private_grid'].get('completed',0)
assert accepted(q,w,d)==1 and not accepted(q,w) and not accepted(q,d,w)
assert not accepted(q,w,d,d) and not accepted(q,w,d,config)
for field in ['serial=4','epoch=3','uid=5','acquire=6','generation=2','original_ok=1','same_after=1','read_fence=1','copy_return=1','reference=1','mismatch=0','sampled=576','submit=0']:
    assert not accepted(q,w,d.replace(field,field.split('=')[0]+'=9'))
for field in ['event=1','gate=8','exact=1','open=1','bound=1','event_scope=1']:
    assert not accepted(q,w.replace(field,field.split('=')[0]+'=0'),d)
assert not accepted(q.replace('borrowed=0','borrowed=1'),w,d)
print('C49_REVIEW_PASS synthetic=1')
