"""Local-only replay of Schema 7 palettes and existing LDG1 cache. No game access."""
import argparse
import collections
import hashlib
import json
import math
from pathlib import Path
import struct
import subprocess
import tempfile
from semantic_geometry_probe import read_log, require, LIMIT

def select(rows, bones):
    groups=collections.defaultdict(dict)
    for s in rows:
        if s.get("cohort")!="1" or s["kind"] not in ("0","2") or int(s["lod"])!=0 or not int(s["entity"],16):
            continue
        if s["kind"]=="2" and not int(s["instance_word"],16): continue
        if int(s["matrix_count"])!=bones: continue
        v=int(s["view"])
        if not 0<v<0xffffffff: continue
        raw=tuple(float(x) for x in s["matrix"].rstrip(",").split(","))
        if len(raw)!=bones*12 or not all(math.isfinite(x) and abs(x)<=1e8 for x in raw): continue
        key=tuple(s.get(k,"") for k in ("kind","entity","instance_word","header","hardware","body","skin","flags"))
        per=groups[key]
        if v not in per: per[v]=raw
        elif per[v]!=raw: per[v]=None
    best=None
    for key,per in groups.items():
        for v in sorted(per):
            a,b=per.get(v),per.get(v+1)
            if a is None or b is None: continue
            score=max(abs(x-y) for x,y in zip(a,b))
            if score>0 and (best is None or score>best[0]):
                best=(score,int(key[0]),int(key[5]),v,a,b)
    return best

def cache_file(item, cache_dir):
    c=item["cache"];digest=c["sha256"]
    require(len(digest)==64 and all(x in "0123456789abcdef" for x in digest),"cache digest")
    require(c["file"]==digest+".ldg","cache name")
    p=cache_dir/c["file"]
    require(124<=p.stat().st_size<=LIMIT,"cache length")
    data=p.read_bytes()
    require(hashlib.sha256(data).hexdigest()==digest,"cache hash")
    require(data[:4]==b"LDG1","cache header")
    ver,ck,bones,nv,ni,nr=struct.unpack_from("<6I",data,4)
    require(ver==1 and ck==int(item["checksum"],16) and bones==item["observed_bones"] and 1<=bones<=256
            and len(data)==124+48*bones+44*nv+4*ni+28*nr,"cache identity")
    require(len(item["matches"])==1 and data[28:124]==b"".join(bytes.fromhex(x) for x in item["matches"][0]["sha256"]),"cache source revision")
    return p,data,bones

def pair_bytes(item,data,bones,chosen):
    _,kind,body,v,a,b=chosen
    return struct.pack("<4s6I",b"LDP1",int(item["checksum"],16),body,kind,bones,v,v+1)+data[28:124]+struct.pack("<"+"f"*(24*bones),*a,*b)

def run(args):
    evidence={};_,samples=read_log(args.log,evidence)
    report=json.loads(args.report.read_text(encoding="utf-8"))
    require(evidence["observer_schema"]==7 and evidence["cohort_full_palette_rows"]>0,"schema 7 full palettes required")
    require(report.get("log_evidence",{}).get("sha256")==evidence["sha256"],"report/log mismatch")
    args.out.mkdir(parents=True,exist_ok=True)
    candidates=[];errors=[]
    for item in report["models"]:
        name=item["name"]
        if not name.startswith(("models/infected/","models/survivors/")) or "cache" not in item: continue
        try:
            p,data,bones=cache_file(item,args.cache)
            if bones<2: continue
            chosen=select(samples[(name,int(item["checksum"],16))],bones)
            if chosen: candidates.append((chosen[0],name,p,pair_bytes(item,data,bones,chosen)))
        except (ValueError,OSError,KeyError,struct.error) as e: errors.append({"name":name,"error":str(e)})
    candidates.sort(key=lambda x:(-x[0],x[1]))
    results=[]
    with tempfile.TemporaryDirectory() as tmp:
        pair=Path(tmp)/"pair.ldp"
        for i,(_,name,path,payload) in enumerate(candidates[:args.limit]):
            pair.write_bytes(payload)
            target=args.out/("model-%02d"%i);target.mkdir(exist_ok=True)
            cmd=[str(args.exe.resolve()),str(args.vert.resolve()),str(args.frag.resolve()),str(target.resolve()),str(path.resolve()),str(pair.resolve())]
            if args.validate: cmd.append("--validate")
            try:
                proc=subprocess.run(cmd,capture_output=True,text=True,timeout=120)
                if proc.returncode: raise ValueError(proc.stderr[-2000:] or "replay failed")
                results.append({"name":name,"folder":target.name,**json.loads((target/"report.json").read_text())})
            except (ValueError,OSError,subprocess.TimeoutExpired) as e: errors.append({"name":name,"error":str(e)})
    result={"scope":"local model-only Vulkan replay; not native scene depth or camera","log_evidence":evidence,"candidates":len(candidates),"results":results,"errors":errors}
    (args.out/"replay-summary.json").write_text(json.dumps(result,indent=2),encoding="utf-8")
    print("replayed",len(results),"of",len(candidates),"candidates; report",args.out/"replay-summary.json")
    return bool(results)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("log","report","cache"): p.add_argument("--"+name,type=Path,required=True)
    root=Path(__file__).resolve().parent
    p.add_argument("--exe",type=Path,default=root/"semantic-motion-replay.exe")
    p.add_argument("--vert",type=Path,default=root/"vert.spv")
    p.add_argument("--frag",type=Path,default=root/"frag.spv")
    p.add_argument("--out",type=Path,default=Path("ldgf-motion-replay"))
    p.add_argument("--limit",type=int,choices=range(1,13),default=6)
    p.add_argument("--validate",action="store_true")
    if not run(p.parse_args()): raise SystemExit(1)
if __name__=="__main__": main()
