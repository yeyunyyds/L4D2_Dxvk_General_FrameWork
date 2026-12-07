"""Prepare a local, hash-checked LDG1 candidate bundle for Schema 6 Host.
Use a geometry report/cache from your installed game, never distribute assets.
"""
import argparse, hashlib, json, pathlib, re, shutil, struct
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--report",required=True,type=pathlib.Path)
    p.add_argument("--cache",required=True,type=pathlib.Path)
    p.add_argument("--out",required=True,type=pathlib.Path,help="HostPlugins/LDGFModels")
    a=p.parse_args()
    report=json.loads(a.report.read_text(encoding="utf-8"))
    if report.get("schema")!=1: raise SystemExit("Unsupported geometry report")
    a.out.mkdir(parents=True,exist_ok=True)
    entries={};ambiguous=set();total=0;copied=set()
    for item in report["models"]:
        name=item.get("name","")
        if not name.startswith(("models/infected/","models/survivors/")) or not re.fullmatch(r"[A-Za-z0-9_./-]+",name) or ".." in name: continue
        if len(item.get("matches",[]))!=1 or "cache" not in item:continue
        ck=item["checksum"];bones=item["observed_bones"];c=item["cache"];digest=c["sha256"]
        if not re.fullmatch(r"[0-9a-f]{8}",ck) or not 2<=bones<=256 or not re.fullmatch(r"[0-9a-f]{64}",digest) or c["file"]!=digest+".ldg":continue
        hashes=item["matches"][0]["sha256"]
        if len(hashes)!=3 or any(not re.fullmatch(r"[0-9a-f]{64}",h) for h in hashes):continue
        src=a.cache/c["file"]
        if not src.is_file() or not 124<=src.stat().st_size<=32*1024*1024:continue
        raw=src.read_bytes()
        if hashlib.sha256(raw).hexdigest()!=digest or raw[:4]!=b"LDG1" or raw[28:124]!=bytes.fromhex("".join(hashes)):continue
        ver,check,nb,nv,ni,nr=struct.unpack_from("<6I",raw,4)
        if ver!=1 or check!=int(ck,16) or nb!=bones or len(raw)!=124+48*nb+44*nv+4*ni+28*nr:continue
        key=(name,ck,bones);value=(digest,"".join(hashes))
        if key in entries and entries[key]!=value:ambiguous.add(key);continue
        if key in ambiguous:continue
        if digest not in copied:
            if total+len(raw)>64*1024*1024:continue
            (a.out/c["file"]).write_bytes(raw);total+=len(raw);copied.add(digest)
        entries[key]=value
        if len(entries)>=256:break
    lines=["LDGF_MODELS_1"]
    for k,v in sorted(entries.items()):
        if k not in ambiguous:lines.append("\t".join(map(str,(*k,*v))))
    (a.out/"index.tsv").write_bytes(("\n".join(lines)+"\n").encode("ascii"))
    print("prepared",len(lines)-1,"candidate models,",total,"bytes")
    if len(lines)==1:raise SystemExit("No compatible cached models")
if __name__=="__main__":main()
