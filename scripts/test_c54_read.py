from c54_read import assess
boot="LDGF_C54_BOOT observer=1 abi=2 generated_present=0\n"
line=("LDGF_C54 event=3 gen=1 render=71 epoch=2 serial=3 size=320x192 "
      "color=320x192/21/0 depth=320x192/75/0 probes=1 matching=1 messages=7 "
      "stages=2 camera=2 alpha_windows=2 pose_pairs=2 adjacent=1 attempts=3 resets=0 bad=0 "
      "interval50_ns=5000000 interval99_ns=6000000 callback99_ns=24000 native99_ns=250000 "
      "timing_n=1 generated_present=0 hud_certified=0\n")
assert assess(boot)['state']=='boot_only'
assert assess(boot*2)['state']=='multiple_sessions'
r=assess(boot+line)
assert r['state']=='observed' and r['host_timing'] is None and not r['generated_display_verified']
assert assess(boot+line.replace('matching=1','matching=2'))['state']=='inconsistent'
assert assess(boot+line+line.replace('messages=7','messages=6'))['state']=='counter_regression'
assert assess(boot+line.replace('hud_certified=0','hud_certified=1'))['state']=='profile_mismatch'
assert assess(boot+line.replace('timing_n=1','timing_n=125'))['host_timing']['interval99_ns']==6000000
print("C54_READER_PASS")

assert r['host_cadence'] is None
extra=line.rstrip()+' host_edges=2 host_turns=1 host_run=2 host_peak_us=2200 host_breaks=0\n'
assert assess(boot+extra)['host_cadence']['host_turns']==1
assert assess(boot+extra.replace('host_turns=1','host_turns=2'))['state']=='inconsistent'
assert assess(boot+extra+line)['state']=='incomplete'
assert assess(boot+extra+extra.replace('2200','1100'))['state']=='counter_regression'
print("C57_HOST_CADENCE_PASS")

from c54_read import SCHEMA
def packet(*tags):
    return ''.join('LDGF_C%d '%k+' '.join(x+'=0' for x in SCHEMA[k].split())+'\n' for k in tags)
extended=boot+line.rstrip()+' ok=0 invalid=0\n'+packet(136,118,120,130,122,137,126)
assert not assess(extended)['field']['bindings_observed']
assert assess(extended.replace('pixels=0','pixels=1'))['state']=='profile_mismatch'
assert assess(extended.replace('gpu=0','gpu=0 gpu=0'))['state']=='malformed'
assert assess(extended.replace('LDGF_C137 serial=0','LDGF_C137 serial=9'))['state']=='inconsistent'
assert assess(extended+line)['state']=='incomplete'
assert assess(extended.replace('matching_bindings=0','matching_bindings=1'))['state']=='inconsistent'
print('C141_GROUPS_PASS')
assert assess(extended.replace(' pixels=0',''))['state']=='incomplete'
assert assess(extended.replace('joined=0 gen=0','joined=1 gen=9'))['state']=='inconsistent'

# Isolated parser examples. Never infer submitted GPU work from a cancelled probe.
sample=extended.replace('LDGF_C126 ',packet(143)+'LDGF_C126 ')
sample=sample.replace('joined=0 gen=0 render=0 epoch=0 serial=0 indexed=0 screen=0',
                      'joined=1 gen=1 render=70 epoch=2 serial=2 indexed=31 screen=35')
sample=sample.replace('serial=0 gpu=0 matching_bindings=0','serial=2 gpu=1 matching_bindings=1')
sample=sample.replace('gen=0 render=0 epoch=0 serial=0 callbacks=0 distinct=0 color_format=0 depth_format=0 cancelled=0',
                      'gen=1 render=70 epoch=2 serial=2 callbacks=1 distinct=1 color_format=44 depth_format=129 cancelled=1')
r=assess(sample)
assert r['field']['gpu_pair_observed'] and not r['generated_display_verified'] and not r['game_pixels_verified']
for bad in ('gen=2 render=70 epoch=2 serial=2','gen=1 render=71 epoch=2 serial=2',
            'gen=1 render=70 epoch=3 serial=2','gen=1 render=70 epoch=2 serial=1'):
    assert assess(sample.replace('LDGF_C143 gen=1 render=70 epoch=2 serial=2','LDGF_C143 '+bad))['state']=='inconsistent'
assert assess(sample.replace('callbacks=1','callbacks=2'))['state']=='inconsistent'
assert not assess(sample.replace('cancelled=1','cancelled=0'))['field']['gpu_pair_observed']
assert not assess(sample.replace('distinct=1','distinct=0'))['field']['gpu_pair_observed']
print('C144_IDENTITY_PASS')

pair=sample.replace('cancelled=1','cancelled=0').replace('LDGF_C126 ',
    'LDGF_C145 gen=1 render=70 epoch=2 serial=2 state=2 checks=3 generated=0\nLDGF_C126 ')
r=assess(pair)
assert r['field']['fixture_pair_verified'] and r['field']['sample_completed'] and not r['game_pixels_verified']
assert not assess(pair.replace('checks=3','checks=1'))['field']['fixture_pair_verified']
for state in (0,1,3):
    assert assess(pair.replace('state=2',f'state={state}'))['state']=='inconsistent'
    assert not assess(pair.replace('state=2 checks=3',f'state={state} checks=0'))['field']['sample_completed']
for k,v in [('render=70','render=71'),('serial=2','serial=3'),('epoch=2','epoch=3'),('gen=1','gen=2')]:
    head,body=pair.split('LDGF_C145 ')
    assert assess(head+'LDGF_C145 '+body.replace(k,v,1))['state']=='inconsistent'
assert assess(pair.replace('cancelled=0','cancelled=1'))['state']=='inconsistent'
print('C146_PAIR_PASS')

# A delayed or repeated summary is not another sample.
again=pair[len(boot):]
assert assess(pair+again)['field']['distinct_fixture_pairs']==1
assert assess(pair+again.replace('checks=3','checks=1'))['state']=='inconsistent'
assert assess(pair+again.replace('state=2 checks=3','state=1 checks=0'))['state']=='inconsistent'
second=again.replace('render=71','render=72').replace('render=70','render=71').replace('serial=3','serial=4').replace('serial=2','serial=3')
assert assess(pair+second)['field']['distinct_fixture_pairs']==2
print('C151_DISTINCT_PASS')
