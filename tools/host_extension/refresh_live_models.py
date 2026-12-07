"""Resolve exact missing geometry from local assets, outside the render process.

One-shot by default. Optional --watch runs in this terminal until Ctrl+C.
No engine memory reads or automatic executable launch. Host reloads the atomic
index at later diagnostic samples. Existing validated entries are retained
subject to the fixed 64 MiB manifest budget; missing keys are prioritized.
"""
import argparse
import collections
import hashlib
import json
import pathlib
import re
import struct
import subprocess
import sys
import tempfile
import time

MAX_BUNDLE = 64 * 1024 * 1024
MAX_BLOB = 32 * 1024 * 1024
MAX_STORE = 256 * 1024 * 1024
MAX_LOG = 32 * 1024 * 1024
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
try:
    import semantic_geometry_probe as geo
except ModuleNotFoundError:
    sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / "scripts"))
    import semantic_geometry_probe as geo

def key(name, checksum, bones):
    if not re.fullmatch(r"models/(?:infected|survivors)/[a-z0-9_./-]+\.mdl", name):
        return None
    if ".." in name or "//" in name or "/./" in name or not re.fullmatch(r"[0-9a-f]{8}", checksum):
        return None
    if not re.fullmatch(r"\d{1,3}", str(bones)) or not 2 <= int(bones) <= 256 or int(checksum,16)==0:
        return None
    return name, checksum, int(bones)

def requests(log):
    if not log.is_file() or log.stat().st_size > MAX_LOG:
        return set()
    with log.open("rb") as src:
        raw = src.read(MAX_LOG + 1)
    if len(raw) > MAX_LOG:
        return set()
    found = set()
    for line in raw.decode("ascii", "replace").splitlines():
        if not line.startswith("LDGF_RASTER_CANDIDATE_SKIP "):
            continue
        kv = dict(re.findall(r"(\w+)=([^ ]+)", line))
        if kv.get("reason") != "index_miss":
            continue
        k = key(kv.get("model",""), kv.get("checksum",""), kv.get("bones",""))
        if k:
            found.add(k)
    return found

def manifest(root):
    path = root / "index.tsv"
    if not path.is_file() or path.stat().st_size > 256 * 1024:
        return {}
    lines = path.read_text(encoding="ascii").splitlines()
    if not lines or lines[0] != "LDGF_MODELS_1":
        return {}
    entries, conflicts = {}, set()
    for line in lines[1:257]:
        row = line.split()
        if len(row) != 5:
            continue
        k = key(*row[:3])
        digest, revision = row[3:]
        if not k or not re.fullmatch(r"[0-9a-f]{64}", digest) or not re.fullmatch(r"[0-9a-f]{192}", revision):
            continue
        v = digest, revision
        if k in entries and entries[k] != v:
            conflicts.add(k)
        entries[k] = v
    return {k:v for k,v in entries.items() if k not in conflicts}

def blob(root, k, v):
    digest, revision = v
    p = root / (digest+".ldg")
    if not p.is_file() or not 124 <= p.stat().st_size <= MAX_BLOB:
        return None
    raw = p.read_bytes()
    if hashlib.sha256(raw).hexdigest()!=digest or raw[:4]!=b"LDG1" or raw[28:124]!=bytes.fromhex(revision):
        return None
    ver,ck,nb,nv,ni,nr=struct.unpack_from("<6I",raw,4)
    if ver!=1 or ck!=int(k[1],16) or nb!=k[2] or not nv or not ni or not nr or len(raw)!=124+48*nb+44*nv+4*ni+28*nr:
        return None
    return raw

def publish(out, fresh, wanted):
    old, new = manifest(out), manifest(fresh)
    # If two revisions claim the same exact runtime key, do not guess.
    conflicts={k for k in old.keys() & new.keys() if old[k]!=new[k]}
    merged, digests, total = {}, set(), 0
    store=sum(p.stat().st_size for p in out.glob("*.ldg") if p.is_file())
    for k in sorted(old.keys() | new.keys(), key=lambda x:(x not in wanted,x)):
        if k in conflicts or len(merged)>=256:
            continue
        v=new.get(k,old.get(k))
        raw=blob(fresh,k,v) if k in new else None
        if raw is None:
            raw=blob(out,k,v)
        if raw is None or (v[0] not in digests and total+len(raw)>MAX_BUNDLE):
            continue
        dst=out/(v[0]+".ldg")
        if not dst.exists():
            if store+len(raw)>MAX_STORE:
                continue
            tmp=dst.with_suffix(".ldg.tmp")
            tmp.write_bytes(raw);tmp.replace(dst);store+=len(raw)
        elif blob(out,k,v) is None:
            continue
        if v[0] not in digests:
            total+=len(raw);digests.add(v[0])
        merged[k]=v
    if not merged and old:
        raise RuntimeError("refusing to replace a nonempty manifest with empty output")
    if merged != old:
        lines=["LDGF_MODELS_1"]+["\t".join(map(str,(*k,*v))) for k,v in sorted(merged.items())]
        tmp=out/"index.tsv.tmp"
        tmp.write_bytes(("\n".join(lines)+"\n").encode("ascii"));tmp.replace(out/"index.tsv")
    print("manifest",len(merged),"entries",total,"bytes; resolved",len(wanted&merged.keys()),"/",len(wanted),"requested; conflicts",len(conflicts),flush=True)
    return set(merged)

def refresh(game, log, out, attempted):
    wanted=requests(log)
    if not wanted:
        return
    old=manifest(out)
    missing={k for k in wanted if k not in old or blob(out,k,old[k]) is None}
    pending=missing-attempted
    if not pending:
        return
    # One model name/checksum with conflicting bone counts is ambiguous.
    counts=collections.defaultdict(set)
    for name,ck,bones in pending:
        counts[(name,int(ck,16))].add(bones)
    assets={k:next(iter(v)) for k,v in counts.items() if len(v)==1}
    attempted.update(pending)
    if not assets:
        return
    with tempfile.TemporaryDirectory(prefix="ldgf-refresh-",dir=out.parent) as tmp:
        stage=pathlib.Path(tmp);cache=stage/"cache";fresh=stage/"fresh"
        report=geo.run_assets(game,assets,collections.defaultdict(list),{"source":"exact Host index misses"},cache)
        report_path=stage/"report.json"
        report_path.write_text(json.dumps(report),encoding="utf-8")
        helper=pathlib.Path(__file__).with_name("prepare_live_models.py")
        result=subprocess.run([sys.executable,str(helper),"--report",str(report_path),"--cache",str(cache),"--out",str(fresh)],check=False)
        if result.returncode:
            print("no validated additions; preserving old cache",flush=True);return
        publish(out,fresh,missing)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--game",required=True,type=pathlib.Path)
    p.add_argument("--host-log",required=True,type=pathlib.Path)
    p.add_argument("--out",required=True,type=pathlib.Path)
    p.add_argument("--watch",action="store_true")
    a=p.parse_args()
    game=a.game.resolve();out=a.out.resolve();log=a.host_log.resolve()
    if not (game/"left4dead2.exe").is_file():
        p.error("--game must contain left4dead2.exe")
    out.mkdir(parents=True,exist_ok=True)
    attempted=set()
    while True:
        try:
            refresh(game,log,out,attempted)
        except (OSError,ValueError,RuntimeError) as exc:
            print("refresh refused:",exc,flush=True)
            if not a.watch:
                return 1
        if not a.watch:
            return 0
        try:
            time.sleep(15)
        except KeyboardInterrupt:
            return 0
if __name__=="__main__":
    raise SystemExit(main())
