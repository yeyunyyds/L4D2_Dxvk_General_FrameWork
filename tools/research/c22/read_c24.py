"""Offline C24 Host log reader. Raw RGB deltas only; no transfer function inferred."""
import re,struct,math,sys,subprocess
from pathlib import Path
def parse(log):
    rows={}
    keys='device generation epoch serial stage_uid present_uid'.split()
    bind=None
    for line in log.splitlines():
        tag=line.split(' ',1)[0]
        if tag not in ('LDGF_C24_BIND','LDGF_C24_TILE'):continue
        d=dict(re.findall(r'(\w+)=(\S+)',line))
        k=tuple(int(d[name]) for name in keys)
        if tag=='LDGF_C24_BIND':
            if bind or d['pre_bound']!='1' or not k[-2]<int(d['candidate_uid'])<k[-1]:raise ValueError('invalid binding')
            bind=k
            continue
        i=int(d['row']);fmt=int(d['format'])
        if i not in (0,1,2) or i in rows or not (fmt==44 or (i==0 and fmt==97)):raise ValueError('format/row')
        w,h=map(int,d['extent'].split('x'))
        if min(w,h)<8 or d['rect']!=f'{(w-8)//2},{(h-8)//2},8,8' or d['viewport_known']!='1' or d['viewport']!=f'0,0,{w},{h}':raise ValueError('viewport')
        data=bytes.fromhex(d['hex'])
        if len(data)!=(512 if fmt==97 else 256):raise ValueError('length')
        rgb=[x[:3] for x in struct.iter_unpack('<4e',data)] if fmt==97 else [(r/255,g/255,b/255) for b,g,r,a in struct.iter_unpack('4B',data)]
        if not all(math.isfinite(x) for px in rgb for x in px):raise ValueError('nonfinite')
        rows[i]=(k,d['launch'],w,h,int(d['complete_uid']),fmt,rgb)
    if len(rows)!=3 or not bind or min(bind)<=0 or any(r[0]!=bind or r[1:4]!=rows[0][1:4] or r[4]<bind[-1] for r in rows.values()) or rows[1][4]!=rows[2][4]:raise ValueError('incomplete or mismatched')
    return rows
def test(exe):
    for flag in ([],['fp16']):
        log='LDGF_C24_BIND device=2 generation=2 epoch=1 serial=2 stage_uid=10 candidate_uid=20 present_uid=30 pre_bound=1\n'+subprocess.check_output([exe]+flag,text=True)
        r=parse(log)
        assert r[1][-1][0]==(1,0,0) and r[2][-1][0]==(0,0,1) and r[0][-1][0]==((1,0,0) if flag else (0,1,0))
        if flag:
            try:parse(log.replace('hex=003c','hex=007e',1))
            except ValueError:pass
            else:raise AssertionError('accepted NaN')
        for bad in [log.replace('row=2','row=1'),log.replace('serial=2','serial=3',1),log.replace('956,596','957,596'),log.replace('viewport_known=1','viewport_known=0'),log.strip()[:-2],log.replace('complete_uid=50','complete_uid=1'),log.replace('pre_bound=1','pre_bound=0')]:
            try:parse(bad)
            except ValueError:continue
            raise AssertionError('accepted invalid input')
    print('C24 two formats, three rows, negative controls passed')
if __name__=='__main__':
    if sys.argv[1]=='--test':test(sys.argv[2])
    else:
        rows=parse(Path(sys.argv[1]).read_text(errors='replace'))
        print('formats scene/pre/final',*(rows[i][5] for i in (0,2,1)))
        for a,b in ((0,2),(2,1)):
            print(a,b,'changed RGB pixels',sum(p!=q for p,q in zip(rows[a][-1],rows[b][-1])) if rows[a][5]==rows[b][5] else 'different encoding')
