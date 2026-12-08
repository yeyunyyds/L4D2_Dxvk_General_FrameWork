"""Offline HUD candidate evidence using existing GF debug PPMs.

These files are subsampled captures, not native full-resolution ground truth.
No authority is inferred from the historical before-UI heuristic.
Only numeric frame prefixes and exact same-size P6 RGB pairs are accepted.
"""
import argparse
import json
import pathlib
import re

MAX_PIXELS = 4_194_304

def ppm(path):
    with path.open("rb") as f:
        if f.readline(16) != b"P6\n":
            raise ValueError("expected GF P6 header")
        size = f.readline(64).split()
        if len(size) != 2 or not all(x.isdigit() for x in size):
            raise ValueError("invalid extent")
        w,h = map(int,size)
        if not 0 < w*h <= MAX_PIXELS or w > 16384 or h > 16384:
            raise ValueError("extent cap")
        if f.readline(16) != b"255\n":
            raise ValueError("expected 8-bit RGB")
        data = f.read(w*h*3+1)
        if len(data) != w*h*3:
            raise ValueError("truncated or trailing image bytes")
    return (w,h),data

def compare(before,current,generated,epsilon):
    if not 0 <= epsilon <= 255 or len(before) != len(current) or len(current) != len(generated) or len(current)%3:
        raise ValueError("invalid sample arrays")
    n=len(current)//3
    changed=restored=residual=outside=0
    max_delta=0
    for i in range(0,len(current),3):
        candidate=max(abs(before[i+j]-current[i+j]) for j in range(3))>epsilon
        delta=max(abs(generated[i+j]-current[i+j]) for j in range(3))
        if candidate:
            changed+=1
            if delta==0:
                restored+=1
            else:
                residual+=1
                max_delta=max(max_delta,delta)
        elif delta:
            outside+=1
    return dict(pixels=n,candidate_pixels=changed,exact_current_candidate_pixels=restored,
                residual_candidate_pixels=residual,outside_candidate_changed_pixels=outside,
                max_candidate_residual_8bit=max_delta)

def run(directory,epsilon=1):
    rows=[];rejected=[]
    for before in sorted(directory.glob("*-before-ui.ppm")):
        match=re.fullmatch(r"([0-9]{1,20})-before-ui\.ppm",before.name)
        if not match:
            continue
        prefix=match.group(1)
        try:
            shape,a=ppm(before)
            shape2,b=ppm(directory/(prefix+"-current.ppm"))
            shape3,c=ppm(directory/(prefix+"-generated.ppm"))
            if shape!=shape2 or shape!=shape3:
                raise ValueError("extent mismatch")
            row=compare(a,b,c,epsilon)
            rows.append(dict(frame=prefix,extent=list(shape),**row))
        except (OSError,ValueError) as e:
            rejected.append(dict(frame=prefix,reason=str(e)))
    return dict(schema=1,source="existing GF debug PPM, sampled RGB only",authoritative_hud=False,
                full_resolution=False,certified_coverage=False,epsilon_8bit=epsilon,
                frames=rows,rejected=rejected)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("directory",type=pathlib.Path)
    p.add_argument("--epsilon",type=int,default=1)
    p.add_argument("--out",type=pathlib.Path)
    a=p.parse_args()
    if not a.directory.is_dir() or not 0<=a.epsilon<=255:
        p.error("existing capture directory and epsilon 0..255 required")
    result=run(a.directory,a.epsilon)
    raw=json.dumps(result,indent=2)+"\n"
    if a.out:a.out.write_text(raw,encoding="utf-8")
    else:print(raw,end="")
    return 0 if result["frames"] else 1
if __name__=="__main__":
    raise SystemExit(main())
